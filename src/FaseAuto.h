#pragma once
#include <array>
#include <cstdint>
#include <vector>

// SKZ BINARY · FASE AUTO: el motor «vigía» del banco de pruebas (medido el 06/12),
// pasado a C++ para correr muestra por muestra en el hilo del audio. No usa JUCE: el probador lo corre suelto.
//
// Tres maneras de saber qué va a sonar, las tres sin mirar el futuro (salvo el anticipo declarado, L):
//   PATRÓN   Si el bajo viene repitiendo lo de hace 1, 2, 4, 8 o 16 golpes, ya se sabe qué va a sonar en este: se decide con
//            aquel golpe (el giro de cada nota, o quedarse seco) y cada rampa cae justo antes de su nota.
//   SIGUE    Si no hay patrón pero el bajo viene sonando, se sigue la nota repitiendo su última vuelta.
//   ESCUCHA  Si no se sabe nada (nota nueva, oscilador libre), queda seco, escucha 50 ms de la nota (o una vuelta y cuarto, si
//            la nota ya se conoce) y recién gira.
// Y un VIGÍA: cada 2,5 ms compara lo que suena con lo que se predijo. Si no coincide, vuelve al seco y escucha.
//
// Reglas que no cambian: «si no sé, no toco» (seco de verdad) y «si gana menos de 0,5 dB, no toco».
//
// Todo va sobre un reloj propio, «lo que ya se oyó» (T, en muestras desde el último reiniciar). Con anticipo L, lo que se
// decide en T suena en T − L: el motor de afuera demora el bajo eso, y le pide acá los giros con la hora de lo que sale.
namespace skzb
{
// Cuánto va a quedar del bajo en cada momento (el bombeo), para pesar cada tramo como va a sonar.
struct FuenteBombeo
{
    virtual ~FuenteBombeo() = default;
    // para las horas t0, t0+paso, t0+2·paso… («cuantos» valores, en el reloj de FaseAuto): g = lo que queda del grave ·
    // gh = lo que queda de los agudos
    virtual void ganancias (std::int64_t t0, int cuantos, int paso, float* g, float* gh) const = 0;
};

class FaseAuto
{
public:
    using i64 = std::int64_t;
    enum Modo { NINGUNO = 0, PATRON = 1, SIGUE = 2, ESCUCHA = 3, NADA = 4 };
    // Una rampa de 5 ms que empieza en «ini»: a girado (con el giro th, en radianes, por el arco más corto) o al seco.
    struct Evento { i64 ini = 0; int largo = 1; bool giro = false; double th = 0.0; };
    struct Cuenta { int golpes = 0, patron = 0, sigue = 0, escucha = 0, rapida = 0, nada = 0, vigia = 0, giros = 0, secos = 0; };

    void preparar (double fs, double segundosDeHistoria = 10.0);   // reserva la memoria: nunca en el hilo del audio
    bool lista() const { return N > 0; }
    double frecuencia() const { return fs; }
    void reiniciar();                                               // olvida todo; el reloj vuelve a 0 (no reserva nada)

    // Una muestra de lo que ya se oyó, todas de la misma hora: el bombo seco, el bajo seco, sus agudos y sus graves del
    // cruce, y el grave por el par de 90° (I y Q). El reloj avanza uno.
    void entra (float bombo, float bajoSeco, float agudos, float graves, float I, float Q);
    void golpe (i64 t);                                             // el bombo arrancó en t (puede ser unas muestras antes o después de T)
    // Después de cada «entra»: corre lo que toque (un golpe, el vigía, la escucha). L = anticipo, en muestras.
    // conCruce: el seco contra el que se compara es el del cruce (agudos + graves, con bombeo); si no, el bajo entero (con su bombeo, si bombea).
    void paso (int L, const FuenteBombeo&, bool conCruce);
    bool sacar (i64 horaDeLoQueSale, Evento&);                     // las rampas cuya hora ya llegó, de a una

