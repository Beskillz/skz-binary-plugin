#include "Procesador.h"
#include "Editor.h"

namespace
{
    juce::String entorno (const char* n) { return juce::SystemStats::getEnvironmentVariable (n, {}); }
    double ahoraMs() { return juce::Time::getMillisecondCounterHiRes(); }
}

Procesador::Procesador()
    : AudioProcessor (BusesProperties()
                          .withInput ("Entrada", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Bombo (entrada lateral)", juce::AudioChannelSet::stereo(), true))
{
    addParameter (pBaja = new juce::AudioParameterFloat (juce::ParameterID { "baja", 1 }, juce::String::fromUTF8 ("Cuánto baja"),
                                                         juce::NormalisableRange<float> (0.0f, skzb::PISO_DB, 0.1f), 30.0f,
                                                         juce::AudioParameterFloatAttributes().withLabel ("dB")));
    addParameter (pGiro = new juce::AudioParameterFloat (juce::ParameterID { "giro", 1 }, "Giro",
                                                         juce::NormalisableRange<float> (-180.0f, 180.0f, 1.0f), 0.0f,
                                                         juce::AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("°"))));
    addParameter (pCorrer = new juce::AudioParameterFloat (juce::ParameterID { "correr", 1 }, "Correr el bajo",
                                                           juce::NormalisableRange<float> (-skzb::CORRER_MAX, skzb::CORRER_MAX, 0.1f), 0.0f,
                                                           juce::AudioParameterFloatAttributes().withLabel ("ms")));
    mudo = entorno ("SKZ_MUDO") == "1";
    comoPlugin = entorno ("SKZ_COMO_PLUGIN") == "1";
    sinGuardar = entorno ("SKZ_CAPTURA").isNotEmpty();
    if (const auto b = juce::StringArray::fromTokens (entorno ("SKZ_BOMBO_HZ"), ",", {}); comoPlugin && b.size() > 0)
    {
        pruebaHz = b[0].getDoubleValue();
        pruebaDesde = b.size() > 1 ? b[1].getDoubleValue() : 4.0 * pruebaHz;
        if (b.size() > 2) pruebaCae = std::max (0.001, b[2].getDoubleValue());
    }
    e.puntos = skzb::formasDeFabrica()[0].p;
    ajustes.setProperty ("idioma", "es", nullptr);
    ajustes.setProperty ("avanzado", false, nullptr);
    ajustes.setProperty ("escala", 1.0, nullptr);
    ajustes.setProperty ("buscarSola", true, nullptr);
    cargarGlobal();
    // para probar sin tocar nada guardado (las variables solo cambian esta vez)
    if (entorno ("SKZ_AVANZADO").isNotEmpty()) ajustes.setProperty ("avanzado", entorno ("SKZ_AVANZADO") == "1", nullptr);
    if (entorno ("SKZ_IDIOMA").isNotEmpty()) ajustes.setProperty ("idioma", entorno ("SKZ_IDIOMA"), nullptr);
    if (entorno ("SKZ_ROL") == "bombo") { e.rol = ROL_BOMBO; e.dispara = skzb::DISPARA_BOMBO; }
    if (entorno ("SKZ_LLEGA") == "lateral") e.llega = LLEGA_LATERAL;
    if (entorno ("SKZ_FORMA").isNotEmpty()) e.forma = juce::jlimit (0, skzb::N_FORMAS - 1, entorno ("SKZ_FORMA").getIntValue());
    if (entorno ("SKZ_RITMO").isNotEmpty()) e.ritmo = juce::jlimit (0, skzb::N_RITMOS - 1, entorno ("SKZ_RITMO").getIntValue());
    if (entorno ("SKZ_DISPARA") == "tempo") e.dispara = skzb::DISPARA_TEMPO;
    if (entorno ("SKZ_DISPARA") == "midi") e.dispara = skzb::DISPARA_MIDI;
    if (entorno ("SKZ_DISPARA") == "bombo") e.dispara = skzb::DISPARA_BOMBO;
    if (const auto l = juce::StringArray::fromTokens (entorno ("SKZ_LFO"), ",", ""); l.size() == 4)   // fase,swing,largo,suave (de 0 a 1; el largo, de −1 a 1)
    {
        e.fase = l[0].getFloatValue(); e.swing = l[1].getFloatValue(); e.pwm = l[2].getFloatValue(); e.suave = l[3].getFloatValue();
    }
    if (entorno ("SKZ_FASE_AUTO").isNotEmpty()) e.faseAuto = entorno ("SKZ_FASE_AUTO") == "1";
    if (entorno ("SKZ_FASE_MODO").isNotEmpty()) e.faseModo = entorno ("SKZ_FASE_MODO") == "0" ? 0 : 1;
    if (entorno ("SKZ_FASE_CUANTO").isNotEmpty()) e.faseCuanto = entorno ("SKZ_FASE_CUANTO").getFloatValue();
    e.puntos = skzb::formasDeFabrica()[(size_t) e.forma].p;
    if (entorno ("SKZ_BAJO").isNotEmpty()) demoBajo.store (juce::jlimit (0, skzb::Demo::BAJOS - 1, entorno ("SKZ_BAJO").getIntValue()));
    if (entorno ("SKZ_TOCAR") == "1") demoTocando.store (true);
    marcas.assign ((size_t) NM, skzb::SIN_LUGAR);
    tmp.assign ((size_t) MAXBLOQUE, 0.0f);
    for (auto& d : demora) d.assign ((size_t) NM, 0.0f);
    demoraK.assign (8192, 0.0f);
    aplicar (false);
}

Procesador::~Procesador()
{
    if (canalPuesto != nullptr)
    {
        if (papelPuesto == 1) canalPuesto->emisores.fetch_sub (1);
        if (papelPuesto == 2) canalPuesto->oyentes.fetch_sub (1);
    }
}

// El idioma y el tamaño de la ventana se guardan en la carpeta del usuario: así un SKZ BINARY nuevo, en cualquier proyecto,
// arranca como lo dejaste. Si el proyecto trae los suyos, mandan esos. (El modo SENCILLO / AVANZADO no: ver seRecuerda.)
juce::File Procesador::archivoGlobal()
{
    const auto prueba = entorno ("SKZ_BINARY_CARPETA");
    if (prueba.isNotEmpty()) return juce::File (prueba).getChildFile ("ajustes.xml");
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("SKZ BINARY").getChildFile ("ajustes.xml");
}

// El modo (SENCILLO / AVANZADO) no se guarda en ningún lado: cada SKZ BINARY que se pone arranca en SENCILLO.
// Vive solo mientras vive ese plugin, para que no cambie al esconder y mostrar su ventana.
// (Para que vuelva a recordarlo alcanza con que esto devuelva siempre true.)
static bool seRecuerda (const juce::Identifier& nombre) { return nombre != juce::Identifier ("avanzado"); }

void Procesador::cargarGlobal()
{
    if (auto xml = juce::parseXML (archivoGlobal()))
    {
        const auto v = juce::ValueTree::fromXml (*xml);
        if (v.hasType ("Ajustes"))
            for (int i = 0; i < v.getNumProperties(); ++i)
                if (seRecuerda (v.getPropertyName (i)))
                    ajustes.setProperty (v.getPropertyName (i), v.getProperty (v.getPropertyName (i)), nullptr);
    }
}

void Procesador::guardarGlobal()
{
    if (sinGuardar) return;
    const auto archivo = archivoGlobal();
    archivo.getParentDirectory().createDirectory();
    if (auto xml = ajustes.createXml()) xml->writeTo (archivo);
}

void Procesador::ponerManual (bool si)
{
    if (si && ! e.manual && ! e.propia) e.puntos = skzb::formasDeFabrica()[(size_t) juce::jlimit (0, skzb::N_FORMAS - 1, e.forma)].p;
    e.manual = si;
}

// Lo que cambió en «e» pasa al hilo del audio. Se llama desde la ventana (o al abrir un proyecto), nunca desde el audio.
void Procesador::aplicar (bool avisarAlDaw)
{
    e.rol = juce::jlimit (0, 1, e.rol);
    e.canal = juce::jlimit (1, skzb::CANALES, e.canal);
    e.llega = juce::jlimit (0, 1, e.llega);
    e.ritmo = juce::jlimit (0, skzb::N_RITMOS - 1, e.ritmo);
    e.ritmoTipo = juce::jlimit (0, 2, e.ritmoTipo);
    e.dispara = juce::jlimit (0, 2, e.dispara);
    e.fase = juce::jlimit (0.0f, 1.0f, e.fase);
    e.swing = juce::jlimit (0.0f, 1.0f, e.swing);
    e.pwm = juce::jlimit (-1.0f, 1.0f, e.pwm);
    e.suave = juce::jlimit (0.0f, 1.0f, e.suave);
    e.forma = juce::jlimit (0, skzb::N_FORMAS - 1, e.forma);
    e.corte = juce::jlimit (60.0f, 300.0f, e.corte);
    e.umbral = juce::jlimit (0.05f, 0.9f, e.umbral);
    if (e.grilla != 4 && e.grilla != 8 && e.grilla != 16 && e.grilla != 32) e.grilla = 8;
    e.faseModo = juce::jlimit (0, 1, e.faseModo);
    e.faseCuanto = juce::jlimit (0.0f, 1.0f, e.faseCuanto);
    // Las formas nuevas (de la 6 en adelante) van siempre por el visor, que las lee promediadas: algunas pegan saltos a pico.
    // Leídas derecho quedan solo las seis de la 0.1, en los proyectos guardados con esa versión.
    if (! e.manual && e.forma >= 6)
    {
        e.puntos = skzb::formasDeFabrica()[(size_t) e.forma].p;
        e.propia = false;
        e.manual = true;
    }
    skzb::arreglar (e.puntos);
    motor.aj.corte.store (e.corte);
    motor.aj.umbral.store (e.umbral);
    motor.aj.ritmo.store (e.ritmo);
    motor.aj.ritmoTipo.store (e.ritmoTipo);
    motor.aj.dispara.store (e.dispara);
    motor.aj.fase.store (e.fase);
    motor.aj.swing.store (e.swing);
    motor.aj.pwm.store (e.pwm);
    motor.aj.suave.store (e.suave);
    motor.aj.todo.store (e.todo);
    motor.aj.manual.store (e.manual);
    // FASE AUTO: su memoria se reserva acá (nunca en el hilo del audio) la primera vez que se prende
    const bool autoFase = e.faseAuto && e.rol == ROL_BAJO;
    if (autoFase) motor.prepararFaseAuto();
    motor.aj.autoCuanto.store (e.faseCuanto);
    motor.aj.autoFase.store (autoFase);
    skzb::Tabla t;
    skzb::aTabla (e.manual ? e.puntos : skzb::formasDeFabrica()[(size_t) e.forma].p, t);
    motor.ponerForma (t);
    acomodar();
    if (avisarAlDaw) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

// El papel decide la latencia que se le declara al DAW y por dónde se engancha con los otros SKZ BINARY.
//   EL BAJO a TEMPO (de fábrica): nada. No espera a ningún bombo, así que no demora la pista ni escucha al emisor.
//   EL BAJO con notas MIDI: 10 ms (el margen, para llegar abajo justo con la nota).
//   EL BAJO con el bombo por la entrada lateral: 10 ms (el margen del motor).
//   EL BAJO con el bombo por el emisor: 10 ms + el retardo del emisor (más largo que un bloque).
//   EL BOMBO (emisor): lo mismo que los que lo escuchan, y demora su pista eso. Con las dos pistas declarando la misma latencia,
//   el bombo y el bajo quedan alineados sea como sea que el DAW compense (demorando las otras pistas o adelantando esta).
// FASE AUTO (0.3.0) necesita el bombo aunque el bombeo vaya a TEMPO: si llega por el emisor, lo escucha (y suma su retardo).
//   En PRECISIÓN el margen del bajo pasa de 10 a 40 ms. El emisor sigue declarando lo suyo (10 ms + su retardo): cada pista
//   dice la demora que de verdad tiene y el DAW compensa cada una. (Con la compensación del DAW apagada quedarían 30 ms corridas.)
void Procesador::acomodar()
{
    const bool app = esApp();
    const bool autoFase = e.rol == ROL_BAJO && e.faseAuto;
    const bool precision = autoFase && e.faseModo == 1;
    const bool escucha = ! app && e.rol == ROL_BAJO && e.llega == LLEGA_EMISOR && (e.dispara == skzb::DISPARA_BOMBO || autoFase);
    const bool sinMargen = e.rol == ROL_BAJO && e.dispara == skzb::DISPARA_TEMPO && ! precision;
    const int D = ! app && (e.rol == ROL_BOMBO || escucha) ? retardoEmisor : 0;
    const int retardoMotor = e.rol == ROL_BAJO ? D : 0;
    const int lat = (precision ? motor.margenPrecision() : (sinMargen ? 0 : motor.margenLleno())) + D;
    const bool cambia = retardoMotor != aRetardo.load() || e.rol != aRol.load() || sinMargen != aSinMargen.load() || precision != aPrecision.load()
                        || lat != aDemora.load();
    aRetardo.store (retardoMotor);
    aRol.store (e.rol);
    aSinMargen.store (sinMargen);
    aPrecision.store (precision);
    aLlega.store (e.llega);
    aEscucha.store (escucha);
    aDemora.store (lat);
    if (cambia) pedirCambio.store (true);   // el hilo del audio lo toma con el sonido cerrado (ver procesar)
    if (lat != getLatencySamples()) setLatencySamples (lat);

    const int papel = app ? 0 : (e.rol == ROL_BOMBO ? 1 : (escucha ? 2 : 0));
    auto* nuevo = app ? nullptr : skzb::Emisores::todos().canal (e.canal);
    if (nuevo != canalPuesto || papel != papelPuesto)
    {
        if (canalPuesto != nullptr)
        {
            if (papelPuesto == 1) canalPuesto->emisores.fetch_sub (1);
            if (papelPuesto == 2) canalPuesto->oyentes.fetch_sub (1);
        }
        if (nuevo != nullptr)
        {
            if (papel == 1) nuevo->emisores.fetch_add (1);
            if (papel == 2) nuevo->oyentes.fetch_add (1);
        }
        canalPuesto = nuevo;
        papelPuesto = papel;
    }
    aCanal.store (nuevo);
}

void Procesador::adoptar()
{
    vRol = aRol.load();
    vRetardo = aRetardo.load();
    vDemora = aDemora.load();
    vEscucha = aEscucha.load();
    motor.ponerRetardoBombo (vRetardo);
    motor.ponerSinMargen (aSinMargen.load());
    motor.ponerPrecision (aPrecision.load());
    limpiar();
}

void Procesador::limpiar()
{
    motor.reiniciar();
    std::fill (marcas.begin(), marcas.end(), skzb::SIN_LUGAR);
    for (auto& d : demora) std::fill (d.begin(), d.end(), 0.0f);
    std::fill (demoraK.begin(), demoraK.end(), 0.0f);
    relojP = relojD = relojK = 0;
}

void Procesador::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    motor.preparar (sampleRate);
    notaBombo.preparar (sampleRate);
    // el retardo del emisor: más largo que el bloque más grande que va a llegar, para que no importe qué pista procesa primero el DAW
    retardoEmisor = juce::jlimit (2048, skzb::RETARDO_MAX, juce::nextPowerOfTwo (std::max (1, samplesPerBlock)));
    if (esApp()) { demo.hacer (sampleRate > 1000.0 ? sampleRate : 48000.0); demoPos = 0; }
    tapaPaso = 1.0 / std::max (16.0, 0.005 * (sampleRate > 1000.0 ? sampleRate : 48000.0));   // cerrar o abrir el sonido lleva 5 ms
    acomodar();
    adoptar();
    pedirReinicio.store (false);
    pedirCambio.store (false);
    tapaFase = 0;
    tapaFaltan = 0;
    tapa = 1.0;
    huboAudio = false;
}

// La entrada y la salida principales van iguales (mono o estéreo). La entrada lateral puede estar apagada, en mono o en estéreo.
bool Procesador::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto entrada = l.getMainInputChannelSet();
    if (entrada != l.getMainOutputChannelSet()) return false;
    if (entrada != juce::AudioChannelSet::mono() && entrada != juce::AudioChannelSet::stereo()) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto lateral = l.getChannelSet (true, 1);
        if (! lateral.isDisabled() && lateral != juce::AudioChannelSet::mono() && lateral != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void Procesador::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    if (comoPlugin) buffer.clear();   // en esa prueba no entra el micrófono de la PC
    if (pruebaHz != 0.0) bomboDePrueba (buffer);
    procesar (buffer, midi, false);
    if (mudo || comoPlugin) buffer.clear();
}

// Un bombo cada medio segundo: un seno que cae hasta su nota (o puro ruido, si se pide «-1»). Solo para las pruebas (la salida va muda igual).
void Procesador::bomboDePrueba (juce::AudioBuffer<float>& buffer)
{
    const double fs = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const auto cada = (juce::int64) (0.5 * fs);
    for (int i = 0; i < buffer.getNumSamples(); ++i, ++pruebaVa)
    {
        const double t = (double) (pruebaVa % cada) / fs;
        if (pruebaVa % cada == 0) pruebaFase = 0.0;
        pruebaFase += juce::MathConstants<double>::twoPi * (pruebaHz + (pruebaDesde - pruebaHz) * std::exp (-t / pruebaCae)) / fs;
        const auto v = (float) (0.8 * (pruebaHz > 0.0 ? std::sin (pruebaFase) * std::exp (-t / 0.18) : (2.0 * juce::Random::getSystemRandom().nextDouble() - 1.0) * std::exp (-t / 0.05)));
        for (int c = 0; c < std::min (2, buffer.getNumChannels()); ++c) buffer.getWritePointer (c)[i] = v;
    }
}

// Apagado desde el DAW: el audio sale como entró, demorado lo mismo que se le declaró (así no se corre nada al apagarlo).
void Procesador::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { procesar (buffer, midi, true); }

// Un cambio que mueve la latencia (de TEMPO a BOMBO, de papel, de por dónde llega el bombo) obliga a vaciar las demoras, y eso en seco
// es un clic. Entonces: el sonido se cierra en 5 ms, recién ahí se toma lo nuevo, se espera a que las demoras se llenen y se abre en 5 ms.
void Procesador::procesar (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool apagado)
{
    if (pedirReinicio.exchange (false))   // el DAW pidió arrancar de cero (paró y volvió a arrancar): sin vueltas
    {
        pedirCambio.store (false);
        adoptar();
        tapaFase = 0;
        tapa = 1.0;
    }
    if (pedirCambio.exchange (false))
    {
        if (! huboAudio) adoptar();                                       // todavía no sonó nada: no hay qué cerrar
        else if (tapaFase == 2) { adoptar(); tapaFaltan = vDemora; }      // ya estaba cerrado: se toma lo último y se vuelve a esperar
        else tapaFase = 1;                                                // a cerrar
    }
    else if (tapaFase == 1 && tapa <= 0.0)                                // terminó de cerrar en el bloque anterior
    {
        adoptar();
        tapaFase = 2;
        tapaFaltan = vDemora;
    }
    huboAudio = true;
    procesarAdentro (buffer, midi, apagado);
    if (tapaFase == 0) return;
    auto salida = getBusBuffer (buffer, false, 0);
    const int n = salida.getNumSamples(), nCh = salida.getNumChannels();
    for (int i = 0; i < n; ++i)
    {
        if (tapaFase == 1) tapa = std::max (0.0, tapa - tapaPaso);
        else if (tapaFase == 2) { if (tapaFaltan > 0) --tapaFaltan; else tapaFase = 3; }
        if (tapaFase == 3)
        {
            tapa += tapaPaso;
            if (tapa >= 1.0) { tapa = 1.0; tapaFase = 0; }
        }
        const auto g = (float) tapa;
        for (int c = 0; c < nCh; ++c) salida.getWritePointer (c)[i] *= g;
    }
}

void Procesador::procesarAdentro (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool apagado)
{
    juce::ScopedNoDenormals sinDenormales;
    const int n = buffer.getNumSamples();
    auto salida = getBusBuffer (buffer, false, 0);
    const int nCh = std::min (2, salida.getNumChannels());
    if (n <= 0 || nCh <= 0 || tmp.empty()) return;
    const bool app = esApp();
    const double fs = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    motor.aj.baja.store (pBaja->get() / skzb::PISO_DB, std::memory_order_relaxed);
    motor.aj.giro.store (pGiro->get(), std::memory_order_relaxed);
    motor.aj.correr.store (pCorrer->get(), std::memory_order_relaxed);

    // dónde está el tema: el tempo y el compás (para el bombeo a tempo) y el lugar en la línea de tiempo (para el emisor)
    skzb::Motor::Tiempo tp;
    juce::int64 linea = skzb::SIN_LUGAR;
    if (! app)
        if (auto* cabezal = getPlayHead())
            if (const auto pos = cabezal->getPosition())
            {
                tp.sonando = pos->getIsPlaying();
                if (const auto b = pos->getBpm()) tp.bpm = *b;
                if (const auto f = pos->getTimeSignature()) { tp.num = f->numerator; tp.den = f->denominator; }
                const auto q = pos->getPpqPosition();
                const auto s = pos->getTimeInSeconds();
                const auto m = pos->getTimeInSamples();
                if (q) tp.ppq = *q;
                else if (s) tp.ppq = *s * tp.bpm / 60.0;
                else if (m) tp.ppq = (double) *m / fs * tp.bpm / 60.0;
                else tp.sonando = false;
                if (tp.sonando)
                {
                    if (m) linea = *m;
                    else if (s) linea = (juce::int64) std::llround (*s * fs);
                    else if (q) linea = (juce::int64) std::llround (*q * 60.0 / std::max (1.0, tp.bpm) * fs);
                }
            }

    // las notas MIDI que entraron en este bloque
    int notas[64];
    int nNotas = 0;
    for (const auto meta : midi)
        if (nNotas < 64 && meta.getMessage().isNoteOn()) notas[nNotas++] = juce::jlimit (0, n - 1, meta.samplePosition);
    if (nNotas > 0) msUltimaNota.store (ahoraMs(), std::memory_order_relaxed);

    float* ch[2] { salida.getWritePointer (0), nCh > 1 ? salida.getWritePointer (1) : nullptr };
    const int rol = app ? (int) ROL_BAJO : vRol;
    auto* canal = aCanal.load (std::memory_order_relaxed);

    // ── EL BOMBO: le manda lo que entra a los que escuchan ese canal, y lo deja pasar (demorado lo mismo que ellos)
    if (rol == ROL_BOMBO)
    {
        float pico = 0.0f;
        const bool manda = canal != nullptr && linea != skzb::SIN_LUGAR && ! apagado;
        for (int i0 = 0; i0 < n; i0 += MAXBLOQUE)
        {
            const int k = std::min ((int) MAXBLOQUE, n - i0);
            for (int i = 0; i < k; ++i)
            {
                const float v = nCh > 1 ? 0.5f * (ch[0][i0 + i] + ch[1][i0 + i]) : ch[0][i0 + i];
                tmp[(size_t) i] = v;
                pico = std::max (pico, std::abs (v));
            }
            if (manda) canal->escribir (linea + i0, tmp.data(), k);
            if (! apagado) notaBombo.entra (tmp.data(), k);   // también con el tema parado: alcanza con tirar el bombo
        }
        if (canal != nullptr)
        {
            canal->latido.store (ahoraMs(), std::memory_order_relaxed);
            canal->nivel.store (pico, std::memory_order_relaxed);
        }
        const int L = vDemora;
        for (int c = 0; c < nCh; ++c)
        {
            auto& d = demora[(size_t) c];
            for (int i = 0; i < n; ++i)
            {
                const float x = ch[c][i];
                d[(size_t) ((relojD + i) & (NM - 1))] = x;
                ch[c][i] = d[(size_t) ((relojD + i - L) & (NM - 1))];
            }
        }
        relojD += n;
        nivelEntrada.store (pico, std::memory_order_relaxed);
        emisorMandando.store (manda, std::memory_order_relaxed);
        hostSonando.store (tp.sonando, std::memory_order_relaxed);
        return;
    }

    // ── EL BAJO
    const float* lat[2] { nullptr, nullptr };
    int nLat = 0;
    if (! app && getBusCount (true) > 1)
    {
        auto l = getBusBuffer (buffer, true, 1);
        nLat = std::min (2, l.getNumChannels());
        for (int c = 0; c < nLat; ++c) lat[c] = l.getReadPointer (c);
        float picoLat = 0.0f;
        for (int c = 0; c < nLat; ++c)
            for (int i = 0; i < n; ++i) picoLat = std::max (picoLat, std::abs (lat[c][i]));
        lateralConAudio.store (picoLat > 0.0015f, std::memory_order_relaxed);
    }
    else lateralConAudio.store (false, std::memory_order_relaxed);

    const bool escucha = vEscucha;
    const int D = vRetardo;
    const bool hayEmisor = canal != nullptr && canal->vivo();
    const bool toca = demoTocando.load (std::memory_order_relaxed);
    const int cual = juce::jlimit (0, skzb::Demo::BAJOS - 1, demoBajo.load (std::memory_order_relaxed));
    const int M = motor.margen();
    bool tarde = false;
    for (int i0 = 0; i0 < n; i0 += MAXBLOQUE)
    {
        const int k = std::min ((int) MAXBLOQUE, n - i0);
        const float* bombo = nullptr;
        auto tpc = tp;
        if (app)   // el tema de muestra reemplaza lo que entra
        {
            const bool hay = toca && demo.largo > 0;
            tpc.sonando = hay;
            tpc.bpm = skzb::Demo::BPM;
            tpc.ppq = (double) demoPos * skzb::Demo::BPM / (60.0 * fs);
            for (int i = 0; i < k; ++i)
            {
                const auto j = (size_t) (hay ? (demoPos + i) % demo.largo : 0);
                const float b = hay ? demo.bajo[(size_t) cual][j] : 0.0f;
                ch[0][i0 + i] = b;
                if (nCh > 1) ch[1][i0 + i] = b;
                tmp[(size_t) i] = hay ? demo.bombo[j] : 0.0f;
            }
            if (hay) demoPos = (demoPos + k) % demo.largo;
            bombo = tmp.data();
        }
        else
        {
            if (tp.sonando) tpc.ppq += (double) i0 * tp.bpm / (60.0 * fs);
            for (int i = 0; i < k; ++i)
                marcas[(size_t) ((relojP + i) & (NM - 1))] = linea != skzb::SIN_LUGAR ? linea + i0 + i : skzb::SIN_LUGAR;
            if (! escucha)   // por la entrada lateral (a TEMPO o con MIDI no se escucha al emisor: si hay algo en la entrada lateral, se mide con eso)
            {
                if (nLat > 0)
                {
                    for (int i = 0; i < k; ++i) tmp[(size_t) i] = nLat > 1 ? 0.5f * (lat[0][i0 + i] + lat[1][i0 + i]) : lat[0][i0 + i];
                    bombo = tmp.data();
                }
            }
            else if (hayEmisor)
            {
                // el bombo de hace D muestras, pedido por su lugar en la línea de tiempo: está anotado desde el bloque anterior
                for (int i = 0; i < k; ++i)
                {
                    const auto q = marcas[(size_t) ((relojP + i - D) & (NM - 1))];
                    tmp[(size_t) i] = q != skzb::SIN_LUGAR ? canal->leer (q, tarde) : 0.0f;
                }
                bombo = tmp.data();
            }
            relojP += k;
        }
        int notasTrozo[64];
        int nT = 0;
        for (int j = 0; j < nNotas; ++j)
            if (notas[j] >= i0 && notas[j] < i0 + k) notasTrozo[nT++] = notas[j] - i0;
        float* trozo[2] { ch[0] + i0, nCh > 1 ? ch[1] + i0 : nullptr };
        motor.procesar (trozo, nCh, bombo, k, tpc, notasTrozo, nT, apagado);
        if (app)   // en la app se escucha también el bombo, demorado lo mismo que el bajo
            for (int i = 0; i < k; ++i)
            {
                demoraK[(size_t) ((relojK + i) & 8191)] = tmp[(size_t) i];
                const float kd = demoraK[(size_t) ((relojK + i - M) & 8191)];
                for (int c = 0; c < nCh; ++c) ch[c][i0 + i] = 0.7f * (ch[c][i0 + i] + kd);
            }
        if (app) relojK += k;
    }
    if (tarde)
    {
        tardes.fetch_add (1, std::memory_order_relaxed);
        msUltimaTarde.store (ahoraMs(), std::memory_order_relaxed);
    }
    nivelEntrada.store (motor.nivelBajo.load (std::memory_order_relaxed), std::memory_order_relaxed);
    hostSonando.store (app ? toca : tp.sonando, std::memory_order_relaxed);
    bpmVisto.store ((float) (app ? skzb::Demo::BPM : tp.bpm), std::memory_order_relaxed);
}

// En las pruebas automáticas la app no lee ni pisa lo que el usuario dejó guardado de la última vez que la cerró: se lo devuelve
// tal cual. (El 16/12 alguien cerró con la X una ventana de prueba, quedó guardada y las pruebas que siguieron salieron todas iguales.)
void Procesador::getStateInformation (juce::MemoryBlock& destino)
{
    if (sinGuardar && wrapperType == wrapperType_Standalone) { destino = estadoAjeno; return; }
    juce::ValueTree v ("SKZBinary");
    v.setProperty ("version", juce::String (SKZ_VERSION), nullptr);
    v.setProperty ("baja", pBaja->get(), nullptr);
    v.setProperty ("giro", pGiro->get(), nullptr);
    v.setProperty ("correr", pCorrer->get(), nullptr);
    v.setProperty ("rol", e.rol, nullptr);
    v.setProperty ("canal", e.canal, nullptr);
    v.setProperty ("llega", e.llega, nullptr);
    v.setProperty ("ritmo", e.ritmo, nullptr);
    v.setProperty ("ritmoTipo", e.ritmoTipo, nullptr);
    v.setProperty ("fase", e.fase, nullptr);
    v.setProperty ("swing", e.swing, nullptr);
    v.setProperty ("pwm", e.pwm, nullptr);
    v.setProperty ("suave", e.suave, nullptr);
    v.setProperty ("dispara", e.dispara, nullptr);
    v.setProperty ("forma", e.forma, nullptr);
    v.setProperty ("grilla", e.grilla, nullptr);
    v.setProperty ("todo", e.todo, nullptr);
    v.setProperty ("manual", e.manual, nullptr);
    v.setProperty ("propia", e.propia, nullptr);
    v.setProperty ("iman", e.iman, nullptr);
    v.setProperty ("corte", e.corte, nullptr);
    v.setProperty ("umbral", e.umbral, nullptr);
    v.setProperty ("faseAuto", e.faseAuto, nullptr);
    v.setProperty ("faseModo", e.faseModo, nullptr);
    v.setProperty ("faseCuanto", e.faseCuanto, nullptr);
    v.setProperty ("puntos", skzb::aTexto (e.puntos), nullptr);
    v.appendChild (ajustes.createCopy(), nullptr);
    if (auto xml = v.createXml()) copyXmlToBinary (*xml, destino);
}

void Procesador::setStateInformation (const void* datos, int tam)
{
    if (sinGuardar && wrapperType == wrapperType_Standalone) { estadoAjeno = juce::MemoryBlock (datos, (size_t) juce::jmax (0, tam)); return; }
    if (auto xml = getXmlFromBinary (datos, tam))
    {
        const auto v = juce::ValueTree::fromXml (*xml);
        if (! v.hasType ("SKZBinary")) return;
        mover (*pBaja, (float) v.getProperty ("baja", pBaja->get()));
        mover (*pGiro, (float) v.getProperty ("giro", pGiro->get()));
        mover (*pCorrer, (float) v.getProperty ("correr", pCorrer->get()));
        e.rol = (int) v.getProperty ("rol", e.rol);
        e.canal = (int) v.getProperty ("canal", e.canal);
        e.llega = (int) v.getProperty ("llega", e.llega);
        e.ritmo = (int) v.getProperty ("ritmo", e.ritmo);
        e.ritmoTipo = (int) v.getProperty ("ritmoTipo", e.ritmoTipo);
        e.fase = (float) v.getProperty ("fase", e.fase);
        e.swing = (float) v.getProperty ("swing", e.swing);
        e.pwm = (float) v.getProperty ("pwm", e.pwm);
        e.suave = (float) v.getProperty ("suave", e.suave);
        e.dispara = (int) v.getProperty ("dispara", e.dispara);
        e.forma = (int) v.getProperty ("forma", e.forma);
        e.grilla = (int) v.getProperty ("grilla", e.grilla);
        e.todo = (bool) v.getProperty ("todo", e.todo);
        e.manual = (bool) v.getProperty ("manual", e.manual);
        e.propia = (bool) v.getProperty ("propia", e.propia);
        e.iman = (bool) v.getProperty ("iman", e.iman);
        e.corte = (float) v.getProperty ("corte", e.corte);
        e.umbral = (float) v.getProperty ("umbral", e.umbral);
        // (un proyecto de antes de la 0.3.0 no los trae: FASE AUTO queda apagada y suena como sonaba)
        e.faseAuto = (bool) v.getProperty ("faseAuto", false);
        e.faseModo = (int) v.getProperty ("faseModo", 1);
        e.faseCuanto = (float) v.getProperty ("faseCuanto", 1.0f);
        if (v.hasProperty ("puntos")) skzb::deTexto (v.getProperty ("puntos").toString(), e.puntos);
        if (const auto aj = v.getChildWithName ("Ajustes"); aj.isValid())
            for (int i = 0; i < aj.getNumProperties(); ++i)
                if (seRecuerda (aj.getPropertyName (i)))
                    ajustes.setProperty (aj.getPropertyName (i), aj.getProperty (aj.getPropertyName (i)), nullptr);
        aplicar (false);
        cambio.fetch_add (1);
    }
}

juce::AudioProcessorEditor* Procesador::createEditor() { return new Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Procesador(); }
