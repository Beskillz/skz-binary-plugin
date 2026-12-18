#pragma once
#include "Procesador.h"
#include "Estilo.h"
#include "PintarUtil.h"
#include "Soporte.h"
#include "Regla.h"
#include "Escena.h"
#include <deque>

// SKZ BINARY · la ventana. Sale del boceto A «La forma», con la frase del C arriba y el modo MANUAL.
// Desde la 0.2.0 la forma está siempre en el
// visor, lista para retocar, con la onda de la pista atrás; abajo van los mandos del LFO y la grilla de 16 formas. Lo del bombo
// (por dónde llega, el canal, la tira de golpes) aparece solo cuando se elige que lo dispare el bombo.
// Todo se dibuja a mano sobre una base de 1100 × 620 que se agranda o se achica entera (la ventana guarda la proporción).
// Cada cosa que se puede tocar es una «zona» (un rectángulo con su nombre) que se anota al dibujar; el mouse busca en esa lista.
// Con el plugin puesto en EL BOMBO (emisor) la ventana es otra, chica: ahí no hay nada que ajustar. Dice en qué nota está el bombo.
// Desde la 0.2.1 el visor se dibuja al ritmo de la pantalla (60 veces por
// segundo o las que dé el monitor) y solo ese pedazo; el resto de la ventana sigue con su reloj de 30. El cursor y las ondas se
// mueven parejo aunque el audio llegue en bloques (Seguidor.h).
// Desde la 0.2.2 el visor lleva
// arriba una regla con el lugar del compás de cada línea (Regla.h) y, al lado de GRILLA, cuánto vale cada columna.
// Desde la 0.3.0 FASE AUTO es un botón al lado
// de la frase, también en Simple. Con ella prendida el panel del bombo queda a la vista aunque el bombeo vaya a TEMPO (lo
// necesita para girar), la frase dice qué hizo en el último golpe y, en Avanzado, el GIRO pasa a ser CUÁNTO GIRA y aparece
// la llave PRECISIÓN / CERO LATENCIA.
// Desde la 0.3.1
// hay dos ventanas de verdad distintas. SENCILLO, que es como arranca siempre: la perilla grande
// de cuánto baja y el ritmo a la izquierda, la forma grande con la pista atrás (se ve, no se dibuja) y abajo las 16 formas;
// FASE AUTO al lado de la frase. AVANZADO: todo lo de antes (dibujar, los mandos del LFO, qué lo dispara, qué baja, A MANO).
// Desde la 1.0.0 la ventana tiene cielo, y en
// SENCILLO el visor es un terreno: el sol late con el bombo, los lomos son los golpes que ya pasaron y, en el corte de adelante, se
// ve lo que suena (Escena.h). Cuánto se mueve se elige con MOVIMIENTO (en AVANZADO, o con clic derecho en el visor).
class Editor final : public juce::AudioProcessorEditor, public juce::TooltipClient, private juce::Timer
{
public:
    explicit Editor (Procesador&);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { abajo (e.position / k, e.mods); }
    void mouseDrag (const juce::MouseEvent& e) override { arrastre (e.position / k, e.mods); }
    void mouseUp (const juce::MouseEvent& e) override { arriba (e.position / k); }
    void mouseMove (const juce::MouseEvent& e) override { paso (e.position / k); }
    void mouseExit (const juce::MouseEvent&) override { raton = { -1000.0f, -1000.0f }; setMouseCursor (juce::MouseCursor::NormalCursor); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { doble (e.position / k, e.mods); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { rueda (e.position / k, w.deltaY, e.mods); }
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;

private:
    enum Id
    {
        Z_NADA = 0, Z_SIMPLE, Z_AVANZADO, Z_ES, Z_EN, Z_FIX, Z_ACT, Z_VERSION, Z_TOCAR, Z_DEMO,
        Z_PERILLA, Z_FORMA, Z_RITMO, Z_TIPO_RITMO, Z_DISPARA, Z_LLEGA, Z_ROL, Z_CANAL,
        Z_RANGO, Z_TODO, Z_USAR, Z_IMAN, Z_GRILLA, Z_TIPO, Z_DESHACER, Z_LIMPIAR, Z_VISOR, Z_AUTO, Z_AUTO_MODO, Z_MANUAL
    };
    // los cuatro primeros, en el panel A MANO; los cuatro que siguen, el LFO; el último va en el lugar del GIRO con FASE AUTO prendida
    enum { R_GIRO = 0, R_CORRER, R_CORTE, R_UMBRAL, R_FASE, R_SWING, R_PWM, R_SUAVE, R_CUANTO, R_MOVER, N_RANGOS };
    enum { N_A_MANO = 4 };
    struct Zona
    {
        juce::Rectangle<float> r;
        int id = 0, dato = 0;
        const char* es = nullptr;
        const char* in = nullptr;
        bool vale = true;
        int parte = -1;      // a qué pedazo de la ventana pertenece (cuando se redibuja un pedazo solo, se renuevan las suyas)
    };
    struct Geo { bool uno = false; float x0 = 0, an = 0, yT = 0, yB = 0, alto = 0, w = 0, h = 0, ox = 0, oy = 0; };
    struct Manija { int i = 0; bool curva = false; float x = 0, y = 0; };
    struct Paso { skzb::Puntos p; int sel = -1; bool propia = false; int forma = 0; };
    struct Busqueda { skz::soporte::Novedad n; int estado = 0; double cuando = 0.0; };   // 0 sin buscar · 1 buscando · 2 hecha
    static Busqueda& busquedaSola() { static Busqueda b; return b; }

    // ── dibujar (Editor.cpp)
    void pintarBarra (juce::Graphics&);
    void pintarFrase (juce::Graphics&, juce::Rectangle<float>);
    void pintarVisor (juce::Graphics&, juce::Rectangle<float>);
    void pintarTerreno (juce::Graphics&, juce::Rectangle<float>);   // el visor de SENCILLO: el sol, los golpes que pasaron y lo que suena
    void pintarFrente (juce::Graphics&, juce::Rectangle<float>, const Geo&, float prof, bool linea);   // lo de abajo de la forma (linea = false) y la forma (true)
    void pintarBarras (juce::Graphics&, const Geo&, float prof, bool conEntra = false);   // conEntra: arriba de cada barra, una rayita con cómo entra (AVANZADO)
    void pintarBusca (juce::Graphics&, juce::Rectangle<float>);     // FASE AUTO recién prendida: las dos ondas que se buscan
    void caminoForma (juce::Path&, const Geo&, int desde, int hasta, float prof) const;   // la forma, del punto «desde» al «hasta»
    float profundidad() const;                    // cuánto se hunde la forma en SENCILLO, según la perilla (0 a 1)
    void latir();                                 // ¿entró un golpe? Si entró, late el cielo y saltan chispas
    void latirEmisor();
    void menuMovimiento();
    void leerMovimiento();
    void pintarOndas (juce::Graphics&, const Geo&);
    void pintarRegla (juce::Graphics&, const Geo&, bool abajo = false);
    juce::String textoGrilla (bool largo) const;  // cuánto vale cada columna de la grilla: «cada línea = 1/32»
    void pintarBanda (juce::Graphics&, juce::Rectangle<float>);
    void pintarTira (juce::Graphics&, juce::Rectangle<float>);
    void pintarDock (juce::Graphics&, juce::Rectangle<float>);
    void pintarFormas (juce::Graphics&, juce::Rectangle<float>, float altoBoton, bool conBaja);   // las 16 formas (Sencillo y Avanzado)
    void pintarCuarta (juce::Graphics&, juce::Rectangle<float>);    // la caja del bombo (o, en la app, la del bajo de muestra)
    void pintarColumna (juce::Graphics&, juce::Rectangle<float>);   // SENCILLO: la perilla grande y el ritmo
    void pintarAbajo (juce::Graphics&, juce::Rectangle<float>);     // SENCILLO: las formas y, si hace falta, la caja del bombo
    void pintarAvanzado (juce::Graphics&, juce::Rectangle<float>);
    void pintarEmisor (juce::Graphics&);
    void pintarNota (juce::Graphics&, juce::Rectangle<float>);   // la nota del bombo, en la ventana del emisor
    void pintarPerilla (juce::Graphics&, juce::Rectangle<float>);
    void pintarAguja (juce::Graphics&, juce::Rectangle<float>);
    void pintarRango (juce::Graphics&, juce::Rectangle<float>, int cual, bool vale = true);
    juce::String nombreRitmo() const;
    void caja (juce::Graphics&, juce::Rectangle<float>);
    void chip (juce::Graphics&, juce::Rectangle<float>, const juce::String&, bool puesto, int id, int dato, const char* es, const char* in,
               bool vale = true, float px = 11.5f);
    float filaDeChips (juce::Graphics&, float x, float y, float alto, const juce::StringArray& nombres, int puesto, int id, const int* datos,
                       const char* es, const char* in, bool vale = true, float px = 11.5f, float anchoFijo = 0.0f);
    void titulo3 (juce::Graphics&, const juce::String&, float x, float yBase);
    void zona (juce::Rectangle<float> r, int id, int dato = 0, const char* es = nullptr, const char* in = nullptr, bool vale = true) { zonas.push_back ({ r, id, dato, es, in, vale, parteAhora }); }
    juce::String T (const char* es, const char* in) const { return juce::String::fromUTF8 (en ? in : es); }
    juce::Rectangle<float> rectVisor() const;     // el lienzo del visor (sin las herramientas del MANUAL), en la base
    juce::Rectangle<int> pixelesDelVisor() const; // ese lienzo, en píxeles de la ventana
    juce::Rectangle<int> pixeles (juce::Rectangle<float>) const;   // un rectángulo de la base, en píxeles de la ventana
    float valorLuz() const;                       // la luz de LO DISPARA, de 0 a 1
    void pintarLuz (juce::Graphics&);             // esa luz sola, sin el resto de los mandos
    void seguirVisor();                           // una vez por dibujo del visor: por dónde va el cursor y qué ondas ya se muestran
    bool hayMovimiento() const;                   // suena el tema o pasa audio: el cursor se mueve
    void cuadro();                                // en cada cuadro de la pantalla
    Geo geoVisor() const;
    std::vector<Manija> manijas (const Geo&) const;
    juce::String textoVersion (bool largo) const;
    juce::String textoRango (int cual) const;
    float valorRango (int cual) const;
    static void limitesRango (int cual, float& mn, float& mx, float& paso, float& fabrica);

    // ── las manos (EditorManos.cpp)
    void abajo (juce::Point<float>, juce::ModifierKeys);
    void arrastre (juce::Point<float>, juce::ModifierKeys);
    void arriba (juce::Point<float>);
    void paso (juce::Point<float>);
    void doble (juce::Point<float>, juce::ModifierKeys);
    void rueda (juce::Point<float>, float dy, juce::ModifierKeys);
    const Zona* zonaEn (juce::Point<float>) const;
    const Zona* zonaDe (int id, int dato = 0) const;
    const Manija* cerca (const std::vector<Manija>&, juce::Point<float>) const;
    juce::Point<float> aValor (juce::Point<float>, bool libre) const;
    void ponerRango (int cual, float valor);
    void abrirGesto (juce::AudioParameterFloat&);
    void cerrarGesto();
    void ponerParam (juce::AudioParameterFloat&, float valor);
    void cambio();                                  // después de tocar proc.e
    void guardarPaso();
    void ponerPuntos (const skzb::Puntos&, int sel);
    void ponerTipo (int i, char tipo);
    void deshacer();
    void elegirForma (int i);
    void ponerIdioma (bool ingles);
    void ponerAvanzado (bool);
    void sincronizar();                             // el estado cambió por afuera (se abrió un proyecto)
    void acomodarVentana();
    void leer (float dt);
    void timerCallback() override;
    void menuRedes();
    void abrirInstructivo();
    void menuActualizar();
    void botonFix();
    void anotarFix (const juce::String& escrito, int gravedad, const juce::String& quien, const juce::Image& captura, bool mandar);
    void mandarFix (const juce::String& id);
    void botonActualizar();
    void mostrarActualizacion (const skz::soporte::Novedad&);
    void instalarActualizacion (const skz::soporte::Novedad&);
    void buscarSola();
    bool hayNovedad() const { const auto& b = busquedaSola(); return b.estado == 2 && b.n.conexion && b.n.firmada && b.n.hay; }
    void pruebas();
    juce::String gestos();
    void refrescar();

    Procesador& proc;
    skz::Aspecto aspecto;
    juce::DrawableButton bRedes { "BE SKILLZ", juce::DrawableButton::ImageFitted };
    juce::TooltipWindow avisos { this, 650 };

    // la ventana
    bool en = false, avanzado = false, app = false, chico = false, esInstalada = false;
    float k = 1.0f, baseW = 1100.0f, baseH = 620.0f;
    std::vector<Zona> zonas;
    juce::Point<float> raton { -1000.0f, -1000.0f };
    double tAbierto = 0.0, tAntes = 0.0, msPintar = 0.0, tEscala = 0.0;
    int cambioVisto = 0, cuadros = 0, parteAhora = -1;
    bool escalaSucia = false, acomodando = false;

    // el visor, parejo: el cursor con velocidad propia y las ondas que aparecen a medida que el cursor pasa
    struct OndasVistas
    {
        std::array<float, skzb::NC> kMin {}, kMax {}, aMin {}, aMax {}, dMin {}, dMax {};
        int hasta = 0;       // hasta qué columna están copiadas
        bool hay = false;
    };
    std::unique_ptr<juce::VBlankAttachment> alRitmoDeLaPantalla;
    skzb::Seguidor seguidor;
    OndasVistas ondas;
    double tVisor = -1.0, msMovio = -1.0e12, tVblank = -1.0, msVblank = 16.7;
    int nVblank = 0;
    juce::Rectangle<float> rectLuz;               // dónde quedó la luz de LO DISPARA la última vez que se dibujaron los mandos
    bool motorPuesto = false;
    double msNominal = 16.7;                      // cada cuánto le toca dibujarse al visor
    int cuadrosVistos = 0, cuadrosTarde = 0;      // con algo sonando: cuántos cuadros del visor salieron, y cuántos llegaron tarde
    float cursorX = 0.0f, cursorAlfa = 0.0f, dtVisor = 0.0f;
    // cuántos cuadros por segundo dibuja el visor de verdad (para las pruebas y para el FIX)
    double cuadroSuma = 0.0, cuadroPeor = 0.0, cuadrosSeg = 0.0, cuadroPeorVisto = 0.0, msPedazo = 0.0;
    int cuadroCuenta = 0, pedazos = 0;

    // la regla del visor (Regla.h): se hace una vez y se guarda hasta que cambie algo de lo que depende
    struct ReglaHecha
    {
        int ritmo = -1, tipo = -1, num = 0, den = 0, hasta = 0;
        float fase = -1.0f, swing = -1.0f, pwm = -9.0f, an = -1.0f, pasoFino = 0.0f;
        bool aTempo = false;
        std::vector<skzb::Marca> marcas;
        juce::StringArray nombres;
        std::vector<float> anchos;
        juce::String dice;                        // lo que muestra, para las pruebas
    };
    ReglaHecha regla;

    // lo que se mueve
    skzb::Escena escena;
    float movimiento = 0.7f;                      // de 0 (Preciso: todo quieto) a 1 (Show)
    float cursorAntes = 0.0f;
    int negraAntes = 0;
    double msLatido = -1.0e12, disparoVisto = 0.0, buscaDesde = -1.0e12;
    float nivelLento = 0.0f, centsVisto = 0.0f;
    std::vector<double> ondasEmisor;              // cuándo entró cada bombo en la ventana del emisor: de cada uno sale una onda
    struct Frente { skzb::Puntos p; float prof = -1.0f, esc = 0.0f; juce::Rectangle<float> r; int igual = 0; juce::Image corte, linea, halo; } frente;   // el corte y la forma, hechos imagen mientras no cambian

    // lo que se está agarrando
    int agarre = Z_NADA, agarreDato = 0;
    int salteo = 0;   // cuadros que se saltearon por estar todo quieto
    int perillaAntes = -1;
    double msDock[5] {};
    double msParte[6] {};   // cuánto tarda en dibujarse cada parte (barra, frase, visor, tira, avanzado, mandos), para las pruebas
    float agarreX = 0.0f, agarreY = 0.0f, agarreV = 0.0f;
    juce::Rectangle<float> agarreR;
    bool agarreCurva = false, agarreMovido = false, entradaAbierta = false;
    juce::AudioParameterFloat* gesto = nullptr;     // el parámetro que se está moviendo (el DAW graba la automatización entre abrir y cerrar)

    // el modo MANUAL
    int sel = -1;
    std::vector<Paso> historia;

    // las lecturas
    std::deque<skzb::Golpe> ultimos;
    int nGolpes = 0, estado = 5;                    // 0 suman · 1 se restan · 2 neutro · 3 sin bombo · 4 sin bajo · 5 bombea solo (a tempo) · 6 con notas
    bool fraseViva = true;                          // en 5 y 6: está bombeando (verde) o esperando (gris)
    float animAntes = 0.0f, animAhora = 0.0f, pulso = 0.0f, picoVisor = 0.05f, mediaAhora = 0.0f;
    bool hayBombo = false, hayBajo = false, haySugerencia = false, sugerenciaFirme = false;
    float sugGiro = 0.0f, sugGana = 0.0f;
    double tBajo = -1.0e12, tLlega = -1.0e12;
    juce::String palabra, dbTxt, chicoTxt, llegaTxt, llegaTxt2, notaTxt, notaFrase;
    juce::String queHizoAuto (const skzb::Golpe&) const;   // FASE AUTO en ese golpe, en palabras
    juce::Colour llegaColor;

    // FIX y Actualizar
    bool fixMandando = false, buscandoActualizacion = false, busquedaPedida = false;
    juce::String textoActualizar;
    // las pruebas automáticas
    bool capturaHecha = false;
    int fixPrueba = 0, gestosPrueba = 0;
    double gestosHasta = 0.0;
    juce::String fixPruebaDice, gestosDicen;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
