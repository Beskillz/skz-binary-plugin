#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Motor.h"
#include "Emisor.h"
#include "NotaBombo.h"
#include "Demo.h"

// SKZ BINARY: el bombeo (sidechain) y la fase del bajo contra el bombo.
//
// De fábrica (desde la 0.2.0) bombea solo, con el tempo del DAW, como un LFO: se pone en la pista y listo, sin bombo ni emisor
// y sin agregar demora. El bombo hace falta solo si se elige que lo dispare él (LO DISPARA: BOMBO); ahí vale lo de abajo.
//
// Un mismo plugin hace dos papeles:
//   EL BAJO  (de fábrica): va en la pista que tiene que bajar. Es el que bombea, gira y mide.
//   EL BOMBO (el emisor): va en la pista del bombo y solo le manda el bombo a los otros, sin rutear nada. No toca el sonido.
//                         Además dice en qué nota está ese bombo (NotaBombo.h).
// El bombo le llega al bajo por el emisor (mismo canal) o por la entrada lateral (sidechain) del DAW.
//
// Tres cosas se pueden automatizar desde el DAW: cuánto baja, el giro y el corrimiento. Lo demás viaja en el proyecto y solo
// cambia desde la ventana.
class Procesador final : public juce::AudioProcessor
{
public:
    enum { ROL_BAJO = 0, ROL_BOMBO = 1 };
    enum { LLEGA_EMISOR = 0, LLEGA_LATERAL = 1 };
    static constexpr int MAXBLOQUE = 4096;