    i64 hora() const { return T; }
    Modo modo() const { return E.modo; }
    Modo modoDelGolpe() const { return modoGolpe; }                 // cómo se decidió el último golpe
    // cómo terminó el golpe que arrancó en t: por patrón, siguiendo la nota, escuchando (el vigía lo frenó y volvió a mirar) o sin saber
    Modo modoDelGolpeEn (i64 t) const
    {
        for (int j = nG - 1; j >= 0 && j > nG - 8; --j)
            if (gkEn (j) == t) return modos[(size_t) (j & 63)];
        return NINGUNO;
    }
    bool girado() const { return E.girado; }
    const Cuenta& cuenta() const { return cta; }
    double puntaje (int cual) const { return punt[(size_t) cual]; }   // de los atrasos 1, 2, 4, 8 y 16 golpes; −1 = todavía nada
    double ultimoPeriodo() const { return nConocidos > 0 ? conocidos[0] : 0.0; }
    // para las pruebas: el período (en muestras) de lo último que sonó en I, mirando n muestras para atrás
    double periodoDeLoUltimo (int n) { return periodo (T - n, n); }
   #if SKZ_FA_MIDE
    // solo en el programa de pruebas: en qué se va el tiempo (ms acumulados; unos adentro de otros)
    struct Medida { double periodo = 0.0, seguir = 0.0, evaluar = 0.0, bombeo = 0.0, puntuar = 0.0, golpe = 0.0, vigia = 0.0; };
    mutable Medida medida;
   #endif

private:
    struct Parecido { double q = 0.0, ra = 1.0; };
    enum Pred { NINGUNA = 0, HISTORIA = 1, TABLA = 2, CEROS = 3 };

    i64 minimo() const { return T - (i64) N + 8 > 0 ? T - (i64) N + 8 : 0; }   // lo más viejo que se guarda
    i64 gkEn (int i) const { return gk[(size_t) (i & 63)]; }
    double picoEn (i64 hasta) const;
    double mediaNivel (i64 desde, int n) const;
    Parecido parecido (i64 a, i64 b, int n) const;
    i64 fuente (int i, int atraso) const;
    void puntuar (int j);
    void planear (i64 ini, bool giro, double th);
    void olvidarPlan();
    void alGolpe (int i);
    bool seguir (i64 desde, bool medir, i64 ini, double P);
    void vigia();
    void escuchar();
    void anotar (double P);
    double periodo (i64 desde, int n);
    void leer (const std::vector<float>& anillo, i64 desde, int n, std::vector<float>& a, int en = 0) const;
    double evaluar (int n, double& th) const;
    void predEn (int k, double& pr, double& pi, double& pb) const;

    double fs = 48000.0;
    int N = 0;
    i64 mascara = 0;
    std::vector<float> rK, rB, rAlto, rBajo, rI, rQ;      // la historia, por hora
    i64 T = 0;
    int r = 240, W = 14400, d = 48, H = 120, B = 480, atras = 400, pasoZ = 4, pasoP = 8, pasoA = 16, pasoF = 1, nTramo = 0, nPer = 0;
    int resto = 0;                                         // T % H, llevado a mano (y el bloque de 2,5 ms en el que cae T)
    i64 ibT = 0;
    int L = 0;
    bool conCruce = true;
    const FuenteBombeo* bombeo = nullptr;

    // dónde suena el bajo: el máximo de cada bloque de 2,5 ms (del grave seco)
    std::array<float, 1024> bloques {};
    i64 ibAct = -1;

    // las notas del bajo (detector de envolvente, el del banco)
    double nRap = 0.0, nLen = 0.0, nPico = 0.0, cRapA = 0.0, cRapS = 0.0, cLenA = 0.0, cLenS = 0.0, nDec = 1.0;
    std::vector<double> nHist;
    int nIh = 0;
    i64 nUlt = 0, nSep = 2400;
    std::array<i64, 256> notas {};
    int nNotas = 0;

    // los golpes del bombo
    std::array<i64, 64> gk {};
    std::array<Modo, 64> modos {};
    int nG = 0, iSig = 0, porPuntuar = -1;
    std::array<double, 5> punt { -1.0, -1.0, -1.0, -1.0, -1.0 };

    // el plan
    struct Estado
    {
        bool girado = false, planGirado = false;
        double th = 0.0, planTh = 0.0;
        Modo modo = NINGUNO;
        i64 tOn = -1, tTry = -1;
    } E;
    struct Ventana { bool hay = false; int i = 0; i64 t = 0, fin = 0; } win;
    std::array<Evento, 16> pend {};
    int nPend = 0;
    struct { Pred tipo = NINGUNA; i64 t0 = 0; int len = 0; i64 src = 0; } pred;
    std::array<double, 6> conocidos {};
    int nConocidos = 0;
    Modo modoGolpe = NINGUNO;
    Cuenta cta;

    // tramos de trabajo (reservados en preparar)
    mutable std::vector<float> tK, tI, tQ, tAlto, tBajo, tB, tG, tGh;
    std::vector<float> pI, pQ, pBajo;
    std::vector<float> lI, lQ, lBajo, lAlto, lB;           // la última vuelta de la nota, copiada de corrido
    std::vector<double> xPer, xDec, acD, xFin;
    std::array<double, 72> cosT {}, sinT {};               // los 72 giros que se prueban
};
} // namespace skzb
