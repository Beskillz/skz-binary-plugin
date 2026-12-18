#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Forma.h"
#include "Seguidor.h"
#include "FaseAuto.h"
#include <atomic>

// SKZ BINARY · el motor: lo que suena, en el hilo del audio.
//
//   el bajo ── demora ──┬── cruce LR4 ──┬─ graves ── par de 90° ── giro ──┐
//                       │               └─ agudos ───────────────────────┤── × bombeo ── salida
//                       └── seco (para comparar y para cuando no hay nada que hacer)
//   el bombo ── detector de golpes ── disparos del bombeo · graves del bombo ── medidor (suman o se restan)
//
// Todo va con la hora «nominal»: la del tema que está saliendo. El bajo se demora MARGEN (10 ms) y eso se le declara al DAW como
// latencia. Esos 10 ms son los que dejan bajar el bajo ANTES de que entre el golpe (anticipo de 5 ms), encontrar dónde empieza
// el golpe y correr el bajo hasta 10 ms para adelante. Si el bombo llega por el emisor, además viene «retardoBombo» muestras atrás.
//
// A TEMPO (de fábrica desde la 0.2.0) el bombeo es un LFO atado al tempo del DAW: no necesita el bombo y, como la forma se sabe
// de antemano, tampoco el margen. Ahí el motor trabaja SIN demora (ponerSinMargen) y el plugin no le agrega latencia a la pista.
//
// FASE AUTO (0.3.0): el motor «vigía» del banco
// (FaseAuto.h) decide golpe por golpe, y nota por nota, cuánto girar los graves, o los deja secos («si no sé, no toco»). Mira el
// bajo y el bombo con la hora de lo que ya llegó, que va MARGEN adelante de lo que sale: ese es su anticipo. La llave:
//   CERO LATENCIA  no agrega demora: anticipo 0 a TEMPO, o los 10 ms del margen si lo dispara el bombo o una nota.
//   PRECISIÓN      el margen pasa a 40 ms (ponerPrecision): lo que decide lo sabe 40 ms antes de que suene.
// Con FASE AUTO prendida el GIRO a mano no se usa.
namespace skzb
{
constexpr double ANTICIPO = 0.005;        // el bajo ya está abajo cuando entra el golpe
constexpr double MARGEN = 0.010;          // lo que se demora el bajo (latencia)
constexpr double MARGEN_PRECISION = 0.040; // lo que se demora con FASE AUTO en PRECISIÓN
constexpr float PISO_DB = 36.0f;          // lo máximo que baja
constexpr float CORRER_MAX = 10.0f;       // ms, para un lado y para el otro
constexpr double VENTANA_GOLPE = 0.30;    // cuánto se mide después de cada golpe
constexpr double SEPARACION = 0.080;      // dos golpes no pueden estar más cerca que esto
constexpr double RAZON_BOMBO = 1.5;       // cuánto tiene que subir la envolvente rápida sobre la lenta (medido en el banco)
constexpr float MIN_GANA = 0.5f;          // debajo de esto no vale la pena girar
constexpr int NC = 1024;                  // columnas del visor
constexpr int N_RITMOS = 8;               // 0 1/16 · 1 1/8 · 2 1/4 · 3 un compás · 4 dos · 5 cuatro · 6 1/2 · 7 1/32 (los seis primeros van en los proyectos)
constexpr double SUAVE_MIN = 0.0015;      // la media ventana con la que se redondea la forma dibujada: de 1,5 ms…
constexpr double SUAVE_MAX = 0.030;       // …a 30 ms con SUAVE al tope
constexpr int RETARDO_MAX = 16384;        // lo más atrás que puede venir el bombo del emisor

enum { DISPARA_BOMBO = 0, DISPARA_TEMPO = 1, DISPARA_MIDI = 2 };

// el largo del ciclo, en negras. tipo: 0 derecho · 1 tresillo (dos tercios) · 2 con puntillo (una vez y media)
inline double negrasDeRitmo (int ritmo, int num, int den, int tipo = 0)
{
    const double compas = den > 0 && num > 0 ? (double) num * 4.0 / (double) den : 4.0;
    double n = 1.0;
    switch (ritmo)
    {
        case 0: n = 0.25; break;
        case 1: n = 0.5; break;
        case 2: n = 1.0; break;
        case 3: n = compas; break;
        case 4: n = 2.0 * compas; break;
        case 5: n = 4.0 * compas; break;
        case 6: n = 2.0; break;
        default: n = 0.125; break;
    }
    return tipo == 1 ? n * 2.0 / 3.0 : tipo == 2 ? n * 1.5 : n;
}

struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
    void poner (bool pasaAltos, double fc, double fs);      // Butterworth de 2.º orden (dos seguidos = Linkwitz-Riley de 4.º)
    void limpiar() { z1 = z2 = 0.0; }
    double paso (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

struct PasaTodo   // H(z) = (a + z^-1) / (1 + a z^-1)
{
    double a = 0.0, x1 = 0.0, y1 = 0.0;
    void limpiar() { x1 = y1 = 0.0; }
    double paso (double x)
    {
        const double y = a * x + x1 - a * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

// Lo que dio un golpe: cómo suman el bombo y el bajo en los graves, en dB (+3 = suman del todo, negativo = se restan).
struct Golpe
{
    float antes = 0.0f;      // con el bajo como entra (sin girar ni correr)
    float ahora = 0.0f;      // como sale
    float mejor = 0.0f;      // lo que daría con el mejor giro
    float conviene = 0.0f;   // en qué grados habría que poner el GIRO para eso
    bool vale = false;       // había bombo y bajo para medir
    // FASE AUTO en este golpe: cómo lo decidió (−1 apagada · 0 nada todavía · 1 patrón · 2 siguió la nota · 3 escuchó · 4 no supo),
    // qué parte de la ventana estuvo girado (0 a 1) y cuántos grados, contra el bajo como entra
    int autoModo = -1;
    float autoParte = 0.0f, autoGrados = 0.0f;
};

// Lo que el hilo del audio lee de la ventana.
struct Ajustes
{
    std::atomic<float> baja { 30.0f / PISO_DB };   // 0 a 1 (1 = −36 dB)
    std::atomic<float> giro { 0.0f };              // grados, de −180 a 180
    std::atomic<float> correr { 0.0f };            // ms, de −10 a 10
    std::atomic<float> corte { 150.0f };           // Hz
    std::atomic<float> umbral { 0.25f };           // qué tan fuerte tiene que ser un golpe, contra el más fuerte que vio
    std::atomic<int> ritmo { 2 };
    std::atomic<int> ritmoTipo { 0 };              // 0 derecho · 1 tresillo · 2 con puntillo
    std::atomic<int> dispara { DISPARA_BOMBO };
    // el LFO
    std::atomic<float> fase { 0.0f };              // de 0 a 1: en qué parte del ciclo arranca la forma (solo a TEMPO)
    std::atomic<float> swing { 0.0f };             // de 0 a 1: atrasa los ciclos pares (solo a TEMPO)
    std::atomic<float> pwm { 0.0f };               // de −1 a 1: estira (o aprieta) la primera mitad de la forma
    std::atomic<float> suave { 0.0f };             // de 0 a 1: cuánto se redondea la forma dibujada
    std::atomic<bool> todo { true };               // el bombeo baja todo (false: solo los graves, debajo del corte)
    std::atomic<bool> manual { false };
    std::atomic<bool> autoFase { false };          // FASE AUTO (vale recién con prepararFaseAuto hecho)
    std::atomic<float> autoCuanto { 1.0f };        // de 0 a 1: cuánto del giro que pide se aplica
};

// Lo que el hilo del audio le deja a la ventana para dibujar el visor: una pantalla de columnas que se va llenando.
struct Visor
{
    std::array<std::atomic<float>, NC> kMin, kMax, aMin, aMax, dMin, dMax, g;
    std::array<std::atomic<bool>, NC> golpe;
    std::atomic<float> pos { 0.0f };          // por dónde va el cursor, de 0 a 1
    std::atomic<float> gan { 1.0f };          // la ganancia del bombeo ahora
    std::atomic<float> x { 1.0f };            // por dónde va el ciclo de la forma, de 0 a 1
    // Para que la ventana mueva el cursor parejo entre un bloque y el siguiente (Seguidor.h): a qué velocidad iba el ciclo al
    // final del bloque, cuándo se anotó (con el reloj de la ventana) y cada cuánto llegan los bloques.
    std::atomic<float> vel { 0.0f };          // ciclos por segundo
    std::atomic<double> msX { -1.0e12 };
    std::atomic<float> periodoMs { 10.0f };
    std::atomic<int> serie { 0 };             // impar mientras el audio está anotando esos cuatro
    std::atomic<float> cicloFin { 1.0f };     // dónde cortó el último ciclo el golpe siguiente (1 = entró entero)
    std::atomic<float> negras { 4.0f };       // cuántas negras entran en la pantalla
    std::atomic<float> compas { 4.0f };       // cuántas negras tiene un compás
    std::atomic<int> num { 4 }, den { 4 };    // el compás del tema, como lo dice el DAW (para la regla del visor)
    std::atomic<juce::int64> pagina { 0 };    // qué pantalla es (para numerar los compases)
    std::atomic<bool> ciclo { false };        // la pantalla es un ciclo de la forma (modo MANUAL)
    std::atomic<bool> sonando { false };
    Visor()
    {
        for (int i = 0; i < NC; ++i)
        {
            kMin[(size_t) i] = 0.0f; kMax[(size_t) i] = 0.0f; aMin[(size_t) i] = 0.0f; aMax[(size_t) i] = 0.0f;
            dMin[(size_t) i] = 0.0f; dMax[(size_t) i] = 0.0f; g[(size_t) i] = 1.0f; golpe[(size_t) i] = false;
        }
    }
};

class Motor : public FuenteBombeo
{
public:
    struct Tiempo
    {
        bool sonando = false;
        double ppq = 0.0;      // en qué negra está el tema al empezar el bloque
        double bpm = 120.0;
        int num = 4, den = 4;
    };

    Ajustes aj;
    Visor visor;

    Motor();
    void preparar (double fs);
    void reiniciar();
    int margen() const { return margenVivo.load (std::memory_order_relaxed); }   // la demora del bajo que está usando, en muestras
    int margenLleno() const { return Mlleno; }                          // los 10 ms, haga falta o no
    void ponerSinMargen (bool si) { sinMargenPedido.store (si); }       // a TEMPO no hace falta demorar nada (vale desde el próximo reiniciar)
    int margenPrecision() const { return Mprec; }                       // los 40 ms de FASE AUTO en PRECISIÓN
    void ponerPrecision (bool si) { precisionPedida.store (si); }       // el margen pasa a 40 ms (vale desde el próximo reiniciar)
    void prepararFaseAuto();                                            // reserva la memoria de FASE AUTO: nunca en el hilo del audio
    bool faseAutoLista() const { return autoLista.load (std::memory_order_acquire); }
    const FaseAuto& faseAuto() const { return fa; }                     // para las pruebas
    // FuenteBombeo: cuánto va a quedar del bajo en cada hora del reloj de FASE AUTO (solo desde procesar)
    void ganancias (std::int64_t t0, int cuantos, int paso, float* g, float* gh) const override;
    void ponerRetardoBombo (int muestras) { retardoPedido.store (juce::jlimit (0, RETARDO_MAX, muestras)); }
    void ponerForma (const Tabla&);                                     // desde la ventana: la forma nueva
    // canales: el bajo (1 o 2), se procesa en el lugar. bombo: en mono, o nullptr si no hay. midi: en qué muestras del bloque
    // entró una nota. apagado: el audio sale como entró (demorado igual), y se sigue midiendo.
    void procesar (float* const* canales, int numCanales, const float* bombo, int n, const Tiempo&, const int* midi, int nMidi, bool apagado);

    // lo que mira la ventana
    bool sacarGolpe (Golpe&);                                           // los golpes medidos, de a uno
    std::atomic<float> nivelBombo { 0.0f }, nivelBajo { 0.0f };
    std::atomic<int> golpesVistos { 0 };
    std::atomic<int> autoModo { 0 };                                    // FASE AUTO ahora: 0 nada · 1 patrón · 2 sigue · 3 escucha · 4 no sabe
    std::atomic<float> autoMezcla { 0.0f };                             // cuánto del grave sale girado ahora (0 = seco)
    std::atomic<double> msUltimoGolpe { -1.0e12 }, msUltimoDisparo { -1.0e12 };
    // para las pruebas: la hora (en muestras) de los últimos golpes que encontró
    std::array<std::atomic<juce::int64>, 64> registro;
    std::atomic<int> nRegistro { 0 };

private:
    struct Cola   // horas de golpes o de disparos, en orden (solo la toca el hilo del audio)
    {
        static constexpr int N = 128;
        std::array<juce::int64, N> v {};
        int de = 0, cuantos = 0;
        bool vacia() const { return cuantos == 0; }
        juce::int64 frente() const { return v[(size_t) de]; }
        juce::int64 en (int k) const { return v[(size_t) ((de + k) % N)]; }   // el que está k lugares atrás del frente
        void poner (juce::int64 t) { if (cuantos < N) { v[(size_t) ((de + cuantos) % N)] = t; ++cuantos; } }
        juce::int64 sacar() { const auto t = v[(size_t) de]; de = (de + 1) % N; --cuantos; return t; }
        void vaciar() { de = cuantos = 0; }
    };

    bool tomarForma();      // true si entró una forma nueva
    void alisar (double medio);
    void ponerCorte (double fc);
    double formaEn (double x, double d) const;
    void abrirVentana (juce::int64 t);
    void cerrarVentana();
    void volcarColumna();

    double fs = 48000.0;
    int M = 480, Mlleno = 480, Mprec = 1920, retardo = 0;
    std::atomic<int> retardoPedido { 0 };
    std::atomic<bool> sinMargenPedido { false }, precisionPedida { false };
    std::atomic<int> margenVivo { 480 };
    double antS = 240.0, sepS = 3840.0, ventS = 14400.0;
    juce::int64 reloj = 0;
    bool primero = true;

    // la forma
    Tabla tabla {}, tablaNueva {};
    Tabla tablaSuave {};                      // la dibujada, promediada (3 ms, o más con SUAVE): un salto a pico no hace clic
    std::array<double, NT + 1> acum {};
    double suaveHecho = -1.0;
    bool suaveSucia = true;
    juce::SpinLock llaveForma;
    std::atomic<bool> hayFormaNueva { false };

    // el bajo
    static constexpr int NB = 1 << 16;
    std::array<std::vector<float>, 2> anilloB;
    std::array<Biquad, 2> lp1, lp2, hp1, hp2;
    std::array<std::array<PasaTodo, 4>, 2> pa, pb;
    std::array<Biquad, 2> lpSeco;
    // El medidor (0.3.0): los graves como salen, y sus dos mitades a 90°, pasados por el mismo filtro que el bombo. Así el
    // medidor compara el bombo con lo que de verdad sale (el cruce atrasa los graves; hasta la 0.2.2 eso no se veía).
    std::array<Biquad, 2> lpMs, lpMi, lpMq;
    double fcSuave = 150.0;
    double corrSuave = 0.0;
    double dI = 0.0, dQ = 0.0, cS = 1.0, sS = 0.0, cosG = 1.0, sinG = 0.0, cV = 1.0, sV = 0.0, mG = 0.0;
    double piso = 1.0, tM = 0.0, mixP = 0.0;
    std::array<Biquad, 2> lpMd;               // el medidor: los graves del bajo entero cuando sale corrido (CORRER fuera de 0)
    bool corrVivo = false, medidorVivo = false;
    double kTh = 0.0, kV = 0.0, kPiso = 0.0, kCorr = 0.0, kTodo = 0.0, pasoG = 0.0, pasoMix = 0.0;

    // el bombo
    static constexpr int NK = 1 << 14;
    std::vector<float> anilloK, anilloKc;     // sus graves · crudo (para FASE AUTO)
    std::array<Biquad, 2> lpK;
    double rap = 0.0, len = 0.0, pico = 0.0;
    double kRapA = 0.0, kRapS = 0.0, kLenA = 0.0, kLenS = 0.0, decPico = 1.0;
    std::vector<double> histRap;
    int ih = 0;
    juce::int64 ultimoGolpe = 0;
    Cola golpes, disparos;

    // el bombeo
    int disparaAntes = -1;
    // lo que venía puesto en el bloque anterior: si algo cambió, la forma llega al valor nuevo en 8 ms aunque el escalón sea chico
    int ritmoAntes = -1, tipoAntes = -1, manualAntes = -1;
    double faseAntes = -1.0, swingAntes = -1.0, pwmAntes = -9.0, suaveAntes = -1.0;
    bool forzarDesvio = false;
    bool hayT0 = false, enRampa = false;
    juce::int64 t0 = 0;
    double rampaDur = 1.0, rampaFin = 1.0, fUlt = 1.0;
    // contra los clics: si la forma pega un salto (cambio de forma, de ritmo o de disparo con el tema sonando), se llega en 8 ms
    double fSal = 1.0, desvio = 0.0, saltoF = 0.02;
    int nDesvio = 0, desvS = 384;
    bool hayF = false;
    double ppqLibre = 0.0;

    // FASE AUTO
    FaseAuto fa;
    std::atomic<bool> autoLista { false };
    juce::CriticalSection llaveAuto;          // reservar su memoria: de a uno (nunca la toma el hilo del audio)
    double faFs = 0.0;
    bool autoVivo = false;                    // el motor de FASE AUTO está recibiendo
    int autoAdel = 0, autoRetardo = 0;        // muestras que el bajo va adelantado a mano (eso no se conoce todavía) · el retardo con el que arrancó
    juce::int64 baseAuto = 0;                 // la hora nominal del cero del reloj de FASE AUTO
    std::array<Biquad, 2> lpA, hpA;           // el cruce y el par de 90° de lo que ya llegó (en mono), M muestras antes de que salga
    std::array<PasaTodo, 4> paA, pbA;
    double aTh = 0.0, aThDesde = 0.0, aThDelta = 0.0, aMix = 0.0, aMixDesde = 0.0, aMixHasta = 0.0, cA = 1.0, sA = 0.0;
    int aThK = 0, aThN = 0, aMixK = 0, aMixN = 0, rampaAuto = 240;
    double vAm = 0.0, vAx = 0.0, vAy = 0.0;   // para el medidor: cuánto y hacia dónde giró en la ventana
    // el giro que deja el bajo como ENTRA (intacto, antes del cruce): es el «neutro» cuando no hay bombeo ni nada andando
    double d0I = 0.0, d0Q = 0.0, c0 = 1.0, s0 = 0.0;
    void soltarAuto();                        // de vuelta al seco, en 5 ms
    // lo del bloque que hace falta para saber cuánto va a quedar del bajo más adelante (ganancias)
    struct Pulso
    {
        int dispara = DISPARA_TEMPO;
        double Lb = 1.0, Ls = 1.0, faseLfo = 0.0, swing = 0.0, parte1 = 1.0, medioPwm = 0.5, dSuave = 0.0, f0 = 1.0, ppq = 0.0, porMuestra = 0.0;
        bool hayPwm = false;
        juce::int64 reloj = 0;
        int LAT = 0;
    } pulso;

    // el medidor
    bool ventana = false;
    juce::int64 vInicio = 0;
    int vN = 0;
    double vA = 0.0, vD0 = 0.0, vKD0 = 0.0, vD1 = 0.0, vKD1 = 0.0, vB11 = 0.0, vB22 = 0.0, vB12 = 0.0, vC = 0.0, vS = 0.0, vDI = 0.0, vDQ = 0.0;
    juce::AbstractFifo fifo { 64 };
    std::array<Golpe, 64> medidos;

    // el visor
    int vCol = -1, cN = 0;
    float cKmin = 0.0f, cKmax = 0.0f, cAmin = 0.0f, cAmax = 0.0f, cDmin = 0.0f, cDmax = 0.0f;
    double cG = 0.0;
    bool cGolpe = false;
    juce::int64 paginaAntes = 0;
    double xAntes = 1.0, dxUlt = 0.0;         // cuánto avanza el ciclo por muestra (para el cursor de la ventana)
    Periodo periodo;
};
} // namespace skzb