    Procesador();
    ~Procesador() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;
    void reset() override { pedirReinicio.store (true); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SKZ BINARY"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    skzb::Motor motor;
    skzb::NotaBombo notaBombo;   // con el papel EL BOMBO: en qué nota está. La cuenta la hace la ventana (mirar)

    // lo que se puede automatizar
    juce::AudioParameterFloat* pBaja = nullptr;     // dB que baja, de 0 a 36
    juce::AudioParameterFloat* pGiro = nullptr;     // grados, de −180 a 180
    juce::AudioParameterFloat* pCorrer = nullptr;   // ms, de −10 a 10
    static void mover (juce::AudioParameterFloat& p, float valor) { p.setValueNotifyingHost (p.convertTo0to1 (valor)); }

    // lo que viaja en el proyecto y solo cambia desde la ventana (después de tocarlo: aplicar())
    struct Estado
    {
        int rol = ROL_BAJO, canal = 1, llega = LLEGA_EMISOR;
        int ritmo = 2, ritmoTipo = 0, dispara = skzb::DISPARA_TEMPO, forma = 0, grilla = 8;
        // todo: el bombeo baja el sonido entero (false: solo debajo del corte). manual: la forma que suena es la de «puntos» (siempre,
        // desde la 0.2.0: elegir una de fábrica la carga ahí; false queda solo en los proyectos de la 0.1). propia: ya la retocaron.
        bool todo = true, manual = true, propia = false, iman = true;
        float corte = 150.0f, umbral = 0.25f;
        float fase = 0.0f, swing = 0.0f, pwm = 0.0f, suave = 0.0f;   // el LFO: dónde arranca, swing, largo (PWM) y cuánto se redondea
        // FASE AUTO (0.3.0): gira sola los graves, golpe por golpe. faseModo: 0 cero latencia · 1 precisión (la pista se demora
        // 40 ms y el DAW la compensa). faseCuanto: de 0 a 1, cuánto del giro que pide se aplica. Apagada de fábrica.
        bool faseAuto = false;
        int faseModo = 1;
        float faseCuanto = 1.0f;
        skzb::Puntos puntos;     // la forma que se ve y se retoca en el visor
    } e;
    void aplicar (bool avisarAlDaw = true);
    void ponerManual (bool);     // al entrar a MANUAL se parte de la forma de fábrica que estaba puesta
    std::atomic<int> cambio { 0 };   // sube cuando el estado cambió sin pasar por la ventana (al abrir un proyecto)

    // lo de la ventana: idioma, avanzado, escala, buscarSola. Queda además como punto de partida del próximo SKZ BINARY.
    juce::ValueTree ajustes { "Ajustes" };
    void guardarGlobal();
    juce::MemoryBlock estadoAjeno;   // en las pruebas: lo que la app tenía guardado, sin tocar
    bool sinGuardar = false;   // en las pruebas automáticas (SKZ_CAPTURA) no se guarda nada en la PC

    // lo que la ventana mira
    bool esApp() const { return wrapperType == wrapperType_Standalone && ! comoPlugin; }
    bool comoPlugin = false;   // prueba (SKZ_COMO_PLUGIN=1): la app suelta se porta como el plugin en un DAW, en silencio
    skzb::Canal* canalActual() const { return aCanal.load(); }
    int retardoDelEmisor() const { return retardoEmisor; }
    int demoraDeclarada() const { return aDemora.load(); }   // la latencia que se le dice al DAW, en muestras
    bool escuchaAlEmisor() const { return aEscucha.load(); }
    std::atomic<bool> hostSonando { false }, lateralConAudio { false }, emisorMandando { false };
    std::atomic<float> nivelEntrada { 0.0f }, bpmVisto { 120.0f };
    std::atomic<int> tardes { 0 };                      // bloques en los que el bombo del emisor no llegó a tiempo
    std::atomic<double> msUltimaNota { -1.0e12 }, msUltimaTarde { -1.0e12 };

    // la app suelta: el tema de muestra
    std::atomic<bool> demoTocando { false };
    std::atomic<int> demoBajo { 0 };

private:
    void procesar (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool apagado);
    void procesarAdentro (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool apagado);
    void adoptar();         // en el hilo del audio (o con el audio parado): toma el papel y las demoras nuevas, y vacía todo
    void acomodar();        // la latencia, el canal y el retardo del bombo, según el papel
    void limpiar();         // en el hilo del audio: todo a cero
    static juce::File archivoGlobal();
    void cargarGlobal();

    std::atomic<int> aRol { ROL_BAJO }, aLlega { LLEGA_EMISOR }, aRetardo { 0 }, aDemora { 0 };
    std::atomic<bool> aEscucha { false }, aSinMargen { false };   // escucha al emisor (si lo dispara el bombo o con FASE AUTO) · a TEMPO, sin demora
    std::atomic<bool> aPrecision { false };                       // FASE AUTO en PRECISIÓN: el margen del motor pasa a 40 ms
    std::atomic<skzb::Canal*> aCanal { nullptr };
    std::atomic<bool> pedirReinicio { false }, pedirCambio { false };   // el DAW pide arrancar de cero · cambió el papel o alguna demora
    // Lo que está usando el hilo del audio. Lo nuevo se toma en adoptar(), con el sonido cerrado: así un cambio que mueve la latencia
    // (pasar de TEMPO a BOMBO, cambiar de papel o de por dónde llega el bombo) no hace clic.
    int vRol = ROL_BAJO, vRetardo = 0, vDemora = 0;
    bool vEscucha = false, huboAudio = false;
    int tapaFase = 0, tapaFaltan = 0;   // 0 abierto · 1 cerrando · 2 cerrado, esperando que se llenen las demoras · 3 abriendo
    double tapa = 1.0, tapaPaso = 1.0 / 240.0;
    skzb::Canal* canalPuesto = nullptr;
    int papelPuesto = 0;    // 0 nada · 1 emisor · 2 oyente
    int retardoEmisor = 2048;

    // el reloj propio y las marcas de la línea de tiempo de lo que fue entrando (para pedirle al emisor el lugar exacto)
    static constexpr int NM = 1 << 15;
    std::vector<juce::int64> marcas;
    juce::int64 relojP = 0;
    std::vector<float> tmp;
    // el emisor demora su pista lo mismo que los que lo escuchan
    std::array<std::vector<float>, 2> demora;
    juce::int64 relojD = 0;

    // la app
    skzb::Demo demo;
    int demoPos = 0;
    std::vector<float> demoraK;
    juce::int64 relojK = 0;
    bool mudo = false;

    // prueba (SKZ_BOMBO_HZ=43.65, o 43.65,180,0.012: donde se queda, desde dónde cae y en cuántos segundos): con SKZ_COMO_PLUGIN entra un bombo hecho acá
    void bomboDePrueba (juce::AudioBuffer<float>&);
    double pruebaHz = 0.0, pruebaDesde = 0.0, pruebaCae = 0.012, pruebaFase = 0.0;
    juce::int64 pruebaVa = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Procesador)
};
