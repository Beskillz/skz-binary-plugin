// SKZ BINARY · el programa de pruebas (consola).
// Pasa audio por el MISMO procesador del plugin (sin ventana ni placa de sonido), como lo haría un DAW, y saca números:
//   latencia · apagado idéntico · la curva de cada forma contra una cuenta hecha aparte · el anticipo · MANUAL con un salto a
//   pico · los cuatro disparos (bombo por la entrada lateral, emisor, tempo, MIDI) · el emisor con dos copias en cualquier orden,
//   en hilos distintos y con bloques de exportación · mismo resultado con cualquier tamaño de bloque · el giro · el corrimiento ·
//   la aguja · guardar y abrir el proyecto · sin clics al mover cosas · mono · otras frecuencias de muestreo · gasto.
// Con --vst3 <ruta> además carga el .vst3 armado como lo haría un DAW y repite lo principal con él.
// No toca nada guardado: todo lo que escribe va a la carpeta de salida.
// Con --medir <carpeta> no corre las pruebas: mide con sonidos de verdad (WAV) cuántos golpes encuentra y cuánto baja cada pista.
// Uso: skzb-prueba <carpeta de salida> [--vst3 <SKZ BINARY.vst3>] | --medir <carpeta con WAV>
#include "../../src/Procesador.h"
#include "../../src/Soporte.h"
#include "../../src/Regla.h"
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <thread>

namespace
{
const double PI = juce::MathConstants<double>::pi;
int fallas = 0, hechas = 0;
juce::StringArray informe;

juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
juce::String num (double v, int d = 3) { return juce::String (v, d); }

void dice (const juce::String& s)
{
    std::printf ("%s\n", s.toRawUTF8());
    std::fflush (stdout);
    informe.add (s);
}
void titulo (const char* s) { dice ({}); dice (U ("== ") + U (s)); }
void prueba (const juce::String& nombre, bool bien, const juce::String& detalle = {})
{
    ++hechas;
    if (! bien) ++fallas;
    dice ((bien ? juce::String ("  bien  ") : juce::String ("  MAL   ")) + nombre + (detalle.isNotEmpty() ? "   [" + detalle + "]" : juce::String()));
}
void dato (const juce::String& s) { dice ("        " + s); }

void ponerEntorno (const char* nombre, const juce::String& valor)
{
   #if JUCE_WINDOWS
    _putenv_s (nombre, valor.toRawUTF8());
   #else
    setenv (nombre, valor.toRawUTF8(), 1);
   #endif
}

// El DAW de mentira: le dice al plugin el tempo, el compás, si está sonando y en qué muestra va.
struct Cabezal final : juce::AudioPlayHead
{
    double fs = 48000.0, bpm = 128.0;
    juce::int64 muestra = 0;
    bool sonando = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (sonando);
        p.setBpm (bpm);
        p.setTimeSignature (TimeSignature { 4, 4 });
        p.setTimeInSamples (muestra);
        p.setTimeInSeconds ((double) muestra / fs);
        p.setPpqPosition ((double) muestra / fs * bpm / 60.0);
        return p;
    }
};

using Vec = std::vector<float>;

// Lo que entra en una pista: el audio de la entrada principal (se repite en círculo), un valor fijo sumado, el bombo por la
// entrada lateral y las notas MIDI (en muestras desde el arranque).
struct Entrada
{
    const Vec* izq = nullptr;
    const Vec* der = nullptr;
    float fijo = 0.0f;
    const Vec* lateral = nullptr;
    std::vector<juce::int64> notas;
};
struct Salida { Vec l, r; };

// un bloque de n muestras que empieza en «pos» (que además es el lugar del tema)
void tramo (juce::AudioProcessor& p, Cabezal& cab, juce::int64 pos, int n, const Entrada& e, Salida& s, bool apagado = false, juce::int64 lugar = -1)
{
    const int nIn = p.getTotalNumInputChannels(), nOut = p.getTotalNumOutputChannels(), nMain = p.getMainBusNumInputChannels();
    juce::AudioBuffer<float> buf (juce::jmax (1, nIn, nOut), n);
    buf.clear();
    for (int c = 0; c < nMain; ++c)
    {
        const Vec* v = c == 0 ? e.izq : (e.der != nullptr ? e.der : e.izq);
        float* d = buf.getWritePointer (c);
        for (int i = 0; i < n; ++i)
            d[i] = e.fijo + (v != nullptr && ! v->empty() ? (*v)[(size_t) ((pos + i) % (juce::int64) v->size())] : 0.0f);
    }
    if (e.lateral != nullptr && ! e.lateral->empty())
        for (int c = nMain; c < nIn; ++c)
        {
            float* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i) d[i] = (*e.lateral)[(size_t) ((pos + i) % (juce::int64) e.lateral->size())];
        }
    juce::MidiBuffer midi;
    for (auto t : e.notas)
        if (t >= pos && t < pos + n) midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), (int) (t - pos));
    cab.muestra = lugar >= 0 ? lugar : pos;
    if (apagado) p.processBlockBypassed (buf, midi); else p.processBlock (buf, midi);
    const float* a = buf.getReadPointer (0);
    const float* b = buf.getReadPointer (nOut > 1 ? 1 : 0);
    s.l.insert (s.l.end(), a, a + n);
    s.r.insert (s.r.end(), b, b + n);
}

// toda una pasada, con una lista de tamaños de bloque que se repite
Salida correr (juce::AudioProcessor& p, Cabezal& cab, int total, const std::vector<int>& bloques, const Entrada& e, bool apagado = false)
{
    Salida s;
    s.l.reserve ((size_t) total);
    s.r.reserve ((size_t) total);
    juce::int64 pos = 0;
    for (size_t k = 0; pos < total; ++k)
    {
        const int n = (int) std::min<juce::int64> (bloques[k % bloques.size()], total - pos);
        tramo (p, cab, pos, n, e, s, apagado);
        pos += n;
    }
    return s;
}

std::unique_ptr<Procesador> nuevo (double fs, int bloque, Cabezal& cab, const std::function<void (Procesador&)>& ajustar = {})
{
    auto p = std::make_unique<Procesador>();
    cab.fs = fs;
    p->setPlayHead (&cab);
    p->setRateAndBufferSizeDetails (fs, bloque);
    // Las pruebas de siempre parten de como venía la 0.1 (lo dispara el bombo, con una forma de fábrica sin pasar por el visor):
    // así siguen cuidando lo que ya andaba y los proyectos guardados. Lo que trae de fábrica la 0.2 se prueba en probarBombeoSolo.
    p->e.dispara = skzb::DISPARA_BOMBO;
    p->e.manual = false;
    p->e.propia = false;
    if (ajustar) ajustar (*p);
    p->aplicar (false);
    p->prepareToPlay (fs, bloque);
    return p;
}

// la mayor diferencia entre a[i + corr] y b[i]
double difMax (const Vec& a, const Vec& b, int corr, int desde, int hasta)
{
    double m = 0.0;
    for (int i = desde; i < hasta; ++i)
    {
        const int j = i + corr;
        if (j < 0 || j >= (int) a.size() || i >= (int) b.size()) continue;
        m = std::max (m, (double) std::abs (a[(size_t) j] - b[(size_t) i]));
    }
    return m;
}
double saltoMax (const Vec& a, int desde, int hasta)
{
    double m = 0.0;
    for (int i = std::max (1, desde); i < std::min (hasta, (int) a.size()); ++i) m = std::max (m, (double) std::abs (a[(size_t) i] - a[(size_t) i - 1]));
    return m;
}
std::complex<double> tono (const Vec& y, int desde, int n, double f, double fs)
{
    std::complex<double> s = 0.0;
    for (int i = 0; i < n; ++i) s += (double) y[(size_t) (desde + i)] * std::exp (std::complex<double> (0.0, -2.0 * PI * f * (double) i / fs));
    return s * (2.0 / (double) n);
}
double grados (double rad) { return std::atan2 (std::sin (rad), std::cos (rad)) * 180.0 / PI; }

std::vector<juce::int64> golpesVistos (Procesador& p)
{
    std::vector<juce::int64> t;
    const int n = p.motor.nRegistro.load();
    for (int i = std::max (0, n - 64); i < n; ++i) t.push_back (p.motor.registro[(size_t) (i % 64)].load());
    return t;
}
std::vector<skzb::Golpe> medidos (Procesador& p)
{
    std::vector<skzb::Golpe> v;
    skzb::Golpe g;
    while (p.motor.sacarGolpe (g)) v.push_back (g);
    return v;
}

// La cuenta hecha aparte de cuánto tiene que quedar del bajo en cada muestra, con el bombeo disparado por golpes (o notas).
struct Referencia
{
    std::function<double (double)> F;       // la forma: x de 0 a 1 → cuánto queda (0 a 1)
    double Ls = 1.0, ant = 240.0, piso = 0.0;
    std::vector<juce::int64> t;             // las horas de los disparos, en orden
    double en (juce::int64 tau) const
    {
        const int j = (int) (std::upper_bound (t.begin(), t.end(), tau) - t.begin()) - 1;
        const bool hay = j >= 0;
        double f = F (hay ? std::min (1.0, (double) (tau - t[(size_t) j]) / Ls) : 1.0);
        if (j + 1 < (int) t.size())
        {
            const double falta = (double) (t[(size_t) j + 1] - tau);
            if (falta < ant)
            {
                const double fin = F (hay ? std::min (1.0, ((double) (t[(size_t) j + 1] - t[(size_t) j]) - ant) / Ls) : 1.0);
                f = fin + (F (0.0) - fin) * (0.5 - 0.5 * std::cos (PI * (1.0 - falta / ant)));
            }
        }
        return piso + (1.0 - piso) * f;
    }
};

double pisoDe (double dB) { return std::pow (10.0, -dB / 20.0); }

void guardarWav (const juce::File& f, const Vec& l, const Vec& r, double fs)
{
    // un WAV de 24 bits, estéreo, escrito a mano (así el programa de pruebas no carga nada más)
    f.deleteFile();
    juce::FileOutputStream o (f);
    if (! o.openedOk()) return;
    const int n = (int) std::min (l.size(), r.size()), bytes = n * 6;
    o.write ("RIFF", 4); o.writeInt (36 + bytes); o.write ("WAVEfmt ", 8); o.writeInt (16); o.writeShort (1); o.writeShort (2);
    o.writeInt (juce::roundToInt (fs)); o.writeInt (juce::roundToInt (fs) * 6); o.writeShort (6); o.writeShort (24);
    o.write ("data", 4); o.writeInt (bytes);
    juce::MemoryBlock m ((size_t) bytes);
    auto* d = static_cast<unsigned char*> (m.getData());
    for (int i = 0; i < n; ++i)
        for (const float v : { l[(size_t) i], r[(size_t) i] })
        {
            const int x = juce::roundToInt (8388607.0 * (double) juce::jlimit (-1.0f, 1.0f, v));
            *d++ = (unsigned char) (x & 0xff); *d++ = (unsigned char) ((x >> 8) & 0xff); *d++ = (unsigned char) ((x >> 16) & 0xff);
        }
    o.write (m.getData(), m.getSize());
}

const std::vector<int> B512 { 512 };

// ───────────────────────────────────────── las pruebas ─────────────────────────────────────────

void probarLatenciaYApagado (double fs, const skzb::Demo& demo)
{
    titulo ("La latencia, y que apagado o sin hacer nada el sonido salga idéntico");
    const int total = (int) (2.5 * fs);
    Entrada e;
    e.izq = &demo.bajo[0];
    e.der = &demo.bajo[1];
    e.lateral = &demo.bombo;
    auto identico = [&] (const Salida& s, int lat)
    {
        double m = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const float l = i >= lat ? demo.bajo[0][(size_t) (i - lat)] : 0.0f, r = i >= lat ? demo.bajo[1][(size_t) (i - lat)] : 0.0f;
            m = std::max ({ m, (double) std::abs (s.l[(size_t) i] - l), (double) std::abs (s.r[(size_t) i] - r) });
        }
        return m;
    };
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pBaja, 0.0f); });
        const int M = p->motor.margen();
        prueba (U ("con la entrada lateral declara 10 ms de latencia"), p->getLatencySamples() == M && M == juce::roundToInt (0.010 * fs), juce::String (p->getLatencySamples()) + " muestras");
        const auto s = correr (*p, cab, total, B512, e);
        const double m = identico (s, M);
        prueba (U ("con «cuánto baja» en 0 (y sin giro ni corrimiento) sale lo mismo que entró, 10 ms después"), m == 0.0, "diferencia " + num (m, 9));
    }
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pGiro, 45.0f); Procesador::mover (*q.pCorrer, 2.0f); });
        const auto s = correr (*p, cab, total, B512, e, true);
        const double m = identico (s, p->motor.margen());
        prueba (U ("apagado desde el DAW (bajando 30 dB, girado y corrido) sale lo mismo que entró, 10 ms después"), m == 0.0, "diferencia " + num (m, 9));
    }
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.canal = 8; Procesador::mover (*q.pBaja, 0.0f); });
        const int lat = p->motor.margen() + p->retardoDelEmisor();
        prueba (U ("con el emisor declara 10 ms más el retardo del emisor"), p->getLatencySamples() == lat && p->retardoDelEmisor() == 2048,
                juce::String (p->getLatencySamples()) + " muestras = " + num (1000.0 * p->getLatencySamples() / fs, 1) + " ms");
        const auto s = correr (*p, cab, total, B512, e);
        const double m = identico (s, lat);
        prueba (U ("y sin hacer nada sale idéntico, esa latencia después"), m == 0.0, "diferencia " + num (m, 9));
    }
}

// Con un «bajo» que es un valor fijo de 1, lo que sale es directamente cuánto deja pasar el bombeo: se compara muestra por
// muestra con la cuenta hecha aparte.
void probarFormas (double fs, const skzb::Demo& demo, bool completo)
{
    titulo (("Las seis formas de siempre, con el bombo por la entrada lateral (" + juce::String (juce::roundToInt (fs)) + " muestras por segundo)").toRawUTF8());
    const int total = demo.largo;
    const double negra = 60.0 / skzb::Demo::BPM;
    std::vector<juce::int64> reales;
    for (int i = 0; i < skzb::Demo::NEGRAS; ++i) reales.push_back (juce::roundToInt ((double) i * negra * fs));
    reales.push_back (juce::roundToInt (15.5 * negra * fs));
    std::sort (reales.begin(), reales.end());
    double peorTodas = 0.0, peorSalto = 0.0, peorHora = 0.0, peorFondo = 0.0;
    bool cuenta = true;
    for (int f = 0; f < 6; ++f)   // las seis de la 0.1, leídas derecho como en un proyecto viejo; las 16, pasadas por el visor, están en probarLfo
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [f] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.forma = f; });
        Entrada e;
        e.fijo = 1.0f;
        e.lateral = &demo.bombo;
        const auto s = correr (*p, cab, total, B512, e);
        const auto vistos = golpesVistos (*p);
        if (vistos.size() != reales.size()) cuenta = false;
        for (size_t i = 0; i < std::min (vistos.size(), reales.size()); ++i) peorHora = std::max (peorHora, std::abs ((double) (vistos[i] - reales[i])) * 1000.0 / fs);
        Referencia ref;
        const auto puntos = skzb::formasDeFabrica()[(size_t) f].p;
        ref.F = [puntos] (double x) { return skzb::valorForma (puntos, x); };
        ref.Ls = negra * fs;
        ref.ant = skzb::ANTICIPO * fs;
        ref.piso = pisoDe (30.0);
        ref.t = vistos;
        const int M = p->motor.margen();
        double peor = 0.0;
        for (int i = (int) (0.6 * fs); i < total; ++i) peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - ref.en ((juce::int64) i - M)));
        for (auto t : vistos)
            if (t + M > (int) (0.6 * fs) && t + M < total) peorFondo = std::max (peorFondo, std::abs ((double) s.l[(size_t) (t + M)] - ref.piso));
        peorTodas = std::max (peorTodas, peor);
        peorSalto = std::max (peorSalto, saltoMax (s.l, (int) (0.6 * fs), total));
        if (completo) dato (U (skzb::formasDeFabrica()[(size_t) f].es) + U (": se aparta de la cuenta, como mucho, ") + num (peor, 4) + " (de 0 a 1)");
    }
    prueba (U ("encuentra los 17 golpes del tema de muestra, ni uno más ni uno menos"), cuenta);
    prueba (U ("cada golpe lo encuentra a menos de 1 ms de donde empieza"), peorHora < 1.0, U ("el peor: ") + num (peorHora, 2) + " ms");
    prueba (U ("la curva que sale es la de la forma, con las seis"), peorTodas < 0.006, U ("lo que más se aparta: ") + num (peorTodas, 4));
    prueba (U ("el anticipo: en el momento del golpe el bajo ya está abajo del todo (−30 dB)"), peorFondo < 0.004, U ("se aparta ") + num (peorFondo, 4));
    prueba (U ("sin escalones: de una muestra a la otra nunca salta más que una rampa de 5 ms"), peorSalto < 0.0075 * 48000.0 / fs + 0.0005, U ("el salto más grande: ") + num (peorSalto, 4));
}

void probarTempoYMidi (double fs)
{
    titulo ("El bombeo a tempo (sin bombo) y con notas MIDI");
    const double negra = 60.0 / 128.0;
    const int total = (int) (8.0 * fs);
    Entrada e;
    e.fijo = 1.0f;
    static const char* const nombres[] { "1/16", "1/8", "1/4", "1 compás", "2 compases", "4 compases", "1/2", "1/32" };
    double peorT = 0.0, peorSalto = 0.0;
    const auto puntos = skzb::formasDeFabrica()[0].p;
    for (int r = 0; r < skzb::N_RITMOS; ++r)
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [r] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.dispara = skzb::DISPARA_TEMPO; q.e.ritmo = r; });
        const auto s = correr (*p, cab, total, { 512, 64, 1024, 333 }, e);
        const int M = p->motor.margen();
        const double Lb = skzb::negrasDeRitmo (r, 4, 4), Ls = Lb * negra * fs, ant = skzb::ANTICIPO * fs, piso = pisoDe (30.0);
        auto F = [&puntos] (double x) { return skzb::valorForma (puntos, x); };
        double peor = 0.0;
        for (int i = (int) (0.6 * fs); i < total; ++i)
        {
            const double v = (double) (i - M) / Ls, x = v - std::floor (v), falta = (1.0 - x) * Ls;
            double f = F (x);
            if (falta < ant)
            {
                const double fin = F (std::max (0.0, 1.0 - ant / Ls));
                f = fin + (F (0.0) - fin) * (0.5 - 0.5 * std::cos (PI * (1.0 - falta / ant)));
            }
            peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - (piso + (1.0 - piso) * f)));
        }
        dato (U (nombres[r]) + U (": se aparta de la cuenta ") + num (peor, 4));
        peorT = std::max (peorT, peor);
        peorSalto = std::max (peorSalto, saltoMax (s.l, (int) (0.6 * fs), total));
    }
    prueba (U ("TEMPO: baja justo en cada tiempo, en los ocho ritmos, con bloques de cualquier tamaño"), peorT < 0.006, U ("lo que más se aparta: ") + num (peorT, 4));
    prueba (U ("TEMPO: sin escalones"), peorSalto < 0.0075 * 48000.0 / fs + 0.0005, U ("el salto más grande: ") + num (peorSalto, 4));
    {
        Cabezal cab;
        cab.sonando = false;
        auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.dispara = skzb::DISPARA_MIDI; });
        Entrada em = e;
        for (double seg : { 0.7, 1.17, 1.9, 2.05, 2.9, 3.3691, 4.2, 5.5, 5.75, 6.9 }) em.notas.push_back ((juce::int64) std::llround (seg * fs));
        const auto s = correr (*p, cab, total, { 512, 96, 2048 }, em);
        Referencia ref;
        ref.F = [&puntos] (double x) { return skzb::valorForma (puntos, x); };
        ref.Ls = negra * fs;
        ref.ant = skzb::ANTICIPO * fs;
        ref.piso = pisoDe (30.0);
        ref.t = em.notas;
        const int M = p->motor.margen();
        double peor = 0.0;
        for (int i = (int) (0.3 * fs); i < total; ++i) peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - ref.en ((juce::int64) i - M)));
        prueba (U ("MIDI: cada nota dispara el bombeo en su muestra exacta, con el tema parado y todo"), peor < 0.006, U ("lo que más se aparta: ") + num (peor, 4));
        prueba (U ("MIDI: sin escalones"), saltoMax (s.l, (int) (0.3 * fs), total) < 0.0075 * 48000.0 / fs + 0.0005);
    }
}

void probarManual (double fs, const juce::File& carpeta, const skzb::Demo& demo)
{
    titulo ("El modo MANUAL: una forma dibujada, con un salto a pico");
    const double negra = 60.0 / 128.0, Ls = negra * fs;
    const int total = (int) (6.0 * fs);
    const skzb::Puntos dibujo { { 0.0f, 0.0f, skzb::tension (1.6), 'c' }, { 0.375f, 1.0f, 0.0f, 'c' }, { 0.5f, 1.0f, 0.0f, 'c' },
                                { 0.5f, 0.25f, 1.0f / 3.0f, 's' }, { 0.75f, 1.0f, 0.0f, 'e' }, { 0.875f, 0.5f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } };
    Cabezal cab;
    auto p = nuevo (fs, 512, cab, [&dibujo] (Procesador& q)
    {
        q.e.llega = Procesador::LLEGA_LATERAL; q.e.dispara = skzb::DISPARA_MIDI; q.e.manual = true; q.e.propia = true; q.e.puntos = dibujo;
    });
    Entrada e;
    e.fijo = 1.0f;
    for (int i = 1; i < 12; ++i) e.notas.push_back ((juce::int64) std::llround ((double) i * Ls));
    const auto s = correr (*p, cab, total, B512, e);
    // la cuenta aparte: la forma, promediada en una ventana de 3 ms
    skzb::Tabla tabla;
    skzb::aTabla (dibujo, tabla);
    const double medio = 0.0015 * fs / Ls;
    Referencia ref;
    ref.F = [&tabla, medio] (double x)
    {
        double suma = 0.0;
        const int N = 400;
        for (int j = 0; j < N; ++j) suma += skzb::deTabla (tabla, std::clamp (x - medio + 2.0 * medio * ((double) j + 0.5) / (double) N, 0.0, 1.0));
        return suma / (double) N;
    };
    ref.Ls = Ls;
    ref.ant = skzb::ANTICIPO * fs;
    ref.piso = pisoDe (30.0);
    ref.t = e.notas;
    const int M = p->motor.margen();
    double peor = 0.0;
    for (int i = (int) (0.6 * fs); i < total; ++i) peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - ref.en ((juce::int64) i - M)));
    const double salto = saltoMax (s.l, (int) (0.6 * fs), total);
    prueba (U ("lo dibujado (curva, ese, escalón y un salto a pico) es lo que suena"), peor < 0.006, U ("lo que más se aparta: ") + num (peor, 4));
    prueba (U ("el salto a pico no hace clic: baja en una rampa de 3 ms"), salto < 0.0085 * 48000.0 / fs, U ("el salto más grande de una muestra a la otra: ") + num (salto, 4) + U (" (un salto de verdad sería 0,73)"));

    // para escuchar: el tema de muestra con esta forma
    Cabezal cab2;
    auto p2 = nuevo (fs, 512, cab2, [&dibujo] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.manual = true; q.e.propia = true; q.e.puntos = dibujo; });
    Entrada e2;
    e2.izq = &demo.bajo[1];
    e2.lateral = &demo.bombo;
    auto s2 = correr (*p2, cab2, demo.largo, B512, e2);
    const int M2 = p2->motor.margen();
    for (int i = M2; i < demo.largo; ++i)
    {
        s2.l[(size_t) i] = 0.7f * (s2.l[(size_t) i] + demo.bombo[(size_t) (i - M2)]);
        s2.r[(size_t) i] = 0.7f * (s2.r[(size_t) i] + demo.bombo[(size_t) (i - M2)]);
    }
    guardarWav (carpeta.getChildFile ("escuchar-manual-con-salto.wav"), s2.l, s2.r, fs);
}

// El emisor: una copia en la pista del bombo (EL BOMBO) y otra en la del bajo. Tiene que dar EXACTAMENTE lo mismo que con el
// bombo ruteado por la entrada lateral, se procese primero la pista que sea.
enum { ORDEN_BOMBO_PRIMERO, ORDEN_BAJO_PRIMERO, ORDEN_AZAR, ORDEN_HILOS };

struct Par
{
    Salida bajo, bombo;
    int tardes = 0, latBajo = 0, latBombo = 0, retardo = 0, golpes = 0, oyentes = 0, emisores = 0;
};

Par correrPar (double fs, int bloqueMax, int orden, int total, const skzb::Demo& demo, int canalBombo, int canalBajo, bool bloquesAlAzar, int semilla,
               double pararDe = -1.0, double pararA = -1.0, double vueltaEn = -1.0, double vueltaA = -1.0)
{
    Cabezal cE, cR;
    auto E = nuevo (fs, bloqueMax, cE, [canalBombo] (Procesador& q) { q.e.rol = Procesador::ROL_BOMBO; q.e.canal = canalBombo; });
    auto R = nuevo (fs, bloqueMax, cR, [canalBajo] (Procesador& q) { q.e.canal = canalBajo; });
    Entrada eE, eR;
    eE.izq = &demo.bombo;
    eR.izq = &demo.bajo[0];
    eR.der = &demo.bajo[1];
    Par r;
    r.latBajo = R->getLatencySamples();
    r.latBombo = E->getLatencySamples();
    r.retardo = R->retardoDelEmisor();
    if (auto* c = R->canalActual()) { r.oyentes = c->oyentes.load(); r.emisores = c->emisores.load(); }
    juce::Random azar (semilla);
    juce::int64 pos = 0, lugar = 0;
    while (pos < total)
    {
        int n = bloquesAlAzar ? 1 + azar.nextInt (bloqueMax) : bloqueMax;
        n = (int) std::min<juce::int64> (n, total - pos);
        const double seg = (double) pos / fs;
        const bool sonando = ! (pararDe >= 0.0 && seg >= pararDe && seg < pararA);
        if (vueltaEn >= 0.0 && seg >= vueltaEn) { lugar = (juce::int64) std::llround (vueltaA * fs); vueltaEn = -1.0; }   // el DAW salta (una vuelta de loop)
        cE.sonando = cR.sonando = sonando;
        // el audio de cada pista sale del lugar del tema, como en un DAW
        auto pistaBombo = [&] { tramo (*E, cE, lugar, n, eE, r.bombo, false, lugar); };
        auto pistaBajo = [&] { tramo (*R, cR, lugar, n, eR, r.bajo, false, lugar); };
        const int o = orden == ORDEN_AZAR ? (azar.nextBool() ? ORDEN_BOMBO_PRIMERO : ORDEN_BAJO_PRIMERO) : orden;
        if (o == ORDEN_HILOS)
        {
            std::thread a (pistaBombo), b (pistaBajo);
            a.join();
            b.join();
        }
        else if (o == ORDEN_BOMBO_PRIMERO) { pistaBombo(); pistaBajo(); }
        else { pistaBajo(); pistaBombo(); }
        pos += n;
        if (sonando) lugar += n;
    }
    r.tardes = R->tardes.load();
    r.golpes = R->motor.nRegistro.load();
    return r;
}

void probarEmisor (double fs, const skzb::Demo& demo, const juce::File& carpeta)
{
    titulo ("El emisor: el bombo llega solo desde su pista, sin rutear nada");
    const int total = demo.largo;
    // la vara: lo mismo con el bombo por la entrada lateral
    Salida vara;
    int M = 0;
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; });
        Entrada e;
        e.izq = &demo.bajo[0];
        e.der = &demo.bajo[1];
        e.lateral = &demo.bombo;
        vara = correr (*p, cab, total, B512, e);
        M = p->motor.margen();
    }
    struct Caso { const char* nombre; int bloque; int orden; bool azar; };
    const Caso casos[] {
        { "primero la pista del bombo, bloques de 512", 512, ORDEN_BOMBO_PRIMERO, false },
        { "primero la pista del bajo, bloques de 512", 512, ORDEN_BAJO_PRIMERO, false },
        { "bloques de 64, cualquiera primero", 64, ORDEN_AZAR, false },
        { "bloques de tamaño cambiante (hasta 4096), cualquiera primero", 4096, ORDEN_AZAR, true },
        { "las dos pistas a la vez, en hilos distintos, bloques de 256", 256, ORDEN_HILOS, false },
        { "como al exportar: bloques de 8192, primero el bajo", 8192, ORDEN_BAJO_PRIMERO, false },
        { "como al exportar: bloques cambiantes hasta 8192, en hilos distintos", 8192, ORDEN_HILOS, true } };
    int canal = 1;
    bool guardado = false;
    for (const auto& c : casos)
    {
        const auto r = correrPar (fs, c.bloque, c.orden, total, demo, canal, canal, c.azar, 1234 + canal);
        const int D = r.retardo;
        const double dif = std::max (difMax (r.bajo.l, vara.l, D, 0, total - D), difMax (r.bajo.r, vara.r, D, 0, total - D));
        double difBombo = 0.0;
        for (int i = M + D; i < total; ++i) difBombo = std::max (difBombo, (double) std::abs (r.bombo.l[(size_t) i] - demo.bombo[(size_t) (i - M - D)]));
        const bool bien = dif == 0.0 && r.tardes == 0 && difBombo == 0.0 && r.latBajo == M + D && r.latBombo == M + D && r.oyentes == 1 && r.emisores == 1;
        prueba (U (c.nombre) + U (": idéntico a rutearlo por la entrada lateral"), bien,
                "diferencia " + num (dif, 9) + U (" · llegó tarde ") + juce::String (r.tardes) + U (" veces · el bombo sale igual (dif. ") + num (difBombo, 9) + U (") · latencia de las dos pistas ")
                    + num (1000.0 * r.latBajo / fs, 1) + " ms");
        if (! guardado)
        {
            guardado = true;
            Vec l ((size_t) total, 0.0f), rr ((size_t) total, 0.0f);
            for (int i = 0; i < total; ++i)
            {
                l[(size_t) i] = 0.7f * (r.bajo.l[(size_t) i] + r.bombo.l[(size_t) i]);
                rr[(size_t) i] = 0.7f * (r.bajo.r[(size_t) i] + r.bombo.l[(size_t) i]);
            }
            guardarWav (carpeta.getChildFile ("escuchar-emisor.wav"), l, rr, fs);
        }
        ++canal;
        if (canal > 6) canal = 1;
    }
    {
        const auto r = correrPar (fs, 512, ORDEN_BOMBO_PRIMERO, total, demo, 7, 8, false, 9);
        prueba (U ("canales distintos (bombo en el 7, bajo en el 8): al bajo no le llega nada"), r.golpes == 0 && r.oyentes == 1 && r.emisores == 0, juce::String (r.golpes) + " golpes");
    }
    {
        const auto r = correrPar (fs, 512, ORDEN_AZAR, (int) (8.0 * fs), demo, 7, 7, false, 10, 2.0, 4.0);
        prueba (U ("con el tema parado dos segundos no manda (y no se rompe): al volver sigue encontrando los golpes"), r.tardes == 0 && r.golpes >= 12 && r.golpes <= 15,
                juce::String (r.golpes) + U (" golpes en 6 s sonando · tarde ") + juce::String (r.tardes));
    }
    {
        const auto r = correrPar (fs, 512, ORDEN_AZAR, (int) (8.0 * fs), demo, 6, 6, false, 11, -1.0, -1.0, 4.0, 60.0 / 128.0 * 4.0);
        prueba (U ("una vuelta de loop (el tema salta para atrás): sigue sin llegar tarde ni perder golpes"), r.tardes == 0 && r.golpes >= 17 && r.golpes <= 19,
                juce::String (r.golpes) + " golpes en 8 s · tarde " + juce::String (r.tardes));
    }
}

void probarBloques (double fs, const skzb::Demo& demo, const juce::File& carpeta)
{
    titulo ("El mismo resultado con cualquier tamaño de bloque");
    const int total = demo.largo;
    Entrada e;
    e.izq = &demo.bajo[0];
    e.der = &demo.bajo[1];
    e.lateral = &demo.bombo;
    auto hacer = [&] (const std::vector<int>& bloques, int maximo)
    {
        Cabezal cab;
        auto p = nuevo (fs, maximo, cab, [] (Procesador& q)
        {
            q.e.llega = Procesador::LLEGA_LATERAL; q.e.forma = 5; q.e.corte = 120.0f;
            Procesador::mover (*q.pGiro, 37.0f); Procesador::mover (*q.pCorrer, 2.5f);
        });
        return correr (*p, cab, total, bloques, e);
    };
    const auto a = hacer ({ 512 }, 512);
    double peor = 0.0;
    for (const auto& b : { std::vector<int> { 32 }, std::vector<int> { 64 }, std::vector<int> { 4096 }, std::vector<int> { 8192 }, std::vector<int> { 1, 7, 333, 2048, 96, 4096, 13 } })
    {
        const auto s = hacer (b, 8192);
        peor = std::max ({ peor, difMax (s.l, a.l, 0, 0, total), difMax (s.r, a.r, 0, 0, total) });
    }
    prueba (U ("bloques de 32, 64, 4096, 8192 y cambiantes dan lo mismo que 512 (bombeando, girado y corrido)"), peor < 1.0e-6, "diferencia " + num (peor, 9));
    Vec l ((size_t) total, 0.0f), r ((size_t) total, 0.0f);
    const int M = juce::roundToInt (0.010 * fs);
    for (int i = M; i < total; ++i)
    {
        l[(size_t) i] = 0.7f * (a.l[(size_t) i] + demo.bombo[(size_t) (i - M)]);
        r[(size_t) i] = 0.7f * (a.r[(size_t) i] + demo.bombo[(size_t) (i - M)]);
    }
    guardarWav (carpeta.getChildFile ("escuchar-contratiempo-girado.wav"), l, r, fs);
}

void probarGiroYCorrer (double fs)
{
    titulo ("El giro de fase y el corrimiento, a mano");
    const int total = (int) (3.0 * fs);
    auto seno = [&] (double f)
    {
        Vec v ((size_t) juce::roundToInt (fs));   // un segundo justo: se repite sin costura si f es entera
        for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (0.5 * std::sin (2.0 * PI * f * (double) i / fs));
        return v;
    };
    auto hacer = [&] (const Vec& bajo, float giro, float correr_, float corte = 150.0f, bool todo = true)
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [giro, correr_, corte, todo] (Procesador& q)
        {
            q.e.llega = Procesador::LLEGA_LATERAL; q.e.corte = corte; q.e.todo = todo;
            Procesador::mover (*q.pBaja, 0.1f); Procesador::mover (*q.pGiro, giro); Procesador::mover (*q.pCorrer, correr_);
        });
        Entrada e;
        e.izq = &bajo;
        return correr (*p, cab, total, B512, e);
    };
    {
        const auto bajo = seno (50.0);
        const int desde = (int) (1.5 * fs), n = juce::roundToInt (fs);
        const auto base = tono (hacer (bajo, 0.0f, 0.0f).l, desde, n, 50.0, fs);
        double peorG = 0.0, peorDb = 0.0;
        for (float g : { 90.0f, -90.0f, 180.0f, 45.0f, -135.0f })
        {
            const auto c = tono (hacer (bajo, g, 0.0f).l, desde, n, 50.0, fs);
            peorG = std::max (peorG, std::abs (grados (std::arg (c) - std::arg (base) - (double) g * PI / 180.0)));
            peorDb = std::max (peorDb, std::abs (20.0 * std::log10 (std::abs (c) / std::abs (base))));
        }
        prueba (U ("GIRO: un bajo de 50 Hz gira lo que se le pide (90, −90, 180, 45 y −135 grados)"), peorG < 3.0, U ("se equivoca, como mucho, ") + num (peorG, 2) + U (" grados"));
        prueba (U ("GIRO: girar no le cambia el volumen al bajo"), peorDb < 0.3, U ("cambia, como mucho, ") + num (peorDb, 3) + " dB");
        {   // 0.3.0: el cero del GIRO es lo que sale con el GIRO en 0. Con BAJA: TODO (lo de arriba), el bajo como entra; con GRAVES,
            // los graves como salen del cruce, que los atrasa.
            const auto baseG = tono (hacer (bajo, 0.0f, 0.0f, 150.0f, false).l, desde, n, 50.0, fs);
            double peor = 0.0;
            for (float g : { 90.0f, -135.0f })
                peor = std::max (peor, std::abs (grados (std::arg (tono (hacer (bajo, g, 0.0f, 150.0f, false).l, desde, n, 50.0, fs)) - std::arg (baseG) - (double) g * PI / 180.0)));
            const double atraso = grados (std::arg (baseG) - std::arg (base));
            prueba (U ("GIRO con BAJA: GRAVES: gira lo que se le pide desde como salen los graves del cruce"), peor < 3.0, U ("se equivoca, como mucho, ") + num (peor, 2) + U (" grados"));
            prueba (U ("con BAJA: TODO y el GIRO en 0 el bajo no pasa por el cruce; con GRAVES sí, y eso atrasa los graves"), atraso < -40.0 && atraso > -75.0,
                    U ("a 50 Hz, con GRAVES sale ") + num (atraso, 1) + U (" grados contra TODO"));
            const auto apenas = tono (hacer (bajo, 1.0f, 0.0f).l, desde, n, 50.0, fs);
            prueba (U ("con BAJA: TODO, sacar el GIRO de 0 no pega un salto: con 1 grado pedido gira 1 grado"), std::abs (grados (std::arg (apenas) - std::arg (base)) - 1.0) < 2.0,
                    U ("gira ") + num (grados (std::arg (apenas) - std::arg (base)), 2) + U (" grados"));
        }
        for (double f : { 35.0, 70.0, 100.0 })
        {
            const auto b2 = seno (f);
            const auto b0 = tono (hacer (b2, 0.0f, 0.0f).l, desde, n, f, fs), c = tono (hacer (b2, 90.0f, 0.0f).l, desde, n, f, fs);
            dato (U ("con 90 grados pedidos, una nota de ") + juce::String (juce::roundToInt (f)) + U (" Hz gira ") + num (grados (std::arg (c) - std::arg (b0)), 1) + U (" grados y cambia ")
                  + num (20.0 * std::log10 (std::abs (c) / std::abs (b0)), 2) + " dB");
        }
    }
    {
        const auto bajo = seno (50.0);
        const auto mas = hacer (bajo, 0.0f, 3.0f), menos = hacer (bajo, 0.0f, -3.0f);
        const int d = juce::roundToInt (0.006 * fs);
        const double dif = difMax (mas.l, menos.l, d, (int) (0.5 * fs), total - d);
        prueba (U ("CORRER: +3 ms y −3 ms dan lo mismo, 6 ms corrido (atrasa y adelanta de verdad)"), dif < 1.0e-6, "diferencia " + num (dif, 9));
        const int desde = (int) (1.5 * fs), n = juce::roundToInt (fs);
        const double fase = grados (std::arg (tono (mas.l, desde, n, 50.0, fs)) - std::arg (tono (hacer (bajo, 0.0f, 0.0f).l, desde, n, 50.0, fs)));
        prueba (U ("CORRER: +3 ms atrasa el bajo 3 ms (a 50 Hz son 54 grados)"), std::abs (fase + 54.0) < 1.0, num (fase, 2) + U (" grados"));
    }
}

// La aguja: con señales hechas a propósito, tiene que decir lo que es.
void probarAguja (double fs, const skzb::Demo& demo)
{
    titulo ("La aguja: suman, se restan, y con qué giro sumarían");
    const double negra = 60.0 / 128.0;
    const int total = (int) (16.0 * negra * fs);
    // un «bombo» y un «bajo» que son la misma nota de 55 Hz que se apaga, en cada negra (el bombo, con un clic para que se lo encuentre)
    Vec k ((size_t) total, 0.0f), b ((size_t) total, 0.0f);
    juce::Random azar (5);
    for (int g = 0; g < 16; ++g)
    {
        const int i0 = juce::roundToInt ((double) g * negra * fs), largo = juce::roundToInt (0.40 * fs);
        for (int j = 0; j < largo && i0 + j < total; ++j)
        {
            const double t = (double) j / fs, env = (1.0 - std::exp (-t / 0.001)) * std::exp (-t / 0.12) * (j > largo - 480 ? (double) (largo - j) / 480.0 : 1.0);
            const double v = 0.7 * env * std::sin (2.0 * PI * 55.0 * t);
            b[(size_t) (i0 + j)] = (float) v;
            k[(size_t) (i0 + j)] = (float) (v + (j < 96 ? 0.2 * (azar.nextDouble() - 0.5) * (1.0 - (double) j / 96.0) : 0.0));
        }
    }
    auto medir = [&] (const Vec& bombo, const Vec& bajo, float signo, float giro, float baja, bool todo = false)
    {
        Cabezal cab;
        auto p = nuevo (fs, 512, cab, [giro, baja, todo] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.todo = todo; Procesador::mover (*q.pBaja, baja); Procesador::mover (*q.pGiro, giro); });
        Vec bb = bajo;
        for (auto& v : bb) v *= signo;
        Entrada e;
        e.izq = &bb;
        e.lateral = &bombo;
        correr (*p, cab, (int) std::min<size_t> (bombo.size(), (size_t) total), B512, e);
        const auto v = medidos (*p);
        skzb::Golpe m;
        int n = 0;
        double sx = 0.0, sy = 0.0;
        for (size_t i = 2; i < v.size(); ++i)
            if (v[i].vale)
            {
                ++n; m.antes += v[i].antes; m.ahora += v[i].ahora; m.mejor += v[i].mejor;
                sx += std::cos ((double) v[i].conviene * PI / 180.0); sy += std::sin ((double) v[i].conviene * PI / 180.0);
            }
        if (n > 0) { m.antes /= (float) n; m.ahora /= (float) n; m.mejor /= (float) n; m.conviene = (float) (std::atan2 (sy, sx) * 180.0 / PI); m.vale = true; }
        return m;
    };
    auto texto = [] (const skzb::Golpe& g) { return "antes " + num (g.antes, 2) + " dB, ahora " + num (g.ahora, 2) + U (" dB, con el mejor giro ") + num (g.mejor, 2) + " dB, conviene " + num (g.conviene, 0) + U ("°"); };
    const auto igual = medir (k, b, 1.0f, 0.0f, 0.1f);
    prueba (U ("bombo y bajo iguales y a la par: como entran, suman del todo (+3 dB)"), igual.vale && std::abs (igual.antes - 3.0f) < 0.25f, texto (igual));
    // El cruce que parte el bajo en graves y agudos atrasa los graves (unos 60° en 55 Hz con el corte en 150): como salen, ya no
    // suman del todo. Desde la 0.3.0 el medidor lo ve (antes comparaba con los graves sin ese atraso y marcaba +3 dB igual, y el
    // giro que aconsejaba quedaba corrido esos 60°) y dice con qué giro vuelven a sumar. Se comprueba contra la medida de afuera
    // en «FASE AUTO» (el bajo AL REVÉS del tema de muestra).
    auto vueltaG = [] (float a) { while (a > 180.0f) a -= 360.0f; while (a <= -180.0f) a += 360.0f; return a; };
    prueba (U ("…y el medidor ve lo que el cruce les corre a los graves: como salen suman menos, y dice con qué giro vuelven a sumar del todo"),
            igual.vale && igual.ahora < igual.antes - 0.5f && igual.conviene > 40.0f && igual.conviene < 80.0f && igual.mejor > 2.6f, texto (igual));
    {   // con BAJA: TODO y sin giro no pasa por el cruce (0.3.0): como salen, suman lo mismo que como entran
        const auto enTodo = medir (k, b, 1.0f, 0.0f, 0.1f, true), enTodoBajando = medir (k, b, 1.0f, 0.0f, 30.0f, true);
        prueba (U ("…pero con BAJA: TODO y sin giro no pasa por el cruce: como salen, siguen sumando del todo"),
                enTodo.vale && std::abs (enTodo.ahora - 3.0f) < 0.25f && std::abs (enTodo.ahora - enTodo.antes) < 0.02f && enTodoBajando.vale && std::abs (enTodoBajando.ahora - enTodoBajando.antes) < 0.02f,
                texto (enTodo) + U (" · bajando 30 dB: ") + texto (enTodoBajando));
        // …y ahí el cero del GIRO es el bajo como entra: a la par, el medidor no pide giro; dado vuelta, pide media vuelta
        const auto alRevesT = medir (k, b, -1.0f, 0.0f, 0.1f, true);
        const auto arregladoT = medir (k, b, -1.0f, alRevesT.conviene, 0.1f, true);
        prueba (U ("…ahí el cero del GIRO es el bajo como entra: a la par no pide giro; dado vuelta pide media vuelta, y con ese GIRO suman lo que dijo"),
                std::abs (enTodo.conviene) < 12.0f && alRevesT.vale && alRevesT.ahora < -15.0f && std::abs (std::abs (alRevesT.conviene) - 180.0f) < 12.0f
                    && arregladoT.vale && std::abs (arregladoT.ahora - alRevesT.mejor) < 0.2f && arregladoT.ahora > 2.5f,
                U ("a la par: ") + texto (enTodo) + U (" · dado vuelta: ") + texto (alRevesT) + U (" · con ese GIRO: ") + texto (arregladoT));
    }
    const auto repuesto = medir (k, b, 1.0f, igual.conviene, 0.1f);
    prueba (U ("…y con el GIRO que dice el medidor, suman lo que el medidor dijo"), repuesto.vale && std::abs (repuesto.ahora - igual.mejor) < 0.2f, texto (repuesto));
    const auto alReves = medir (k, b, -1.0f, 0.0f, 0.1f);
    prueba (U ("el bajo dado vuelta: como entran se restan, y el giro que conviene es el de antes más media vuelta"),
            alReves.vale && alReves.antes < -15.0f && alReves.mejor > 2.6f && std::abs (vueltaG (alReves.conviene - igual.conviene - 180.0f)) < 5.0f, texto (alReves));
    const auto arreglado = medir (k, b, -1.0f, alReves.conviene, 0.1f);
    prueba (U ("…y poniendo ese GIRO pasan a sumar (y «antes» sigue diciendo que se restaban)"), arreglado.vale && arreglado.ahora > 2.5f && arreglado.antes < -15.0f, texto (arreglado));
    const auto cuarto = medir (k, b, 1.0f, vueltaG (igual.conviene + 90.0f), 0.1f);
    prueba (U ("a un cuarto de vuelta de ese giro quedan en el medio (0 dB): ni suman ni se restan"), cuarto.vale && std::abs (cuarto.ahora) < 0.5f, texto (cuarto));
    // el tema de muestra (lo que se ve en la app)
    static const char* const bajos[] { "RODANTE", "NOTAS LARGAS", "AL REVÉS" };
    for (int c = 0; c < 3; ++c)
    {
        const auto m30 = medir (demo.bombo, demo.bajo[(size_t) c], 1.0f, 0.0f, 30.0f);
        const auto m0 = medir (demo.bombo, demo.bajo[(size_t) c], 1.0f, 0.0f, 0.1f);
        dato (U ("tema de muestra, bajo ") + U (bajos[c]) + U (" · bajando 30 dB: ") + (m30.vale ? texto (m30) : U ("sin medir")));
        dato (U ("                                  · casi sin bajar: ") + (m0.vale ? texto (m0) : U ("sin medir")));
    }
    {
        Vec invertido = demo.bombo;
        const auto m = medir (demo.bombo, invertido, -1.0f, 180.0f, 0.1f);
        dato (U ("un «bajo» que es el mismo bombo dado vuelta (barre de 180 a 50 Hz), con el GIRO en 180: ") + (m.vale ? texto (m) : U ("sin medir")));
    }
}

void probarGuardar (double fs, const skzb::Demo& demo)
{
    titulo ("Guardar y abrir el proyecto");
    auto configurar = [] (Procesador& q)
    {
        q.e.canal = 3; q.e.llega = Procesador::LLEGA_LATERAL; q.e.ritmo = 6; q.e.ritmoTipo = 1; q.e.dispara = skzb::DISPARA_BOMBO; q.e.forma = 12; q.e.grilla = 16;
        q.e.fase = 0.3f; q.e.swing = 0.4f; q.e.pwm = -0.5f; q.e.suave = 0.6f;
        q.e.todo = false; q.e.manual = true; q.e.propia = true; q.e.iman = false; q.e.corte = 110.0f; q.e.umbral = 0.4f;
        q.e.puntos = { { 0.0f, 0.1f, -0.4f, 'c' }, { 0.3f, 0.9f, 0.33f, 's' }, { 0.3f, 0.2f, 0.0f, 'e' }, { 0.8f, 0.7f, 0.2f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } };
        Procesador::mover (*q.pBaja, 12.3f); Procesador::mover (*q.pGiro, -77.0f); Procesador::mover (*q.pCorrer, 4.2f);
    };
    Cabezal c1, c2;
    auto a = nuevo (fs, 512, c1, configurar);
    juce::MemoryBlock estado;
    a->getStateInformation (estado);
    auto b = nuevo (fs, 512, c2);
    b->setStateInformation (estado.getData(), (int) estado.getSize());
    const auto& x = a->e;
    const auto& y = b->e;
    const bool igual = x.rol == y.rol && x.canal == y.canal && x.llega == y.llega && x.ritmo == y.ritmo && x.ritmoTipo == y.ritmoTipo && x.dispara == y.dispara && x.forma == y.forma && x.grilla == y.grilla
                    && std::abs (x.fase - y.fase) < 1.0e-4f && std::abs (x.swing - y.swing) < 1.0e-4f && std::abs (x.pwm - y.pwm) < 1.0e-4f && std::abs (x.suave - y.suave) < 1.0e-4f && y.ritmo == 6 && y.forma == 12
                    && x.todo == y.todo && x.manual == y.manual && x.propia == y.propia && x.iman == y.iman && std::abs (x.corte - y.corte) < 0.01f && std::abs (x.umbral - y.umbral) < 1.0e-4f
                    && x.puntos.size() == y.puntos.size() && std::abs (a->pBaja->get() - b->pBaja->get()) < 0.01f && std::abs (a->pGiro->get() - b->pGiro->get()) < 0.01f
                    && std::abs (a->pCorrer->get() - b->pCorrer->get()) < 0.01f && a->getLatencySamples() == b->getLatencySamples();
    prueba (U ("todo vuelve como estaba (papel, canal, forma dibujada, ritmo con tresillo, disparo, fase, swing, largo, suave, corte, umbral, giro, corrimiento…)"), igual, juce::String ((int) estado.getSize()) + " bytes");
    {
        Cabezal c6, c7;
        auto t = nuevo (fs, 512, c6, [] (Procesador& q) { q.e.dispara = skzb::DISPARA_TEMPO; q.e.manual = true; q.e.forma = 9; q.e.puntos = skzb::formasDeFabrica()[9].p; q.e.swing = 0.25f; });
        juce::MemoryBlock m;
        t->getStateInformation (m);
        auto u = nuevo (fs, 512, c7);
        u->setStateInformation (m.getData(), (int) m.getSize());
        prueba (U ("un proyecto guardado a TEMPO vuelve a TEMPO y sin demora"), u->e.dispara == skzb::DISPARA_TEMPO && u->e.manual && u->e.forma == 9 && u->e.puntos == skzb::formasDeFabrica()[9].p
                    && std::abs (u->e.swing - 0.25f) < 1.0e-4f && u->getLatencySamples() == 0);
    }
    {   // 0.3.1: el modo no viaja en el proyecto ni en los ajustes guardados. Un SKZ BINARY recién puesto arranca siempre en SENCILLO.
        Cabezal c8, c9;
        auto t = nuevo (fs, 512, c8, [] (Procesador& q) { q.ajustes.setProperty ("avanzado", true, nullptr); });
        juce::MemoryBlock m;
        t->getStateInformation (m);
        t->guardarGlobal();   // (va a la carpeta de prueba: SKZ_BINARY_CARPETA)
        auto u = nuevo (fs, 512, c9);
        const bool alNacer = ! (bool) u->ajustes.getProperty ("avanzado");
        u->setStateInformation (m.getData(), (int) m.getSize());
        prueba (U ("arranca siempre en SENCILLO: el modo no viene de los ajustes guardados ni del proyecto"),
                alNacer && ! (bool) u->ajustes.getProperty ("avanzado") && (bool) t->ajustes.getProperty ("avanzado"));
    }
    Entrada e;
    e.izq = &demo.bajo[0];
    e.lateral = &demo.bombo;
    const int total = (int) (4.0 * fs);
    const auto sa = correr (*a, c1, total, B512, e), sb = correr (*b, c2, total, B512, e);
    const double dif = difMax (sa.l, sb.l, 0, 0, total);
    prueba (U ("y suena igual que antes de guardar"), dif < 1.0e-5, "diferencia " + num (dif, 9));
    {
        Cabezal c3;
        auto viejo = nuevo (fs, 512, c3);
        const char basura[] = "esto no es un proyecto de SKZ BINARY";
        viejo->setStateInformation (basura, (int) sizeof (basura));
        prueba (U ("un estado que no es suyo no lo rompe: queda como de fábrica"), viejo->e.forma == 0 && ! viejo->e.manual && std::abs (viejo->pBaja->get() - 30.0f) < 0.01f);
    }
    {
        Cabezal c4, c5;
        auto emisor = nuevo (fs, 512, c4, [] (Procesador& q) { q.e.rol = Procesador::ROL_BOMBO; q.e.canal = 5; });
        juce::MemoryBlock m;
        emisor->getStateInformation (m);
        auto otro = nuevo (fs, 512, c5);
        otro->setStateInformation (m.getData(), (int) m.getSize());
        auto* canal = otro->canalActual();
        prueba (U ("un emisor guardado vuelve como emisor, en su canal"), otro->e.rol == Procesador::ROL_BOMBO && otro->e.canal == 5 && canal != nullptr && canal->emisores.load() == 2
                    && otro->getLatencySamples() == otro->motor.margen() + otro->retardoDelEmisor());
    }
}

void probarSinClics (double fs)
{
    titulo ("Sin clics al mover cosas con el tema sonando");
    const int total = (int) (4.0 * fs);
    Vec seno ((size_t) juce::roundToInt (fs));
    for (size_t i = 0; i < seno.size(); ++i) seno[i] = (float) (0.5 * std::sin (2.0 * PI * 50.0 * (double) i / fs));
    const double pasoSeno = 0.5 * 2.0 * PI * 50.0 / fs;   // lo que cambia el seno solo, de una muestra a la otra
    auto pasada = [&] (const Entrada& e, const std::function<void (Procesador&)>& antes, const std::function<void (Procesador&, int, bool&)>& durante)
    {
        Cabezal cab;
        auto p = nuevo (fs, 256, cab, antes);
        Salida s;
        juce::int64 pos = 0;
        int k = 0;
        while (pos < total)
        {
            bool apagado = false;
            durante (*p, k, apagado);
            tramo (*p, cab, pos, 256, e, s, apagado);
            pos += 256;
            ++k;
        }
        return s;
    };
    Entrada fijo;
    fijo.fijo = 1.0f;
    Entrada nota;
    nota.izq = &seno;
    const auto tempo = [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.dispara = skzb::DISPARA_TEMPO; };
    {
        const auto s = pasada (fijo, tempo, [] (Procesador& q, int k, bool&) { if (k % 40 == 20) Procesador::mover (*q.pBaja, (k / 40) % 2 == 0 ? 0.0f : 36.0f); });
        const double m = saltoMax (s.l, (int) (0.5 * fs), total);
        prueba (U ("«cuánto baja» de golpe entre 0 y 36 dB"), m < 0.012, U ("el salto más grande: ") + num (m, 4));
    }
    {
        const auto s = pasada (fijo, tempo, [] (Procesador&, int k, bool& apagado) { apagado = (k / 30) % 2 == 1; });
        const double m = saltoMax (s.l, (int) (0.5 * fs), total);
        prueba (U ("prender y apagar el plugin desde el DAW"), m < 0.012, U ("el salto más grande: ") + num (m, 4));
    }
    {
        const auto s = pasada (nota, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pBaja, 0.1f); },
                               [] (Procesador& q, int k, bool&) { if (k % 40 == 20) Procesador::mover (*q.pGiro, (float) (((k / 40) * 97) % 360 - 180)); });
        const double m = saltoMax (s.l, (int) (0.5 * fs), total);
        prueba (U ("el GIRO de golpe a cualquier lado, con una nota sonando"), m < 2.2 * pasoSeno, U ("el salto más grande: ") + num (m, 4) + " (la nota sola: " + num (pasoSeno, 4) + ")");
    }
    {
        const auto s = pasada (nota, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pBaja, 0.1f); },
                               [] (Procesador& q, int k, bool&) { if (k % 40 == 20) Procesador::mover (*q.pCorrer, (float) (((k / 40) * 7) % 21 - 10)); });
        const double m = saltoMax (s.l, (int) (0.5 * fs), total);
        prueba (U ("CORRER EL BAJO de golpe"), m < 2.2 * pasoSeno, U ("el salto más grande: ") + num (m, 4) + " (la nota sola: " + num (pasoSeno, 4) + ")");
    }
    {
        // la forma, el ritmo y el disparo, de a uno y todos juntos, en cualquier momento del ciclo (los bloques de 256 no caen en el tiempo)
        const double tope = 0.0125 * 48000.0 / fs;   // la rampa más empinada (0,0065) más la del arreglo de 8 ms (0,0041), con un resto
        // (el cambio de disparo entre TEMPO y lo demás mueve la latencia: el sonido se cierra y se abre en 5 ms, sin escalón)
        struct Cambio { const char* nombre; int que; };
        for (const Cambio c : { Cambio { "cambiar de FORMA", 1 }, Cambio { "cambiar de RITMO", 2 }, Cambio { "cambiar el DISPARA (tempo, MIDI, bombo)", 4 },
                                Cambio { "pasar de PRESET a MANUAL y volver", 8 }, Cambio { "todo eso junto", 15 } })
        {
            const auto s = pasada (fijo, tempo, [c] (Procesador& q, int k, bool&)
            {
                if (k % 23 != 11) return;
                const int v = k / 23;
                if (c.que & 1) q.e.forma = v % skzb::N_FORMAS;
                if (c.que & 2) q.e.ritmo = (v * 5) % skzb::N_RITMOS;
                if (c.que & 4) q.e.dispara = v % 3 == 0 ? skzb::DISPARA_TEMPO : (v % 3 == 1 ? skzb::DISPARA_MIDI : skzb::DISPARA_BOMBO);
                if (c.que & 8)
                {
                    q.e.manual = v % 2 == 1; q.e.propia = q.e.manual;
                    q.e.puntos = { { 0.0f, 1.0f, 0.0f, 'e' }, { 0.3f, 0.0f, 0.0f, 'c' }, { 0.3f, 0.8f, 0.0f, 'e' }, { 0.7f, 0.1f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } };
                }
                q.aplicar (false);
            });
            const double m = saltoMax (s.l, (int) (0.5 * fs), total);
            if (m >= tope)   // dónde está el salto y qué se había cambiado
            {
                int donde = 1;
                double mayor = 0.0;
                for (int i = (int) (0.5 * fs) + 1; i < total; ++i)
                    if (const double d = std::abs ((double) s.l[(size_t) i] - (double) s.l[(size_t) i - 1]); d > mayor) { mayor = d; donde = i; }
                const int k = donde / 256, v = k % 23 >= 11 ? k / 23 : k / 23 - 1;
                juce::String cerca;
                for (int i = donde - 4; i <= donde + 4; ++i) cerca << num ((double) s.l[(size_t) std::clamp (i, 0, total - 1)], 4) << " ";
                dato (U ("el salto está a los ") + num ((double) donde / fs, 4) + U (" s, bloque ") + juce::String (k) + U (" (a ") + juce::String ((k - 11) % 23) + U (" bloques del cambio número ") + juce::String (v)
                          + U (": forma ") + juce::String (v % skzb::N_FORMAS) + U (", ritmo ") + juce::String ((v * 5) % skzb::N_RITMOS) + U (", disparo ") + juce::String (v % 3) + U (", dibujada ") + juce::String (v % 2)
                          + U (") · muestra ") + juce::String (donde % 256) + U (" del bloque · valores: ") + cerca);
            }
            prueba (U (c.nombre) + U (" con el tema sonando"), m < tope, U ("el salto más grande: ") + num (m, 4));
        }
    }
    {
        const auto s = pasada (nota, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.dispara = skzb::DISPARA_TEMPO; Procesador::mover (*q.pBaja, 12.0f); },
                               [] (Procesador& q, int k, bool&)
        {
            if (k % 23 != 11) return;
            const int v = k / 23;
            q.e.todo = v % 2 == 1; q.e.corte = 60.0f + (float) (v % 5) * 60.0f;
            q.aplicar (false);
        });
        bool finito = true;
        for (float v : s.l) if (! std::isfinite (v) || std::abs (v) > 1.5f) finito = false;
        const double m = saltoMax (s.l, (int) (0.5 * fs), total);
        prueba (U ("mover el CORTE de punta a punta y prender y apagar «todo el bajo», con una nota sonando"), finito && m < 3.0 * pasoSeno,
                U ("el salto más grande: ") + num (m, 4) + " (la nota sola: " + num (pasoSeno, 4) + ")");
    }
}

void probarMonoYOtras (const juce::File& carpeta)
{
    titulo ("En mono, y con otras frecuencias de muestreo");
    juce::ignoreUnused (carpeta);
    {
        const double fs = 48000.0;
        skzb::Demo demo;
        demo.hacer (fs);
        auto p = std::make_unique<Procesador>();
        Cabezal cab;
        p->setPlayHead (&cab);
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (juce::AudioChannelSet::mono());
        l.inputBuses.add (juce::AudioChannelSet::mono());
        l.outputBuses.add (juce::AudioChannelSet::mono());
        const bool acepta = p->setBusesLayout (l);
        p->e.llega = Procesador::LLEGA_LATERAL;
        p->e.dispara = skzb::DISPARA_BOMBO;
        p->e.manual = false;
        p->aplicar (false);
        p->setRateAndBufferSizeDetails (fs, 512);
        p->prepareToPlay (fs, 512);
        Entrada e;
        e.fijo = 1.0f;
        e.lateral = &demo.bombo;
        const auto s = correr (*p, cab, demo.largo, B512, e);
        float minimo = 1.0f;
        for (int i = (int) fs; i < demo.largo; ++i) minimo = std::min (minimo, s.l[(size_t) i]);
        prueba (U ("una pista mono con el bombo en mono por la entrada lateral: bombea igual"), acepta && p->motor.nRegistro.load() == 17 && std::abs (minimo - (float) pisoDe (30.0)) < 0.004f,
                juce::String (p->motor.nRegistro.load()) + U (" golpes · baja hasta ") + num (20.0 * std::log10 (std::max (1.0e-6f, minimo)), 1) + " dB");
        juce::AudioProcessor::BusesLayout sinLateral;
        sinLateral.inputBuses.add (juce::AudioChannelSet::stereo());
        sinLateral.inputBuses.add (juce::AudioChannelSet::disabled());
        sinLateral.outputBuses.add (juce::AudioChannelSet::stereo());
        auto q = std::make_unique<Procesador>();
        prueba (U ("acepta que el DAW le apague la entrada lateral"), q->checkBusesLayoutSupported (sinLateral));
    }
    for (double fs : { 44100.0, 88200.0, 96000.0 })
    {
        skzb::Demo demo;
        demo.hacer (fs);
        probarFormas (fs, demo, false);
    }
}

void probarGasto (double fs, const skzb::Demo& demo)
{
    titulo ("Lo que gasta de procesador");
    const int total = (int) (30.0 * fs);
    Entrada e;
    e.izq = &demo.bajo[0];
    e.der = &demo.bajo[1];
    e.lateral = &demo.bombo;
    auto medir = [&] (int copias, bool manual, float giro)
    {
        std::vector<std::unique_ptr<Procesador>> ps;
        std::vector<std::unique_ptr<Cabezal>> cs;
        for (int i = 0; i < copias; ++i)
        {
            cs.push_back (std::make_unique<Cabezal>());
            ps.push_back (nuevo (fs, 512, *cs.back(), [manual, giro] (Procesador& q)
            {
                q.e.llega = Procesador::LLEGA_LATERAL; q.e.manual = manual; q.e.propia = manual;
                Procesador::mover (*q.pGiro, giro);
            }));
        }
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        Salida s;
        for (juce::int64 pos = 0; pos < total; pos += 512)
        {
            for (int i = 0; i < copias; ++i)
            {
                s.l.clear();
                s.r.clear();
                tramo (*ps[(size_t) i], *cs[(size_t) i], pos, 512, e, s);
            }
        }
        return (juce::Time::getMillisecondCounterHiRes() - t0) / (1000.0 * (double) total / fs) * 100.0;
    };
    // Tres vueltas y vale la más limpia: lo que otros programas le sacan al procesador solo puede sumar (16/12: 12.21 con la PC ocupada, 11.2 a 11.7 tranquila)
    auto limpia = [&] (int copias, bool manual, float giro) { double v = medir (copias, manual, giro); for (int i = 0; i < 2; ++i) v = std::min (v, medir (copias, manual, giro)); return v; };
    const double una = limpia (1, false, 0.0f), girada = limpia (1, true, 60.0f), ocho = limpia (8, true, 60.0f);
    prueba (U ("una copia gasta menos del 2 % de un núcleo"), una < 2.0 && girada < 2.0, U ("bombeando: ") + num (una, 2) + U (" % · en MANUAL y girando: ") + num (girada, 2) + " %");
    prueba (U ("ocho copias gastan menos del 12 % de un núcleo"), ocho < 12.0, num (ocho, 2) + " %");
    e.lateral = nullptr;   // como recién puesto: a TEMPO y sin bombo (ahí el medidor no corre)
    const double solaF = limpia (1, false, 0.0f), ochoF = limpia (8, false, 0.0f);
    dato (U ("sin bombo (como recién puesto, a TEMPO): una copia gasta ") + num (solaF, 2) + U (" % · ocho, ") + num (ochoF, 2) + " %");
}

// ───────────────────────────────────────── el .vst3 armado, como lo carga un DAW ─────────────────────────────────────────
#if JUCE_PLUGINHOST_VST3
// El estado «crudo» del plugin (el que da Procesador::getStateInformation) metido adentro del sobre que usa un DAW para un VST3.
bool ponerEstado (juce::AudioPluginInstance& inst, const juce::MemoryBlock& crudo)
{
    juce::MemoryBlock actual;
    inst.getStateInformation (actual);
    auto xml = juce::AudioProcessor::getXmlFromBinary (actual.getData(), (int) actual.getSize());
    if (xml == nullptr) return false;
    auto* comp = xml->getChildByName ("IComponent");
    if (comp == nullptr) return false;
    comp->deleteAllChildElements();
    comp->addTextElement (crudo.toBase64Encoding());
    juce::MemoryBlock nuevoEstado;
    juce::AudioProcessor::copyXmlToBinary (*xml, nuevoEstado);
    inst.setStateInformation (nuevoEstado.getData(), (int) nuevoEstado.getSize());
    return true;
}

void probarVst3 (const juce::File& archivo, double fs, const skzb::Demo& demo)
{
    titulo ("El .vst3 armado, cargado como lo carga un DAW");
    juce::VST3PluginFormat formato;
    juce::OwnedArray<juce::PluginDescription> tipos;
    formato.findAllTypesForFile (tipos, archivo.getFullPathName());
    prueba (U ("el archivo se deja leer y trae un solo plugin"), tipos.size() == 1, archivo.getFullPathName());
    if (tipos.isEmpty()) return;
    const auto d = *tipos[0];
    prueba (U ("en el DAW aparece como SKZ BINARY, de SKZ MACHINES, como efecto"), d.name == "SKZ BINARY" && d.manufacturerName == "SKZ MACHINES" && ! d.isInstrument,
            d.name + " / " + d.manufacturerName + " / " + d.version + " / " + d.category);
    prueba (U ("la versión que muestra es la de este armado"), d.version == SKZ_VERSION, d.version);
    juce::String error;
    auto crear = [&] () -> std::unique_ptr<juce::AudioPluginInstance>
    {
        auto p = formato.createInstanceFromDescription (d, fs, 512, error);
        if (p != nullptr) p->enableAllBuses();
        return p;
    };
    auto alistar = [&] (juce::AudioPluginInstance& p, Cabezal& cab)
    {
        cab.fs = fs;
        p.setPlayHead (&cab);
        p.setRateAndBufferSizeDetails (fs, 512);
        p.prepareToPlay (fs, 512);
    };
    auto bajoV = crear();
    prueba (U ("se abre"), bajoV != nullptr, error);
    if (bajoV == nullptr) return;
    prueba (U ("tiene entrada, salida y entrada lateral en estéreo, y recibe MIDI"), bajoV->getBusCount (true) == 2 && bajoV->getBusCount (false) == 1 && bajoV->getTotalNumInputChannels() == 4
                                                                                   && bajoV->getTotalNumOutputChannels() == 2 && bajoV->acceptsMidi(),
            juce::String (bajoV->getTotalNumInputChannels()) + " canales de entrada, " + juce::String (bajoV->getTotalNumOutputChannels()) + " de salida");
    {
        juce::StringArray nombres;
        for (auto* par : bajoV->getParameters())   // (las «MIDI CC» son de JUCE, para que el plugin reciba los controles MIDI: los DAW no las muestran)
            if (! par->getName (40).startsWith ("MIDI CC")) nombres.add (par->getName (40));
        prueba (U ("le muestra al DAW tres cosas para automatizar: cuánto baja, giro y correr"), nombres.contains (U ("Cuánto baja")) && nombres.contains ("Giro") && nombres.contains ("Correr el bajo"),
                nombres.joinIntoString (", "));
    }
    const int M = juce::roundToInt (0.010 * fs), total = demo.largo;

    // 1) con la entrada lateral: lo mismo que el procesador directo
    Cabezal cDir, cV;
    auto directo = nuevo (fs, 512, cDir, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.forma = 2; Procesador::mover (*q.pGiro, 25.0f); });
    juce::MemoryBlock estado;
    directo->getStateInformation (estado);
    const bool puesto = ponerEstado (*bajoV, estado);
    alistar (*bajoV, cV);
    prueba (U ("abre un proyecto guardado y declara la latencia que corresponde (10 ms con la entrada lateral)"), puesto && bajoV->getLatencySamples() == M, juce::String (bajoV->getLatencySamples()) + " muestras");
    Entrada e;
    e.izq = &demo.bajo[0];
    e.der = &demo.bajo[1];
    e.lateral = &demo.bombo;
    const auto sDir = correr (*directo, cDir, total, B512, e), sV = correr (*bajoV, cV, total, B512, e);
    const double dif = std::max (difMax (sV.l, sDir.l, 0, 0, total), difMax (sV.r, sDir.r, 0, 0, total));
    prueba (U ("con el bombo por la entrada lateral suena idéntico al procesador probado arriba"), dif < 1.0e-6, "diferencia " + num (dif, 9));
    {
        juce::MemoryBlock ida;
        bajoV->getStateInformation (ida);
        auto otro = crear();
        if (otro != nullptr)
        {
            Cabezal c2;
            otro->setStateInformation (ida.getData(), (int) ida.getSize());
            alistar (*otro, c2);
            const auto s2 = correr (*otro, c2, (int) (3.0 * fs), B512, e);
            const double d2 = difMax (s2.l, sDir.l, 0, 0, (int) (3.0 * fs));
            prueba (U ("guardado y abierto por el camino del DAW, vuelve igual"), d2 < 1.0e-6 && otro->getLatencySamples() == M, "diferencia " + num (d2, 9));
        }
    }

    // 2) el emisor entre dos copias del .vst3
    auto bomboV = crear();
    auto bajo2 = crear();
    if (bomboV == nullptr || bajo2 == nullptr) { prueba (U ("se abren dos copias más"), false, error); return; }
    Cabezal cA, cB, cRef;
    auto paraBombo = nuevo (fs, 512, cA, [] (Procesador& q) { q.e.rol = Procesador::ROL_BOMBO; q.e.canal = 4; });
    auto paraBajo = nuevo (fs, 512, cB, [] (Procesador& q) { q.e.canal = 4; q.e.forma = 2; Procesador::mover (*q.pGiro, 25.0f); });
    juce::MemoryBlock eBombo, eBajo;
    paraBombo->getStateInformation (eBombo);
    paraBajo->getStateInformation (eBajo);
    paraBombo.reset();   // estas dos copias directas solo eran para escribir los estados: se van, así no cuentan en el canal
    paraBajo.reset();
    Cabezal cE, cR;
    ponerEstado (*bomboV, eBombo);
    ponerEstado (*bajo2, eBajo);
    alistar (*bomboV, cE);
    alistar (*bajo2, cR);
    const int D = bajo2->getLatencySamples() - M;
    prueba (U ("las dos copias (bombo y bajo) declaran la misma latencia"), bomboV->getLatencySamples() == bajo2->getLatencySamples() && D == 2048,
            juce::String (bajo2->getLatencySamples()) + " muestras = " + num (1000.0 * bajo2->getLatencySamples() / fs, 1) + " ms");
    Entrada eE, eR;
    eE.izq = &demo.bombo;
    eR.izq = &demo.bajo[0];
    eR.der = &demo.bajo[1];
    Salida sE, sR;
    juce::Random azar (77);
    for (juce::int64 pos = 0; pos < total;)
    {
        const int n = (int) std::min<juce::int64> (1 + azar.nextInt (512), total - pos);
        if (azar.nextBool()) { tramo (*bomboV, cE, pos, n, eE, sE); tramo (*bajo2, cR, pos, n, eR, sR); }
        else { tramo (*bajo2, cR, pos, n, eR, sR); tramo (*bomboV, cE, pos, n, eE, sE); }
        pos += n;
    }
    const double difE = std::max (difMax (sR.l, sDir.l, D, 0, total - D), difMax (sR.r, sDir.r, D, 0, total - D));
    if (difE >= 1.0e-6)   // dónde está la diferencia
        for (int i = 0; i < total - D; ++i)
            if (std::abs (sR.l[(size_t) (i + D)] - sDir.l[(size_t) i]) >= 1.0e-6) { dato (U ("la primera diferencia está a los ") + num ((double) i / fs, 4) + " s"); break; }
    double difK = 0.0;
    for (int i = M + D; i < total; ++i) difK = std::max (difK, (double) std::abs (sE.l[(size_t) i] - demo.bombo[(size_t) (i - M - D)]));
    prueba (U ("el emisor entre dos copias del .vst3 (bloques cambiantes, cualquiera primero): idéntico a rutearlo"), difE < 1.0e-6, "diferencia " + num (difE, 9));
    prueba (U ("y el bombo sale de su pista sin tocar, esa misma latencia después"), difK == 0.0, "diferencia " + num (difK, 9));
    bomboV->releaseResources();
    bajo2->releaseResources();
    bajoV->releaseResources();
}
#endif

// ───────────────────────── medir con sonidos de verdad (--medir <carpeta>) ─────────────────────────
// Cada carpeta (o subcarpeta) es un caso: un WAV con «bombo», «kick» o «bateria» en el nombre y los demás WAV son las pistas
// a las que se les pone el plugin. Dice cuántos golpes encuentra (también con el bombo bajito y con cola larga y apretado) y
// cuánto baja de verdad cada pista en el golpe, con SOLO GRAVES y con TODO.
struct Wav { Vec l, r; double fs = 0.0; };

bool leerWav (const juce::File& f, Wav& w)
{
    juce::MemoryBlock m;
    if (! f.loadFileAsData (m) || m.getSize() < 44) return false;
    const auto* d = static_cast<const unsigned char*> (m.getData());
    const size_t N = m.getSize();
    auto u16 = [d] (size_t p) { return (int) ((unsigned) d[p] | ((unsigned) d[p + 1] << 8)); };
    auto u32 = [d] (size_t p) { return (juce::uint32) d[p] | ((juce::uint32) d[p + 1] << 8) | ((juce::uint32) d[p + 2] << 16) | ((juce::uint32) d[p + 3] << 24); };
    if (std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "WAVE", 4) != 0) return false;
    int formato = 0, canales = 0, bits = 0;
    size_t p = 12;
    while (p + 8 <= N)
    {
        const size_t largo = (size_t) u32 (p + 4), cuerpo = p + 8;
        if (std::memcmp (d + p, "fmt ", 4) == 0 && cuerpo + 16 <= N)
        {
            formato = u16 (cuerpo); canales = u16 (cuerpo + 2); w.fs = (double) u32 (cuerpo + 4); bits = u16 (cuerpo + 14);
            if (formato == 0xFFFE && cuerpo + 26 <= N) formato = u16 (cuerpo + 24);
        }
        else if (std::memcmp (d + p, "data", 4) == 0)
        {
            if (canales < 1 || (bits != 16 && bits != 24 && bits != 32)) return false;
            const size_t bytes = (size_t) bits / 8, cuadro = bytes * (size_t) canales, n = std::min (largo, N - cuerpo) / cuadro;
            w.l.assign (n, 0.0f);
            w.r.assign (n, 0.0f);
            for (size_t i = 0; i < n; ++i)
                for (int c = 0; c < std::min (canales, 2); ++c)
                {
                    const size_t q = cuerpo + i * cuadro + (size_t) c * bytes;
                    float v = 0.0f;
                    if (bits == 16) v = (float) (short) u16 (q) / 32768.0f;
                    else if (bits == 24) v = (float) ((int) (((juce::uint32) d[q] << 8) | ((juce::uint32) d[q + 1] << 16) | ((juce::uint32) d[q + 2] << 24)) >> 8) / 8388608.0f;
                    else if (formato == 3) std::memcpy (&v, d + q, 4);
                    else v = (float) ((double) (int) u32 (q) / 2147483648.0);
                    (c == 0 ? w.l : w.r)[i] = v;
                }
            if (canales == 1) w.r = w.l;
            return w.fs > 0.0 && n > 0;
        }
        p = cuerpo + largo + (largo & 1);
    }
    return false;
}

struct Bicuad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
    double paso (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
Vec filtrar (const Vec& x, double fs, double f, bool altos)   // cuarto orden: dos pasadas de segundo orden
{
    const double w = 2.0 * PI * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678), a0 = 1.0 + al;
    Bicuad a;
    if (altos) { a.b0 = (1.0 + c) / 2.0 / a0; a.b1 = -(1.0 + c) / a0; a.b2 = a.b0; }
    else { a.b0 = (1.0 - c) / 2.0 / a0; a.b1 = (1.0 - c) / a0; a.b2 = a.b0; }
    a.a1 = -2.0 * c / a0;
    a.a2 = (1.0 - al) / a0;
    Bicuad b = a;
    Vec y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = (float) b.paso (a.paso ((double) x[i]));
    return y;
}

// dónde están los golpes, contados aparte y de otra manera: el pico de cada 5 ms que es el más alto de sus 120 ms de cada lado
std::vector<juce::int64> golpesAparte (const Vec& k, double fs, int total)
{
    const int salto = juce::roundToInt (0.005 * fs), n = total / salto;
    std::vector<double> e ((size_t) n, 0.0);
    double tope = 0.0;
    for (int h = 0; h < n; ++h)
    {
        for (int i = 0; i < salto; ++i) e[(size_t) h] = std::max (e[(size_t) h], (double) std::abs (k[(size_t) (h * salto + i)]));
        tope = std::max (tope, e[(size_t) h]);
    }
    std::vector<juce::int64> t;
    for (int h = 0; h < n; ++h)
    {
        if (e[(size_t) h] < 0.3 * tope) continue;
        bool mayor = true;
        for (int j = std::max (0, h - 24); j <= std::min (n - 1, h + 24) && mayor; ++j)
            if (e[(size_t) j] > e[(size_t) h] || (e[(size_t) j] == e[(size_t) h] && j < h)) mayor = false;
        if (mayor) t.push_back ((juce::int64) h * salto);
    }
    return t;
}

// el mismo bombo con una cola larga en los graves (seis ecos que se realimentan), al mismo volumen que el bombo, y todo apretado:
// lo que en techno se llama rumble, puesto en la misma pista
Vec conCola (const Vec& k, double fs)
{
    Vec cola (k.size(), 0.0f);
    for (const double ms : { 29.7, 37.1, 41.1, 43.7, 53.3, 61.7 })
    {
        const int D = juce::roundToInt (ms * 0.001 * fs);
        Vec linea ((size_t) D, 0.0f);
        int w = 0;
        for (size_t i = 0; i < k.size(); ++i)
        {
            const float sale = linea[(size_t) w];
            linea[(size_t) w] = k[i] + 0.88f * sale;
            w = (w + 1) % D;
            cola[i] += sale;
        }
    }
    cola = filtrar (cola, fs, 110.0, false);
    double ek = 0.0, ec = 0.0;
    for (size_t i = 0; i < k.size(); ++i) { ek += (double) k[i] * (double) k[i]; ec += (double) cola[i] * (double) cola[i]; }
    const double g = ec > 0.0 ? std::sqrt (ek / ec) : 0.0;
    Vec y (k.size());
    for (size_t i = 0; i < k.size(); ++i) y[i] = (float) (0.9 * std::tanh (2.5 * ((double) k[i] + g * (double) cola[i])));
    return y;
}

void contarGolpes (const char* nombre, const Vec& bombo, double fs, int total, const std::vector<juce::int64>& ref)
{
    Cabezal cab;
    auto p = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; });
    Entrada e;
    e.fijo = 0.5f;
    e.lateral = &bombo;
    // el plugin recuerda los últimos 64 golpes: se los va juntando cada 170 ms para no perder ninguno
    std::set<juce::int64> junta;
    Salida s;
    for (juce::int64 pos = 0; pos < total; pos += 512)
    {
        tramo (*p, cab, pos, (int) std::min<juce::int64> (512, total - pos), e, s);
        if ((pos / 512) % 16 == 15 || pos + 512 >= total)
        {
            for (auto g : golpesVistos (*p)) junta.insert (g);
            s.l.clear();
            s.r.clear();
        }
    }
    const std::vector<juce::int64> t (junta.begin(), junta.end());
    const double cerca = 0.03 * fs;
    int encontrados = 0, deMas = 0;
    juce::StringArray faltan, sobran;
    for (auto r : ref)
    {
        if (std::any_of (t.begin(), t.end(), [&] (juce::int64 d) { return std::abs ((double) (d - r)) <= cerca; })) ++encontrados;
        else if (faltan.size() < 6) faltan.add (num ((double) r / fs, 2));
    }
    for (auto d : t)
        if (! std::any_of (ref.begin(), ref.end(), [&] (juce::int64 r) { return std::abs ((double) (d - r)) <= cerca; }))
        {
            ++deMas;
            if (sobran.size() < 6) sobran.add (num ((double) d / fs, 2));
        }
    dato (U ("  el bombo ") + U (nombre) + U (": encuentra ") + juce::String (encontrados) + " de " + juce::String ((int) ref.size())
          + (deMas > 0 ? U (" y ") + juce::String (deMas) + U (" de más") : juce::String())
          + (faltan.isEmpty() ? juce::String() : U (" · no vio los de ") + faltan.joinIntoString (", ") + " s")
          + (sobran.isEmpty() ? juce::String() : U (" · de más en ") + sobran.joinIntoString (", ") + " s"));
}

struct Baja { double todo = 0.0, arriba = 0.0; int golpes = 0; };
Baja cuantoBaja (const Wav& pista, const Vec& bombo, double fs, int total, int modo)   // modo: −1 como viene de fábrica · 0 GRAVES · 1 TODO
{
    Cabezal cab;
    auto p = nuevo (fs, 512, cab, [modo] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; if (modo >= 0) q.e.todo = modo == 1; });
    Entrada e;
    e.izq = &pista.l;
    e.der = &pista.r;
    e.lateral = &bombo;
    const auto s = correr (*p, cab, total, B512, e);
    const auto t = golpesVistos (*p);
    const int M = p->motor.margen(), w = juce::roundToInt (0.06 * fs);
    const Vec sA = filtrar (s.l, fs, 150.0, true), dA = filtrar (pista.l, fs, 150.0, true);
    double eo = 0.0, ed = 0.0, eoA = 0.0, edA = 0.0;
    for (auto g : t)
        for (int i = 0; i < w; ++i)
        {
            const juce::int64 a = g + i, b = a + M;     // a: en la pista como entró · b: en lo que sale (10 ms después)
            if (a < 0 || b >= total) continue;
            const double o = s.l[(size_t) b], x = pista.l[(size_t) a], oA = sA[(size_t) b], xA = dA[(size_t) a];
            eo += o * o; ed += x * x; eoA += oA * oA; edA += xA * xA;
        }
    Baja r;
    r.golpes = (int) t.size();
    r.todo = 10.0 * std::log10 ((eo + 1.0e-12) / (ed + 1.0e-12));
    r.arriba = 10.0 * std::log10 ((eoA + 1.0e-12) / (edA + 1.0e-12));
    return r;
}

void medirCaso (const juce::File& c)
{
    auto wavs = c.findChildFiles (juce::File::findFiles, false, "*.wav");
    wavs.sort();
    juce::File fk;
    for (const auto& f : wavs)
    {
        const auto n = f.getFileNameWithoutExtension().toLowerCase();
        if (n.contains ("bombo") || n.contains ("kick") || n.contains ("bateria")) { fk = f; break; }
    }
    if (fk == juce::File()) return;
    Wav k;
    if (! leerWav (fk, k)) { dice (U ("no se pudo leer ") + fk.getFullPathName()); return; }
    titulo ((c.getFileName() + U (" · bombo: ") + fk.getFileName()).toRawUTF8());
    const double fs = k.fs;
    const int total = (int) std::min<double> ((double) k.l.size(), 20.0 * fs);
    Vec bombo ((size_t) total);
    float pico = 0.0f;
    for (int i = 0; i < total; ++i) { bombo[(size_t) i] = 0.5f * (k.l[(size_t) i] + k.r[(size_t) i]); pico = std::max (pico, std::abs (bombo[(size_t) i])); }
    const auto ref = golpesAparte (bombo, fs, total);
    std::vector<double> pasos;
    for (size_t i = 1; i < ref.size(); ++i) pasos.push_back ((double) (ref[i] - ref[i - 1]) / fs);
    std::sort (pasos.begin(), pasos.end());
    const double paso = pasos.empty() ? 0.0 : pasos[pasos.size() / 2];
    dato (juce::String ((int) ref.size()) + " golpes en " + num ((double) total / fs, 1) + " s" + (paso > 0.0 ? U (" (uno cada ") + num (1000.0 * paso, 0) + " ms, " + num (60.0 / paso, 1) + " BPM)" : juce::String())
          + U (" · pico ") + num (20.0 * std::log10 ((double) pico + 1.0e-9), 1) + " dB");
    contarGolpes ("tal cual", bombo, fs, total, ref);
    Vec bajito (bombo);
    for (auto& v : bajito) v *= 0.1f;
    contarGolpes ("20 dB m\xc3\xa1s bajo", bajito, fs, total, ref);
    contarGolpes ("con cola larga y apretado (rumble en la misma pista)", conCola (bombo, fs), fs, total, ref);
    for (const auto& f : wavs)
    {
        if (f == fk) continue;
        Wav b;
        if (! leerWav (f, b) || std::abs (b.fs - fs) > 0.5) { dato (f.getFileName() + U (": no se pudo leer o tiene otra frecuencia de muestreo")); continue; }
        const int n = (int) std::min<size_t> ((size_t) total, b.l.size());
        const Vec arriba = filtrar (b.l, fs, 150.0, true);
        double et = 0.0, ea = 0.0;
        for (int i = 0; i < n; ++i) { et += (double) b.l[(size_t) i] * (double) b.l[(size_t) i]; ea += (double) arriba[(size_t) i] * (double) arriba[(size_t) i]; }
        const Baja g = cuantoBaja (b, bombo, fs, n, 0), t = cuantoBaja (b, bombo, fs, n, 1);
        dato (f.getFileName() + U (": el ") + num (100.0 * ea / (et + 1.0e-12), 0) + U (" % de su energía está arriba de 150 Hz"));
        dato (U ("  GRAVES:      en el golpe baja ") + num (-g.todo, 1) + U (" dB en total, y lo de arriba de 150 Hz baja ") + num (-g.arriba, 1) + " dB");
        dato (U ("  TODO:        en el golpe baja ") + num (-t.todo, 1) + U (" dB en total, y lo de arriba de 150 Hz baja ") + num (-t.arriba, 1) + " dB");
    }
}

void medirCarpeta (const juce::File& carpeta)
{
    medirCaso (carpeta);
    auto subs = carpeta.findChildFiles (juce::File::findDirectories, false);
    subs.sort();
    for (const auto& s : subs) medirCaso (s);
}

// La 0.1.0 en el Live casi no bombeaba: venía bajando solo los graves (y el botón estaba escondido en
// Avanzado): un bajo de verdad bajaba 5 dB y un pad, nada. De fábrica tiene que bajar el sonido entero.
void probarQueSeOiga (double fs, const skzb::Demo& demo)
{
    titulo ("Que el bombeo se oiga: de fábrica baja el sonido entero");
    const int total = demo.largo;
    auto sierra = [&] (std::initializer_list<double> notas)
    {
        Wav w;
        w.fs = fs;
        w.l.assign ((size_t) total, 0.0f);
        for (const double f0 : notas)
            for (int h = 1; f0 * (double) h < 3000.0; ++h)
                for (int i = 0; i < total; ++i) w.l[(size_t) i] += (float) (0.25 / (double) h * std::sin (2.0 * PI * f0 * (double) h * (double) i / fs));
        w.r = w.l;
        return w;
    };
    const Wav bajo = sierra ({ 55.0 }), pad = sierra ({ 220.0, 277.2, 329.6 });
    const Baja f = cuantoBaja (bajo, demo.bombo, fs, total, -1), g = cuantoBaja (bajo, demo.bombo, fs, total, 0), p = cuantoBaja (pad, demo.bombo, fs, total, -1);
    prueba (U ("un bajo con armónicos (sierra de 55 Hz), como viene de fábrica, baja más de 15 dB en el golpe, también arriba de 150 Hz"),
            -f.todo > 15.0 && -f.arriba > 15.0, U ("baja ") + num (-f.todo, 1) + U (" dB; arriba de 150 Hz, ") + num (-f.arriba, 1) + " dB");
    prueba (U ("un pad (nada debajo de 150 Hz) también bombea de fábrica"), -p.todo > 15.0, U ("baja ") + num (-p.todo, 1) + " dB");
    prueba (U ("con BAJA en GRAVES bajan los graves y lo de arriba de 150 Hz queda casi como estaba"), -g.todo > 2.0 && std::abs (g.arriba) < 3.0,
            U ("baja ") + num (-g.todo, 1) + U (" dB en total; arriba de 150 Hz, ") + num (-g.arriba, 1) + " dB");
}
// ───────────────────────────────────────── la 0.2: el sidechain fácil, como un LFO ─────────────────────────────────────────

// un procesador tal cual sale de la caja: sin la base de la 0.1 que ponen las demás pruebas
std::unique_ptr<Procesador> deFabrica (double fs, Cabezal& cab, const std::function<void (Procesador&)>& ajustar = {})
{
    auto p = std::make_unique<Procesador>();
    cab.fs = fs;
    p->setPlayHead (&cab);
    p->setRateAndBufferSizeDetails (fs, 512);
    if (ajustar) ajustar (*p);
    p->aplicar (false);
    p->prepareToPlay (fs, 512);
    return p;
}

// La cuenta hecha aparte del bombeo a tempo con los mandos del LFO: en la muestra i, cuánto tiene que quedar de un sonido parejo.
struct RefLfo
{
    skzb::Tabla tabla;
    double Ls = 1.0, ant = 240.0, piso = 0.0, fase = 0.0, swing = 0.0, pwm = 0.0, medio = 0.0;   // medio: la mitad de la ventana que promedia la forma, en partes del ciclo
    double F (double x) const
    {
        double suma = 0.0;
        const int N = 300;
        for (int j = 0; j < N; ++j) suma += skzb::deTabla (tabla, std::clamp (x - medio + 2.0 * medio * ((double) j + 0.5) / (double) N, 0.0, 1.0));
        return suma / (double) N;
    }
    double torcer (double u) const   // LARGO: la primera mitad de la forma ocupa más o menos que medio ciclo
    {
        if (std::abs (pwm) <= 0.001) return u;
        const double m = 0.5 + 0.45 * pwm;
        return u < m ? 0.5 * u / m : 0.5 + 0.5 * (u - m) / (1.0 - m);
    }
    double en (double i) const
    {
        const double v = i / Ls + fase;
        double u = v - std::floor (v), largo = Ls;
        if (swing > 0.001)   // el primer ciclo de cada par se lleva más tiempo
        {
            const double p1 = 1.0 + 0.5 * swing, par = v - 2.0 * std::floor (0.5 * v);
            if (par < p1) { u = par / p1; largo = p1 * Ls; }
            else { u = (par - p1) / (2.0 - p1); largo = (2.0 - p1) * Ls; }
        }
        const double falta = (1.0 - u) * largo;
        double f = 0.0;
        if (falta < ant)
        {
            const double fin = F (torcer (std::max (0.0, 1.0 - ant / largo)));
            f = fin + (F (0.0) - fin) * (0.5 - 0.5 * std::cos (PI * (1.0 - falta / ant)));
        }
        else f = F (torcer (u));
        return piso + (1.0 - piso) * f;
    }
};

// La 0.1.1, recién puesta en una pista,
// decía SIN BOMBO: se quedaba esperando el bombo por el emisor. Recién puesta tiene que bombear sola.
void probarBombeoSolo (double fs, const skzb::Demo& demo)
{
    titulo ("Recién puesto en una pista: bombea solo con el tempo, sin bombo, sin emisor y sin demora");
    const double negra = 60.0 / 128.0, Ls = negra * fs, piso = pisoDe (30.0);
    const int total = (int) (6.0 * fs);
    {
        Cabezal cab;
        auto p = deFabrica (fs, cab);
        const auto& e = p->e;
        prueba (U ("de fábrica lo dispara el TEMPO, cada 1/4, con la forma Clásica en el visor y bajando el sonido entero"),
                e.dispara == skzb::DISPARA_TEMPO && e.ritmo == 2 && e.ritmoTipo == 0 && e.manual && ! e.propia && e.forma == 0 && e.puntos == skzb::formasDeFabrica()[0].p && e.todo
                    && e.fase == 0.0f && e.swing == 0.0f && e.pwm == 0.0f && e.suave == 0.0f && e.rol == Procesador::ROL_BAJO);
        prueba (U ("no declara latencia: la pista no se atrasa ni una muestra"), p->getLatencySamples() == 0 && p->motor.margen() == 0, juce::String (p->getLatencySamples()) + " muestras");
        auto* canal = p->canalActual();
        prueba (U ("no se queda escuchando al emisor (no cuenta como oyente del canal)"), canal == nullptr || canal->oyentes.load() == 0);
        Entrada en;
        en.fijo = 1.0f;
        const auto s = correr (*p, cab, total, { 512, 64, 1024, 333 }, en);
        double peorFondo = 0.0, techo = 1.0;
        int negras = 0;
        for (int n = 2; (double) (n + 1) * Ls < (double) total; ++n, ++negras)
        {
            const int t = (int) std::llround ((double) n * Ls);
            peorFondo = std::max (peorFondo, (double) s.l[(size_t) t]);
            float mx = 0.0f;
            for (int i = t; i < t + (int) Ls; ++i) mx = std::max (mx, s.l[(size_t) i]);
            techo = std::min (techo, (double) mx);
        }
        prueba (U ("con un sonido parejo baja casi 30 dB justo en cada negra, y entre negra y negra vuelve arriba del todo"), negras >= 9 && peorFondo < piso + 0.006 && techo > 0.995,
                juce::String (negras) + U (" negras · en el golpe queda en ") + num (20.0 * std::log10 (std::max (1.0e-6, peorFondo)), 1) + U (" dB · después vuelve a ") + num (20.0 * std::log10 (std::max (1.0e-6, techo)), 2) + " dB");
        prueba (U ("sin escalones: de una muestra a la otra nunca salta más que una rampa de 5 ms"), saltoMax (s.l, (int) (0.3 * fs), total) < 0.0075 * 48000.0 / fs + 0.0005,
                U ("el salto más grande: ") + num (saltoMax (s.l, (int) (0.3 * fs), total), 4));
    }
    {
        Cabezal cab;
        auto p = deFabrica (fs, cab, [] (Procesador& q) { Procesador::mover (*q.pBaja, 0.0f); });
        Entrada en;
        en.izq = &demo.bajo[0];
        en.der = &demo.bajo[1];
        const int n = (int) (2.5 * fs);
        const auto s = correr (*p, cab, n, B512, en);
        double m = 0.0;
        for (int i = 0; i < n; ++i) m = std::max ({ m, (double) std::abs (s.l[(size_t) i] - demo.bajo[0][(size_t) i]), (double) std::abs (s.r[(size_t) i] - demo.bajo[1][(size_t) i]) });
        prueba (U ("con «cuánto baja» en 0 sale lo mismo que entró, en el mismo momento"), m == 0.0, "diferencia " + num (m, 9));
    }
    {
        Cabezal cab;
        auto p = deFabrica (fs, cab);
        Entrada en;
        en.izq = &demo.bajo[0];
        en.der = &demo.bajo[1];
        const int n = (int) (2.5 * fs);
        const auto s = correr (*p, cab, n, B512, en, true);
        double m = 0.0;
        for (int i = 0; i < n; ++i) m = std::max ({ m, (double) std::abs (s.l[(size_t) i] - demo.bajo[0][(size_t) i]), (double) std::abs (s.r[(size_t) i] - demo.bajo[1][(size_t) i]) });
        prueba (U ("apagado desde el DAW sale lo mismo que entró, en el mismo momento"), m == 0.0, "diferencia " + num (m, 9));
    }
    {   // 0.3.0: de fábrica (BAJA: TODO, sin giro, correr ni FASE AUTO) el bajo no pasa por el cruce: sale tal cual entró, solo más
        // bajo. Dos bajos distintos, uno por canal: en cada muestra los dos tienen que salir multiplicados por el mismo número,
        // entre 0 y 1 (si algo les corriera la fase, la cuenta de salida sobre entrada daría cualquier cosa).
        auto cuenta = [&] (bool todo, double& peor, double& gMin, double& gMax)
        {
            Cabezal cab;
            auto p = deFabrica (fs, cab, [todo] (Procesador& q) { q.e.todo = todo; });
            Entrada en;
            en.izq = &demo.bajo[0];
            en.der = &demo.bajo[1];
            const int n = (int) (2.5 * fs);
            const auto s = correr (*p, cab, n, B512, en);
            int vistos = 0;
            peor = 0.0; gMin = 10.0; gMax = -10.0;
            for (int i = 0; i < n; ++i)
            {
                const double a = (double) demo.bajo[0][(size_t) i], b = (double) demo.bajo[1][(size_t) i];
                if (std::abs (a) < 0.02 || std::abs (b) < 0.02) continue;
                const double ga = (double) s.l[(size_t) i] / a, gb = (double) s.r[(size_t) i] / b;
                peor = std::max (peor, std::abs (ga - gb));
                gMin = std::min ({ gMin, ga, gb });
                gMax = std::max ({ gMax, ga, gb });
                ++vistos;
            }
            return vistos;
        };
        double peor = 0.0, gMin = 0.0, gMax = 0.0, peorG = 0.0, gMinG = 0.0, gMaxG = 0.0;
        const int vistos = cuenta (true, peor, gMin, gMax);
        cuenta (false, peorG, gMinG, gMaxG);
        prueba (U ("de fábrica (BAJA: TODO, sin giro) el bajo sale tal cual entró, solo más bajo: el plugin no le corre la fase"),
                vistos > 2000 && peor < 1.0e-3 && gMin > -1.0e-4 && gMax < 1.0001 && gMin < 0.9,
                juce::String (vistos) + U (" muestras · los dos canales salen multiplicados por lo mismo (se apartan ") + num (peor, 6) + U ("), entre ") + num (gMin, 3) + " y " + num (gMax, 3)
                    + U (" · con GRAVES (pasa por el cruce) se apartan ") + num (peorG, 2));
    }
    {
        // un bajo de verdad (sierra con armónicos): cuánto baja en los primeros 60 ms de cada negra, sin que haya ningún bombo
        Vec sierra ((size_t) total, 0.0f);
        for (int h = 1; 55.0 * (double) h < 3000.0; ++h)
            for (int i = 0; i < total; ++i) sierra[(size_t) i] += (float) (0.25 / (double) h * std::sin (2.0 * PI * 55.0 * (double) h * (double) i / fs));
        Cabezal cab;
        auto p = deFabrica (fs, cab);
        Entrada en;
        en.izq = &sierra;
        const auto s = correr (*p, cab, total, B512, en);
        double eo = 0.0, ed = 0.0;
        const int w = juce::roundToInt (0.06 * fs);
        for (int n = 2; (double) (n + 1) * Ls < (double) total; ++n)
            for (int i = 0; i < w; ++i)
            {
                const auto j = (size_t) ((int) std::llround ((double) n * Ls) + i);
                eo += (double) s.l[j] * s.l[j];
                ed += (double) sierra[j] * sierra[j];
            }
        const double baja = -10.0 * std::log10 ((eo + 1.0e-12) / (ed + 1.0e-12));
        prueba (U ("un bajo con armónicos, sin ningún bombo en ningún lado, baja más de 15 dB en cada negra"), baja > 15.0, U ("baja ") + num (baja, 1) + " dB");
    }
    {
        Cabezal cab;
        cab.sonando = false;   // con el tema parado sigue bombeando (así se escucha mientras se toca una nota suelta)
        auto p = deFabrica (fs, cab);
        Entrada en;
        en.fijo = 1.0f;
        const auto s = correr (*p, cab, total, B512, en);
        float mn = 1.0f, mx = 0.0f;
        for (int i = (int) fs; i < total; ++i) { mn = std::min (mn, s.l[(size_t) i]); mx = std::max (mx, s.l[(size_t) i]); }
        prueba (U ("con el tema parado sigue bombeando, al tempo del proyecto"), mn < (float) piso + 0.006f && mx > 0.995f);
    }
}

void probarLfo (double fs)
{
    titulo ("Los mandos del LFO: ritmos, tresillo y puntillo, fase, swing, largo y suave, y las 16 formas");
    const double negra = 60.0 / 128.0;
    const int total = (int) (8.0 * fs), desde = (int) (0.6 * fs);
    struct Caso { const char* nombre; int ritmo, tipo, forma; float fase, swing, pwm, suave; bool extremo; };
    auto medir = [&] (const Caso& c, double& salto)
    {
        Cabezal cab;
        auto p = deFabrica (fs, cab, [&c] (Procesador& q)
        {
            q.e.ritmo = c.ritmo; q.e.ritmoTipo = c.tipo; q.e.forma = c.forma; q.e.puntos = skzb::formasDeFabrica()[(size_t) c.forma].p;
            q.e.fase = c.fase; q.e.swing = c.swing; q.e.pwm = c.pwm; q.e.suave = c.suave;
        });
        Entrada e;
        e.fijo = 1.0f;
        const auto s = correr (*p, cab, total, { 512, 64, 1024, 333 }, e);
        RefLfo ref;
        skzb::aTabla (skzb::formasDeFabrica()[(size_t) c.forma].p, ref.tabla);
        ref.Ls = skzb::negrasDeRitmo (c.ritmo, 4, 4, c.tipo) * negra * fs;
        ref.ant = skzb::ANTICIPO * fs;
        ref.piso = pisoDe (30.0);
        ref.fase = c.fase; ref.swing = c.swing; ref.pwm = c.pwm;
        // la ventana de SUAVE, agrandada donde el ciclo pasa más rápido (por el largo o por el swing)
        const double mitad = 0.5 + 0.45 * (double) c.pwm;
        const double apuro = (std::abs (c.pwm) > 0.001f ? 0.5 / std::min (mitad, 1.0 - mitad) : 1.0) * (c.swing > 0.001f ? 1.0 / (1.0 - 0.5 * (double) c.swing) : 1.0);
        ref.medio = std::min (0.1, (skzb::SUAVE_MIN + (double) c.suave * (skzb::SUAVE_MAX - skzb::SUAVE_MIN)) * fs / ref.Ls * apuro);
        double peor = 0.0;
        for (int i = desde; i < total; ++i) peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - ref.en ((double) i)));
        salto = saltoMax (s.l, desde, total);
        return p->getLatencySamples() == 0 ? peor : 9.0;
    };
    const double topeSalto = 0.0085 * 48000.0 / fs;   // lo que salta, como mucho, una rampa de 3 ms
    {
        const double q = skzb::negrasDeRitmo (2, 4, 4);
        prueba (U ("los ritmos duran lo que dicen: 1/2 son dos negras, 1/32 un octavo de negra; con tresillo, dos tercios; con puntillo, una vez y media"),
                q == 1.0 && skzb::negrasDeRitmo (6, 4, 4) == 2.0 && skzb::negrasDeRitmo (7, 4, 4) == 0.125 && std::abs (skzb::negrasDeRitmo (2, 4, 4, 1) - 2.0 / 3.0) < 1.0e-12
                    && skzb::negrasDeRitmo (1, 4, 4, 2) == 0.75 && skzb::negrasDeRitmo (3, 3, 4) == 3.0);
    }
    {
        static const Caso casos[] {
            { "1/8 con tresillo", 1, 1, 0, 0.0f, 0.0f, 0.0f, 0.0f },
            { "1/4 con puntillo", 2, 2, 0, 0.0f, 0.0f, 0.0f, 0.0f },
            { "fase del LFO en 25 %", 2, 0, 0, 0.25f, 0.0f, 0.0f, 0.0f },
            { "fase del LFO en 100 %", 2, 0, 0, 1.0f, 0.0f, 0.0f, 0.0f },
            { "swing en 50 %, cada 1/8", 1, 0, 0, 0.0f, 0.5f, 0.0f, 0.0f },
            { "swing en 100 %, cada 1/16", 0, 0, 0, 0.0f, 1.0f, 0.0f, 0.0f },
            { "largo en +40 %", 2, 0, 0, 0.0f, 0.0f, 0.4f, 0.0f },
            { "largo en −60 %", 2, 0, 0, 0.0f, 0.0f, -0.6f, 0.0f },
            { "largo en +100 %", 2, 0, 3, 0.0f, 0.0f, 1.0f, 0.0f },
            { "suave en 50 %", 2, 0, 11, 0.0f, 0.0f, 0.0f, 0.5f },
            { "suave en 100 %", 2, 0, 11, 0.0f, 0.0f, 0.0f, 1.0f },
            { "todo junto, cada 1/2", 6, 0, 13, 0.35f, 0.3f, -0.25f, 0.4f },
            { "todo junto, cada 1/8 con puntillo", 1, 2, 12, 0.6f, 0.7f, 0.5f, 0.2f },
            { "lo peor para los clics: forma Doble, largo en +100 % y swing en 100 %, cada 1/8", 1, 0, 12, 0.0f, 1.0f, 1.0f, 0.0f, true },
            { "lo mismo con el largo en −100 %", 1, 0, 12, 0.0f, 1.0f, -1.0f, 0.0f, true } };
        double peorT = 0.0, peorSalto = 0.0, peorExtremo = 0.0;
        for (const auto& c : casos)
        {
            double salto = 0.0;
            const double peor = medir (c, salto);
            dato (U (c.nombre) + U (": se aparta de la cuenta ") + num (peor, 4) + U (" · salto más grande ") + num (salto, 4));
            peorT = std::max (peorT, peor);
            (c.extremo ? peorExtremo : peorSalto) = std::max (c.extremo ? peorExtremo : peorSalto, salto);
        }
        prueba (U ("tresillo, puntillo, fase, swing, largo y suave hacen lo que dice la cuenta, con bloques de cualquier tamaño"), peorT < 0.008, U ("lo que más se aparta: ") + num (peorT, 4));
        prueba (U ("y ninguno hace clic"), peorSalto < topeSalto, U ("el salto más grande: ") + num (peorSalto, 4));
        prueba (U ("ni llevado al tope (un salto a pico con el largo y el swing en 100 %): ahí el salto tarda más de 2 ms"), peorExtremo < 0.0101 * 48000.0 / fs,
                U ("el salto más grande: ") + num (peorExtremo, 4) + U (" (en 2 ms sería 0,0101)"));
    }
    {
        double peorT = 0.0, peorSalto = 0.0;
        bool validas = true;
        juce::StringArray nombres;
        for (int f = 0; f < skzb::N_FORMAS; ++f)
        {
            const auto& forma = skzb::formasDeFabrica()[(size_t) f];
            const auto& P = forma.p;
            nombres.add (U (forma.es));
            bool bien = P.size() >= 2 && P.size() <= (size_t) skzb::MAX_PUNTOS && P.front().x == 0.0f && P.back().x == 1.0f && forma.es[0] != 0 && forma.en[0] != 0;
            for (size_t i = 0; i < P.size(); ++i)
                bien = bien && P[i].y >= 0.0f && P[i].y <= 1.0f && (i == 0 || P[i].x >= P[i - 1].x) && (P[i].tipo == 'c' || P[i].tipo == 's' || P[i].tipo == 'e');
            for (int g = 0; g < f; ++g) bien = bien && ! (skzb::formasDeFabrica()[(size_t) g].p == P) && std::strcmp (skzb::formasDeFabrica()[(size_t) g].es, forma.es) != 0;
            if (! bien) { validas = false; dato (U (forma.es) + U (": mal armada")); }
            for (int ritmo : { 2, 7 })
            {
                double salto = 0.0;
                const Caso c { forma.es, ritmo, 0, f, 0.0f, 0.0f, 0.0f, 0.0f, false };
                const double peor = medir (c, salto);
                if (peor >= 0.008 || salto >= topeSalto) dato (U (forma.es) + (ritmo == 2 ? " (1/4)" : " (1/32)") + U (": se aparta ") + num (peor, 4) + U (" · salto ") + num (salto, 4));
                peorT = std::max (peorT, peor);
                peorSalto = std::max (peorSalto, salto);
            }
        }
        dato (nombres.joinIntoString (", "));
        prueba (U ("las 16 formas están bien armadas, son todas distintas y tienen nombre en los dos idiomas"), validas && skzb::N_FORMAS == 16);
        prueba (U ("las 16 suenan como se dibujan, cada 1/4 y cada 1/32"), peorT < 0.008, U ("lo que más se aparta: ") + num (peorT, 4));
        prueba (U ("y ninguna hace clic, ni las que pegan un salto"), peorSalto < topeSalto, U ("el salto más grande: ") + num (peorSalto, 4));
    }
    {
        // con notas MIDI (o con el bombo) el largo y el suave también valen; la fase y el swing, no
        Cabezal cab;
        cab.sonando = false;
        auto p = deFabrica (fs, cab, [] (Procesador& q) { q.e.dispara = skzb::DISPARA_MIDI; q.e.fase = 0.4f; q.e.swing = 0.8f; });
        Entrada e;
        e.fijo = 1.0f;
        for (double seg : { 0.7, 1.17, 1.9, 2.9, 3.3691, 4.2, 5.5 }) e.notas.push_back ((juce::int64) std::llround (seg * fs));
        const auto s = correr (*p, cab, (int) (6.5 * fs), { 512, 96, 2048 }, e);
        RefLfo forma;
        skzb::aTabla (skzb::formasDeFabrica()[0].p, forma.tabla);
        forma.medio = skzb::SUAVE_MIN * fs / (negra * fs);
        Referencia ref;
        ref.F = [&forma] (double x) { return forma.F (x); };
        ref.Ls = negra * fs;
        ref.ant = skzb::ANTICIPO * fs;
        ref.piso = pisoDe (30.0);
        ref.t = e.notas;
        const int M = p->motor.margen();
        double peor = 0.0;
        for (int i = (int) (0.3 * fs); i < (int) (6.5 * fs); ++i) peor = std::max (peor, std::abs ((double) s.l[(size_t) i] - ref.en ((juce::int64) i - M)));
        prueba (U ("con notas MIDI la fase del LFO y el swing no cambian nada: cada nota dispara en su muestra"), peor < 0.006 && M == p->motor.margenLleno() && p->getLatencySamples() == M,
                U ("lo que más se aparta: ") + num (peor, 4));
    }
}
} // namespace

// ───────────── el visor, parejo (0.2.1) ─────────────
// El cursor de la ventana contra relojes de mentira: un «DAW» que termina un bloque cada tanto (con la hora corrida a propósito)
// y una «pantalla» que dibuja 60 o 144 veces por segundo. Se mide cuánto avanza el cursor en cada cuadro contra lo que debería.
struct Parejo { double peor = 0.0, atras = 0.0, adelante = 0.0, retraso = 0.0; int saltos = 0, cuadros = 0; };

// vel: ciclos por segundo · corridoMs: cuánto se corre la hora de cada bloque (para un lado o para el otro) · pedazos: el DAW
// parte cada bloque en tantos pedacitos y los pide uno atrás del otro · conSeguidor false: lo anotado derecho, como era antes.
Parejo cursorParejo (double fs, int bloque, double vel, double corridoMs, double cuadrosSeg, bool conSeguidor, int pedazos = 1)
{
    const double P = 1000.0 * (double) bloque / fs, dura = 6000.0;
    struct Anotado { double ms, x, per; };
    std::vector<Anotado> anotados;
    skzb::Periodo per;
    juce::Random azar (1234);
    const double corre = std::min (corridoMs, 0.4 * P);
    for (int kb = 1; (double) kb * P < dura; ++kb)
    {
        const double fin = (double) kb * P + (azar.nextDouble() * 2.0 - 1.0) * corre;
        for (int j = 1; j <= pedazos; ++j)
        {
            const double t = fin + 0.02 * (double) j;
            per.bloque (t);
            const double audio = ((double) (kb - 1) + (double) j / (double) pedazos) * P / 1000.0;   // los segundos de audio ya hechos
            anotados.push_back ({ t, skzb::Seguidor::vuelta (vel * audio), per.ms });
        }
    }
    skzb::Seguidor seg;
    Parejo r;
    size_t ib = 0;
    double xa = 0.0, ta = 0.0;
    bool hay = false;
    for (int f = 0;; ++f)
    {
        const double t = 500.0 + 1000.0 * (double) f / cuadrosSeg + (azar.nextDouble() - 0.5);   // la pantalla tampoco es un reloj perfecto
        if (t > dura - 100.0) break;
        while (ib + 1 < anotados.size() && anotados[ib + 1].ms <= t) ++ib;
        const auto& b = anotados[ib];
        const double x = conSeguidor ? seg.avanzar (t, b.x, vel, b.ms, b.per, true) : b.x;
        if (hay && t > 1500.0)
        {
            double d = x - xa;
            d -= std::round (d);
            const double debe = vel * (t - ta) / 1000.0;
            r.peor = std::max (r.peor, std::abs (d - debe) / debe);
            if (d < -1.0e-9) r.atras = std::max (r.atras, -d / debe);
            if (conSeguidor && seg.salto) ++r.saltos;
            double cabeza = b.x - x;                      // cuánto va atrás de lo último que anotó el audio
            cabeza -= std::round (cabeza);
            r.retraso = std::max (r.retraso, cabeza / vel * 1000.0);
            r.adelante = std::max (r.adelante, -cabeza / vel * 1000.0);
            ++r.cuadros;
        }
        xa = x;
        ta = t;
        hay = true;
    }
    return r;
}

void probarVisorParejo (double fs)
{
    titulo ("El visor, parejo: el cursor avanza lo mismo en cada cuadro aunque el audio llegue en bloques");
    const double negra = 128.0 / 60.0;   // ciclos por segundo con el ritmo en 1/4 a 128 BPM
    {
        const auto antes = cursorParejo (48000.0, 1024, negra, 2.0, 30.0, false);
        prueba (U ("la medida sirve: dibujando lo anotado derecho a 30 cuadros por segundo (como era), los saltos se ven"), antes.peor > 0.3,
                U ("con bloques de 1024, un cuadro avanza hasta ") + juce::String (juce::roundToInt (100.0 * antes.peor)) + U (" % de más o de menos que el anterior"));
    }
    struct Caso { double fs; int bloque; double vel, corrido, cuadros; int pedazos; const char* nombre; };
    const Caso casos[] = {
        { 48000.0, 64, negra, 0.5, 60.0, 1, "bloques de 64" },
        { 48000.0, 256, negra, 1.0, 60.0, 1, "bloques de 256" },
        { 44100.0, 512, negra, 2.0, 60.0, 1, "bloques de 512 a 44100" },
        { 48000.0, 1024, negra, 2.0, 60.0, 1, "bloques de 1024" },
        { 44100.0, 2048, negra, 3.0, 60.0, 1, "bloques de 2048 a 44100" },
        { 48000.0, 1024, negra, 2.0, 144.0, 1, "bloques de 1024, pantalla de 144 Hz" },
        { 48000.0, 1024, negra * 4.0, 2.0, 60.0, 1, "bloques de 1024, ritmo 1/16" },
        { 48000.0, 1024, negra / 16.0, 2.0, 60.0, 1, "bloques de 1024, ritmo 4 compases" },
        { 48000.0, 1024, negra, 2.0, 60.0, 4, "bloques de 1024 partidos en 4 pedazos" } };
    double peor = 0.0, atras = 0.0, adelante = 0.0;
    int saltos = 0;
    bool retrasoBien = true;
    for (const auto& c : casos)
    {
        const auto r = cursorParejo (c.fs, c.bloque, c.vel, c.corrido, c.cuadros, true, c.pedazos);
        const double P = 1000.0 * (double) c.bloque / c.fs;
        dato (U (c.nombre) + U (": cada cuadro avanza lo debido \xc2\xb1") + num (100.0 * r.peor, 1) + U (" % \xc2\xb7 va hasta ") + num (r.retraso, 1) + U (" ms atr\xc3\xa1s del audio (un bloque: ") + num (P, 1)
              + U (" ms) \xc2\xb7 se adelanta ") + num (r.adelante, 1) + U (" ms \xc2\xb7 saltos ") + juce::String (r.saltos));
        peor = std::max (peor, r.peor);
        atras = std::max (atras, r.atras);
        adelante = std::max (adelante, r.adelante);
        saltos += r.saltos;
        if (r.retraso > P + 4.0 * c.corrido + 12.0) retrasoBien = false;
    }
    prueba (U ("con bloques de 64 a 2048 muestras, la hora corrida hasta 3 ms y pantallas de 60 y 144 Hz, cada cuadro avanza lo debido (menos de 15 % de diferencia)"),
            peor < 0.15, U ("lo peor: ") + num (100.0 * peor, 1) + " %");
    prueba (U ("nunca retrocede ni pega saltos"), atras == 0.0 && saltos == 0, juce::String (saltos) + " saltos");
    prueba (U ("va atrás del audio (como mucho un bloque y unos milisegundos) y casi nunca adelante: las ondas ya están anotadas cuando pasa"),
            retrasoBien && adelante < 8.0, U ("lo más que se adelanta: ") + num (adelante, 1) + " ms");

    {   // Disparado por notas o por el bombo: el ciclo llega al final, espera y vuelve a empezar de golpe con el disparo siguiente.
        const double P = 1000.0 * 1024.0 / 48000.0, Tc = 1000.0 / negra;   // el ciclo dura una negra y se dispara cada dos
        struct Anotado { double ms, x, vel, per; };
        std::vector<Anotado> anotados;
        skzb::Periodo per;
        juce::Random azar (77);
        for (int kb = 1; (double) kb * P < 6000.0; ++kb)
        {
            const double t = (double) kb * P + (azar.nextDouble() * 2.0 - 1.0) * 2.0;
            per.bloque (t);
            const double fase = std::fmod ((double) kb * P, 2.0 * Tc);
            anotados.push_back ({ t, std::min (1.0, fase / Tc), fase < Tc ? negra : 0.0, per.ms });
        }
        skzb::Seguidor seg;
        size_t ib = 0;
        double xa = 0.0, atrasEnBarrido = 0.0, tardaEnVolver = 0.0, tardaEnLlegar = 0.0;
        bool hay = false;
        for (int f = 0;; ++f)
        {
            const double t = 500.0 + 1000.0 * (double) f / 60.0;
            if (t > 5800.0) break;
            while (ib + 1 < anotados.size() && anotados[ib + 1].ms <= t) ++ib;
            const auto& b = anotados[ib];
            const double x = seg.avanzar (t, b.x, b.vel, b.ms, b.per, false);
            if (hay && t > 1500.0)
            {
                const double fase = std::fmod (t, 2.0 * Tc);                      // dónde está el audio de verdad en este instante
                if (fase > 150.0 && fase < Tc - 20.0 && x < xa) atrasEnBarrido = std::max (atrasEnBarrido, xa - x);
                if (fase < Tc * 0.5 && x > 0.6) tardaEnVolver = std::max (tardaEnVolver, fase);          // sigue en el final con el ciclo nuevo ya andando
                if (fase > Tc && x < 0.999) tardaEnLlegar = std::max (tardaEnLlegar, fase - Tc);        // el ciclo terminó y el cursor todavía no llegó
            }
            xa = x;
            hay = true;
        }
        prueba (U ("disparado por notas o por el bombo: en el disparo vuelve al principio enseguida (menos de dos bloques y 20 ms)"), tardaEnVolver < 2.0 * P + 20.0, num (tardaEnVolver, 1) + " ms");
        prueba (U ("y llega al final del ciclo sin retroceder"), atrasEnBarrido == 0.0 && tardaEnLlegar < 2.0 * P + 60.0, U ("llega ") + num (tardaEnLlegar, 1) + U (" ms después que el audio"));
    }

    {   // el motor anota de verdad esa velocidad, por dónde va y cada cuánto llegan los bloques
        Cabezal cab;
        auto p = deFabrica (fs, cab);
        Entrada en;
        en.fijo = 1.0f;
        Salida s;
        juce::int64 pos = 0;
        double peorVel = 0.0, peorPaso = 0.0, xa = 0.0;
        for (int kb = 0; kb < 200; ++kb)
        {
            tramo (*p, cab, pos, 512, en, s);
            pos += 512;
            const double x = (double) p->motor.visor.x.load(), v = (double) p->motor.visor.vel.load();
            if (kb > 4)
            {
                peorVel = std::max (peorVel, std::abs (v - negra));
                double d = x - xa;
                d -= std::floor (d);
                peorPaso = std::max (peorPaso, std::abs (d - negra * 512.0 / fs));
            }
            xa = x;
        }
        prueba (U ("el motor le anota a la ventana a qué velocidad va el ciclo (2,133 por segundo a 1/4 y 128 BPM) y por dónde, bloque por bloque"),
                peorVel < 0.005 && peorPaso < 1.0e-4, U ("la velocidad se aparta ") + num (peorVel, 5) + U (" \xc2\xb7 el paso, ") + num (peorPaso, 7));
        const double per = (double) p->motor.visor.periodoMs.load();
        prueba (U ("y cuándo lo anotó y cada cuánto llegan los bloques, sin dejar la anotación a medias"),
                (p->motor.visor.serie.load() & 1) == 0 && p->motor.visor.msX.load() > 0.0 && per >= 1.0 && per <= 60.0, U ("cada ") + num (per, 2) + " ms");
    }
}

// ─────────────────────────────── la regla del visor (0.2.2) ───────────────────────────────
// La regla tiene que decir la
// verdad: en el momento del tema que nombra cada número, el motor tiene que estar justo en ese lugar de la forma.
void probarRegla (double fs)
{
    titulo ("La regla del visor: qué lugar del compás es cada línea, con los números del Ableton");
    auto nombre = [] (const skzb::Marca& a)
    {
        juce::String s (a.compas);
        if (a.tiempo > 1 || a.semi > 1) s << "." << a.tiempo;
        if (a.semi > 1) s << "." << a.semi;
        return s;
    };
    auto lista = [&nombre] (const std::vector<skzb::Marca>& m)   // «c»: es un contratiempo · «|»: es el borde derecho
    {
        juce::StringArray s;
        for (const auto& a : m) s.add (nombre (a) + "@" + juce::String (a.x, 3) + (a.nivel == 2 ? "c" : "") + (a.borde ? "|" : ""));
        return s.joinIntoString (" ");
    };
    {
        const auto s = lista (skzb::marcasDeRegla (1.0, 4, 4, 0.0, 0.0, 0.0, true));
        prueba (U ("con el ritmo en 1/4: 1 al principio, 1.1.3 (el contratiempo) justo en el medio y 1.2 en el borde"),
                s == "1@0.000 1.1.2@0.250 1.1.3@0.500c 1.1.4@0.750 1.2@1.000|", s);
    }
    {
        const auto m = skzb::marcasDeRegla (4.0, 4, 4, 0.0, 0.0, 0.0, true);
        bool bien = m.size() == 17;
        static const char* const negras[] { "1", "1.2", "1.3", "1.4" };
        for (size_t k = 0; bien && k < 16; ++k)
        {
            if (std::abs (m[k].x - (double) k / 16.0) > 1.0e-9) bien = false;
            if (k % 4 == 0 && (nombre (m[k]) != negras[k / 4] || m[k].nivel != (k == 0 ? 0 : 1))) bien = false;
            if (k % 4 == 2 && (m[k].nivel != 2 || nombre (m[k]) != juce::String ("1.") + juce::String ((int) k / 4 + 1) + ".3")) bien = false;
            if (k % 2 == 1 && m[k].nivel != 3) bien = false;
        }
        prueba (U ("con un compás: 1, 1.2, 1.3 y 1.4 en las negras, los cuatro contratiempos entre medio (1.1.3, 1.2.3…) y 2 en el borde"),
                bien && m.back().borde && nombre (m.back()) == "2", lista (m).substring (0, 90) + U ("…"));
    }
    {
        const auto m = skzb::marcasDeRegla (16.0, 4, 4, 0.0, 0.0, 0.0, true);
        prueba (U ("con cuatro compases: 1, 2, 3 y 4 al empezar cada cuarto del visor y 5 en el borde"),
                m.size() == 65 && nombre (m[0]) == "1" && nombre (m[16]) == "2" && m[16].nivel == 0 && std::abs (m[16].x - 0.25) < 1.0e-9 && nombre (m[32]) == "3"
                    && nombre (m[48]) == "4" && nombre (m[20]) == "2.2" && nombre (m[64]) == "5" && m[64].borde);
    }
    {
        const auto s = lista (skzb::marcasDeRegla (1.0, 4, 4, 0.25, 0.0, 0.0, true));
        prueba (U ("con la FASE DEL LFO en 25 % el 1 se corre un cuarto a la derecha y el contratiempo queda a tres cuartos"),
                s == "1.1.4@0.000 1@0.250 1.1.2@0.500 1.1.3@0.750c", s);
    }
    {
        const auto a = lista (skzb::marcasDeRegla (1.0, 4, 4, 0.25, 0.5, 0.0, false)), b = lista (skzb::marcasDeRegla (1.0, 4, 4, 0.0, 0.0, 0.0, true));
        prueba (U ("disparado por el bombo o por notas, el 1 es el disparo: la fase y el swing no lo corren"), a == b, a);
    }
    {
        const auto s = lista (skzb::marcasDeRegla (0.5, 4, 4, 0.0, 0.5, 0.0, true));
        prueba (U ("con SWING en 50 % y el ritmo en 1/8, el ciclo largo dura una corchea y cuarto: la semicorchea cae al 40 % y el contratiempo derecho al 80 %"),
                s == "1@0.000 1.1.2@0.400 1.1.3@0.800c", s);
    }
    {
        const auto s = lista (skzb::marcasDeRegla (3.0, 6, 8, 0.0, 0.0, 0.0, true));
        prueba (U ("en 6/8 los tiempos son corcheas, como en el Ableton: 1, 1.1.2, 1.2, 1.2.2 … 1.6.2 y 2 en el borde"),
                s.startsWith ("1@0.000 1.1.2@0.083c 1.2@0.167 1.2.2@0.250c 1.3@0.333") && s.endsWith ("1.6.2@0.917c 2@1.000|"), s.substring (0, 70) + U ("…"));
    }
    {
        auto vale = [] (double negras, double compas) { const auto v = skzb::valorDeNota (negras, compas); return juce::String (v.clase) + ":" + juce::String (v.den); };
        const juce::String s = vale (1.0 / 8.0, 4.0) + " " + vale (4.0 / 8.0, 4.0) + " " + vale (16.0 / 4.0, 4.0) + " " + vale (16.0 / 8.0, 4.0) + " " + vale (2.0 / 3.0 / 8.0, 4.0) + " "
                               + vale (1.5 / 8.0, 4.0) + " " + vale (0.25 / 32.0, 4.0) + " " + vale (0.3, 4.0).substring (0, 1);
        prueba (U ("cuánto vale cada columna de la grilla: 1/4 en 8 columnas son 1/32; un compás en 8, 1/8; cuatro compases en 4, un compás, y en 8, 1/2; con tresillo, 1/32T; con puntillo, 1/32 con puntillo"),
                s == "1:32 1:8 0:1 1:2 2:32 3:32 1:512 4", s);
    }
    {   // contra el motor: al final de cada bloque, por dónde va la forma de verdad y por dónde dice la regla que tiene que ir
        struct Caso { const char* nombre; int ritmo, tipo; float fase, swing, pwm; };
        static const Caso casos[] {
            { "1/4", 2, 0, 0.0f, 0.0f, 0.0f }, { "1/4 con la fase en 25 %", 2, 0, 0.25f, 0.0f, 0.0f }, { "1/8 con tresillo", 1, 1, 0.0f, 0.0f, 0.0f },
            { "1/8 con swing en 50 %", 1, 0, 0.0f, 0.5f, 0.0f }, { "1/16 con swing en 100 %", 0, 0, 0.0f, 1.0f, 0.0f }, { "1/4 con el largo en +40 %", 2, 0, 0.0f, 0.0f, 0.4f },
            { "1/2 con fase, swing y largo", 6, 0, 0.35f, 0.3f, -0.25f }, { "un comp\xc3\xa1s", 3, 0, 0.0f, 0.0f, 0.0f }, { "cuatro compases con la fase en 10 %", 5, 0, 0.1f, 0.0f, 0.0f } };
        double peor = 0.0;
        juce::String cual;
        for (const auto& c : casos)
        {
            Cabezal cab;
            auto p = deFabrica (fs, cab, [&c] (Procesador& q) { q.e.ritmo = c.ritmo; q.e.ritmoTipo = c.tipo; q.e.fase = c.fase; q.e.swing = c.swing; q.e.pwm = c.pwm; });
            const double Lb = skzb::negrasDeRitmo (c.ritmo, 4, 4, c.tipo);
            Entrada en;
            en.fijo = 1.0f;
            Salida s;
            juce::int64 pos = 0;
            double peorCaso = 0.0;
            for (int kb = 0; kb < 700; ++kb)
            {
                const int n = 333;
                tramo (*p, cab, pos, n, en, s);
                const double negras = (double) (pos + n - 1 - p->getLatencySamples()) / fs * cab.bpm / 60.0;
                double d = std::abs ((double) p->motor.visor.x.load() - skzb::xDelCiclo (negras, Lb, (double) c.fase, (double) c.swing, (double) c.pwm, true));
                d = std::min (d, 1.0 - d);   // el final y el principio del ciclo son el mismo lugar
                if (kb > 4) peorCaso = std::max (peorCaso, d);
                pos += n;
            }
            if (peorCaso > peor) { peor = peorCaso; cual = U (c.nombre); }
        }
        prueba (U ("la regla dice la verdad: en nueve casos (fase, swing, largo, tresillo, de 1/16 a cuatro compases) el motor va por donde la regla dice, bloque por bloque"),
                peor < 2.0e-4, U ("lo que más se aparta: ") + num (peor, 6) + U (" del ciclo (") + cual + ")");
        Cabezal cab;
        auto p = deFabrica (fs, cab);
        Entrada en;
        en.fijo = 1.0f;
        Salida s;
        tramo (*p, cab, 0, 512, en, s);
        prueba (U ("el motor le pasa a la ventana el compás del tema (4/4)"), p->motor.visor.num.load() == 4 && p->motor.visor.den.load() == 4);
    }
}

// ───────────────────────────────────────── la 0.3: FASE AUTO ─────────────────────────────────────────
// El motor es el «vigía» del banco (medido el
// 06/12 en Python): acá se prueba que adentro del plugin haga lo mismo, sin romper nada de lo que ya andaba.

// Un bombo y un bajo de prueba, a 128 BPM. El bombo: un golpe de 55 Hz que se apaga, con un chasquido arriba.
// cual: 0 una nota por golpe, a contrafase del bombo · 1 una nota por golpe, en fase · 2 un oscilador libre, sostenido (la misma
// nota del bombo, 55 Hz, pero sin atarse a él: llega a cada golpe con otra fase, 79° más atrás cada vez) · 3 el oscilador libre,
// una nota por golpe · 4 sin bajo · 5 el bajo de 0, sin bombo
struct Sonido { Vec k, b; std::vector<juce::int64> t; };

Sonido sonidoAuto (double fs, int golpes, int cual)
{
    const int paso = juce::roundToInt (60.0 / 128.0 * fs), t0 = juce::roundToInt (0.1 * fs), total = t0 + golpes * paso + juce::roundToInt (0.2 * fs);
    Sonido s;
    s.k.assign ((size_t) total, 0.0f);
    s.b.assign ((size_t) total, 0.0f);
    const int nk = (int) (0.40 * fs), nb = (int) (0.30 * fs), fi = (int) (0.003 * fs), fo = (int) (0.010 * fs);
    for (int j = 0; j < golpes; ++j)
    {
        const int t = t0 + j * paso;
        s.t.push_back (t);
        if (cual != 5)
            for (int i = 0; i < nk && t + i < total; ++i)
                s.k[(size_t) (t + i)] += (float) (0.8 * std::exp (-(double) i / (0.08 * fs)) * std::sin (2.0 * PI * 55.0 * (double) i / fs)
                                                  + 0.25 * std::exp (-(double) i / (0.0015 * fs)) * std::sin (2.0 * PI * 2500.0 * (double) i / fs));
        if (cual == 0 || cual == 1 || cual == 3 || cual == 5)
            for (int i = 0; i < nb && t + i < total; ++i)
            {
                const double env = std::min (1.0, (double) i / (double) fi) * std::min (1.0, (double) (nb - i) / (double) fo);
                const double fase = cual == 3 ? 2.0 * PI * 55.0 * (double) (t + i) / fs : 2.0 * PI * 55.0 * (double) i / fs + (cual == 1 ? 0.0 : PI);
                s.b[(size_t) (t + i)] += (float) (0.5 * env * std::sin (fase));
            }
    }
    if (cual == 2)
        for (int i = 0; i < total; ++i) s.b[(size_t) i] = (float) (0.5 * std::sin (2.0 * PI * 55.0 * (double) i / fs));
    return s;
}

struct CorridaAuto
{
    Salida s;
    int lat = 0;
    std::vector<skzb::Golpe> golpes;
    skzb::FaseAuto::Cuenta cta;
    double gasto = 0.0, peorBloqueMs = 0.0, periodo = 0.0;
};

// el plugin con el bombo por la entrada lateral. modo: 0 cero latencia · 1 precisión. baja: dB (0 = sin bombeo).
CorridaAuto correrAuto (double fs, const Sonido& x, bool autoFase, int modo, float baja, int bloque = 512,
                        const std::function<void (Procesador&)>& mas = {}, bool apagado = false)
{
    Cabezal cab;
    auto p = nuevo (fs, bloque, cab, [&] (Procesador& q)
    {
        q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = autoFase; q.e.faseModo = modo; q.e.todo = false;
        Procesador::mover (*q.pBaja, baja);
        if (mas) mas (q);
    });
    Entrada e;
    e.izq = &x.b;
    e.lateral = &x.k;
    CorridaAuto r;
    r.lat = p->getLatencySamples();
    const juce::int64 total = (juce::int64) x.b.size();
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (juce::int64 pos = 0; pos < total;)
    {
        const int n = (int) std::min<juce::int64> (bloque, total - pos);
        tramo (*p, cab, pos, n, e, r.s, apagado);
        pos += n;
        for (const auto& g : medidos (*p)) r.golpes.push_back (g);
    }
    r.gasto = (juce::Time::getMillisecondCounterHiRes() - t0) / (1000.0 * (double) total / fs) * 100.0;
    r.cta = p->motor.faseAuto().cuenta();
    r.periodo = p->motor.faseAuto().ultimoPeriodo();
    return r;
}

// Cuánto más (o menos) suman el bombo y lo que sale debajo de 150 Hz, golpe por golpe, contra lo que salía «antes»: en dB.
// Los 0,3 s de cada golpe (o hasta el que sigue). La misma medida del banco (tanda.py), con un filtro que no mira para adelante.
struct GanAuto
{
    double media = 0.0, peor = 0.0, mejor = 0.0;
    std::vector<double> g;
    juce::String texto() const { return "media " + num (media, 2) + " dB \xc2\xb7 peor golpe " + num (peor, 2) + " dB"; }
};

GanAuto ganAuto (double fs, const Vec& k, const std::vector<juce::int64>& t, const Vec& antes, int latA, const Vec& despues, int latD, int desde)
{
    const Vec kl = filtrar (k, fs, 150.0, false), ba = filtrar (antes, fs, 150.0, false), bd = filtrar (despues, fs, 150.0, false);
    const int W = (int) (0.3 * fs), n = (int) std::min ({ k.size(), antes.size(), despues.size() });
    GanAuto r;
    for (size_t j = (size_t) desde; j < t.size(); ++j)
    {
        const int a = (int) t[j], fin = std::min (a + W, j + 1 < t.size() ? (int) t[j + 1] : n);
        double sa = 0.0, sd = 0.0;
        for (int i = a; i < fin && i + std::max (latA, latD) < n; ++i)
        {
            const double ya = (double) kl[(size_t) i] + (double) ba[(size_t) (i + latA)], yd = (double) kl[(size_t) i] + (double) bd[(size_t) (i + latD)];
            sa += ya * ya;
            sd += yd * yd;
        }
        if (sa > 0.0) r.g.push_back (10.0 * std::log10 ((sd + 1.0e-20) / (sa + 1.0e-20)));
    }
    if (! r.g.empty())
    {
        r.peor = *std::min_element (r.g.begin(), r.g.end());
        r.mejor = *std::max_element (r.g.begin(), r.g.end());
        for (auto v : r.g) r.media += v / (double) r.g.size();
    }
    return r;
}

// los clics: lo que aparece arriba de 2 kHz por girar, en ventanas de 5 ms, contra el nivel del bajo (dB)
double clicAuto (double fs, const Vec& con, int latC, const Vec& sin, int latS, const Vec& bajo)
{
    const int n = (int) std::min (con.size(), sin.size()) - std::max (latC, latS);
    Vec dif ((size_t) std::max (0, n));
    for (int i = 0; i < n; ++i) dif[(size_t) i] = con[(size_t) (i + latC)] - sin[(size_t) (i + latS)];
    const Vec hf = filtrar (dif, fs, 2000.0, true);
    const int v = (int) (0.005 * fs);
    double suma = 0.0, tope = 0.0, eb = 0.0;
    for (int i = 0; i < n; ++i)
    {
        suma += (double) hf[(size_t) i] * (double) hf[(size_t) i];
        if (i >= v) suma -= (double) hf[(size_t) (i - v)] * (double) hf[(size_t) (i - v)];
        tope = std::max (tope, suma / (double) v);
    }
    for (auto x : bajo) eb += (double) x * (double) x;
    return 10.0 * std::log10 ((tope + 1.0e-20) / (eb / (double) std::max<size_t> (1, bajo.size()) + 1.0e-20));
}

juce::String cuentaAuto (const skzb::FaseAuto::Cuenta& c)
{
    return juce::String (c.golpes) + U (" golpes: ") + juce::String (c.patron) + U (" por patrón, ") + juce::String (c.sigue) + U (" siguiendo la nota, ") + juce::String (c.nada)
           + U (" sin saber · escuchó ") + juce::String (c.escucha) + U (" veces (y ") + juce::String (c.rapida) + U (" de nota conocida) · el vigía frenó ") + juce::String (c.vigia);
}

void probarFaseAuto (double fs, const skzb::Demo& demo, const juce::File& carpeta)
{
    titulo ("FASE AUTO: gira sola los graves, golpe por golpe (y si no sabe, no toca)");
    const int M10 = juce::roundToInt (0.010 * fs), M40 = juce::roundToInt (0.040 * fs);
    const auto contra = sonidoAuto (fs, 16, 0), enFase = sonidoAuto (fs, 12, 1), libre = sonidoAuto (fs, 16, 2), libreNotas = sonidoAuto (fs, 16, 3),
               sinBajo = sonidoAuto (fs, 8, 4), sinBombo = sonidoAuto (fs, 8, 5);
    auto aTempo = [] (Procesador& q) { q.e.dispara = skzb::DISPARA_TEMPO; };
    auto identico = [] (const Vec& sale, const Vec& entra, int lat, int desde, int hasta)
    {
        double m = 0.0;
        for (int i = desde; i < hasta && i < (int) sale.size(); ++i)
            m = std::max (m, (double) std::abs (sale[(size_t) i] - (i >= lat ? entra[(size_t) (i - lat)] : 0.0f)));
        return m;
    };

    // ── de fábrica, las demoras y el proyecto
    {
        Cabezal c0, c1, c2, c3, c4, c5;
        auto fab = deFabrica (fs, c0);
        auto prec = nuevo (fs, 512, c1, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; });
        auto cero = nuevo (fs, 512, c2, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; q.e.faseModo = 0; });
        auto ceroT = nuevo (fs, 512, c3, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; q.e.faseModo = 0; q.e.dispara = skzb::DISPARA_TEMPO; });
        auto precT = nuevo (fs, 512, c4, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; q.e.dispara = skzb::DISPARA_TEMPO; });
        auto emis = nuevo (fs, 512, c5, [] (Procesador& q) { q.e.canal = 8; q.e.faseAuto = true; q.e.dispara = skzb::DISPARA_TEMPO; });
        prueba (U ("de fábrica viene apagada (y en PRECISIÓN para cuando se prenda) y no agrega demora"), ! fab->e.faseAuto && fab->e.faseModo == 1 && fab->getLatencySamples() == 0);
        prueba (U ("PRECISIÓN declara 40 ms justos (con el bombo por la entrada lateral), también con el bombeo a TEMPO"),
                prec->getLatencySamples() == M40 && precT->getLatencySamples() == M40 && prec->motor.margen() == M40,
                juce::String (prec->getLatencySamples()) + " muestras");
        prueba (U ("CERO LATENCIA no agrega nada: 0 a TEMPO y los 10 ms de siempre si lo dispara el bombo"), ceroT->getLatencySamples() == 0 && cero->getLatencySamples() == M10,
                juce::String (ceroT->getLatencySamples()) + " y " + juce::String (cero->getLatencySamples()) + " muestras");
        prueba (U ("con el bombo por el emisor lo escucha aunque el bombeo vaya a TEMPO: 40 ms más el retardo del emisor"),
                emis->getLatencySamples() == M40 + emis->retardoDelEmisor() && emis->escuchaAlEmisor(), num (1000.0 * emis->getLatencySamples() / fs, 1) + " ms");
        // guardar y abrir
        juce::MemoryBlock m;
        cero->e.faseCuanto = 0.35f;
        cero->aplicar (false);
        cero->getStateInformation (m);
        Cabezal c6, c7;
        auto otro = nuevo (fs, 512, c6);
        otro->setStateInformation (m.getData(), (int) m.getSize());
        prueba (U ("guardada y abierta vuelve como estaba (prendida, la llave y cuánto gira)"), otro->e.faseAuto && otro->e.faseModo == 0 && std::abs (otro->e.faseCuanto - 0.35f) < 1.0e-4f
                    && otro->getLatencySamples() == M10);
        // un proyecto de antes de la 0.3.0: no trae nada de FASE AUTO
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()))
        {
            xml->removeAttribute ("faseAuto"); xml->removeAttribute ("faseModo"); xml->removeAttribute ("faseCuanto");
            juce::MemoryBlock viejo;
            juce::AudioProcessor::copyXmlToBinary (*xml, viejo);
            auto abre = nuevo (fs, 512, c7, [] (Procesador& q) { q.e.faseAuto = true; });
            abre->setStateInformation (viejo.getData(), (int) viejo.getSize());
            prueba (U ("un proyecto de antes de la 0.3.0 abre con FASE AUTO apagada (suena como sonaba)"), ! abre->e.faseAuto && abre->e.faseModo == 1 && abre->getLatencySamples() == M10);
        }
        else prueba (U ("un proyecto de antes de la 0.3.0 abre con FASE AUTO apagada (suena como sonaba)"), false, "no se pudo leer el estado");
    }

    // ── si no sabe, no toca
    {
        const auto a = correrAuto (fs, sinBombo, true, 1, 0.0f), b = correrAuto (fs, sinBajo, true, 1, 0.0f);
        const double m = identico (a.s.l, sinBombo.b, M40, 0, (int) sinBombo.b.size());
        double mb = 0.0;
        for (auto v : b.s.l) mb = std::max (mb, (double) std::abs (v));
        prueba (U ("sin bombo no toca nada: sale lo mismo que entró, 40 ms después"), m == 0.0 && a.cta.golpes == 0, "diferencia " + num (m, 9));
        prueba (U ("sin bajo no inventa nada: sale silencio"), mb == 0.0 && b.cta.golpes == 8, "pico " + num (mb, 9) + U (" · ") + juce::String (b.cta.golpes) + " golpes");
        const auto ap = correrAuto (fs, contra, true, 1, 30.0f, 512, {}, true);
        const double ma = identico (ap.s.l, contra.b, M40, 0, (int) contra.b.size());
        prueba (U ("apagado desde el DAW sale lo mismo que entró, y sigue demorado los 40 ms"), ma == 0.0 && ap.lat == M40, "diferencia " + num (ma, 9));
    }

    // ── el bajo a contrafase del bombo, una nota por golpe: el caso de libro
    const auto secoP = correrAuto (fs, contra, false, 1, 0.0f, 512, [] (Procesador& q) { q.e.faseAuto = false; });
    {
        const auto p = correrAuto (fs, contra, true, 1, 0.0f);
        const auto g = ganAuto (fs, contra.k, contra.t, contra.b, 0, p.s.l, p.lat, 2);
        const int r = (int) (0.005 * fs);
        const double antes = identico (p.s.l, contra.b, M40, 0, (int) contra.t[1] + M40 - r - 2);
        prueba (U ("PRECISIÓN: desde el tercer golpe, el bombo y el bajo suman en vez de restarse"), g.media > 4.0 && g.peor > 3.0 && p.cta.patron >= 13, g.texto() + U (" · ") + cuentaAuto (p.cta));
        prueba (U ("el primer golpe sale intacto (todavía no sabe nada) y el segundo empieza a girar 5 ms antes de su golpe"), antes == 0.0, "diferencia hasta ahí " + num (antes, 9));
        int porPatron = 0;
        double grados = 0.0, parte = 0.0;
        for (size_t j = 3; j < p.golpes.size(); ++j)
            if (p.golpes[j].autoModo == (int) skzb::FaseAuto::PATRON) { ++porPatron; grados += std::abs ((double) p.golpes[j].autoGrados); parte += (double) p.golpes[j].autoParte; }
        prueba (U ("el medidor cuenta qué hizo en cada golpe: por patrón, girado cerca de 180° casi toda la ventana"),
                porPatron >= 10 && grados / std::max (1, porPatron) > 140.0 && parte / std::max (1, porPatron) > 0.6,
                juce::String (porPatron) + U (" golpes por patrón · ") + num (grados / std::max (1, porPatron), 0) + U ("° · girado el ") + num (100.0 * parte / std::max (1, porPatron), 0) + U (" % de la ventana"));
        const double clic = clicAuto (fs, p.s.l, p.lat, secoP.s.l, secoP.lat, contra.b);
        prueba (U ("girar no hace clic (lo que aparece arriba de 2 kHz, contra el nivel del bajo)"), clic < -45.0, num (clic, 1) + " dB");
        guardarWav (carpeta.getChildFile ("escuchar-fase-auto.wav"), p.s.l, p.s.l, fs);
        // con otros tamaños de bloque
        const auto b64 = correrAuto (fs, contra, true, 1, 0.0f, 64), b1000 = correrAuto (fs, contra, true, 1, 0.0f, 1000);
        const double d = std::max (difMax (b64.s.l, p.s.l, 0, 0, (int) p.s.l.size()), difMax (b1000.s.l, p.s.l, 0, 0, (int) p.s.l.size()));
        prueba (U ("da lo mismo con bloques de 64, de 512 o de 1000"), d < 1.0e-5, "diferencia " + num (d, 9));
        // cero latencia
        const auto c = correrAuto (fs, contra, true, 0, 0.0f), ct = correrAuto (fs, contra, true, 0, 0.0f, 512, aTempo);
        const auto gc = ganAuto (fs, contra.k, contra.t, contra.b, 0, c.s.l, c.lat, 2), gt = ganAuto (fs, contra.k, contra.t, contra.b, 0, ct.s.l, ct.lat, 2);
        prueba (U ("CERO LATENCIA (10 ms, lo dispara el bombo): también suma desde el tercer golpe"), gc.media > 4.0 && gc.peor > 3.0 && c.lat == M10, gc.texto());
        prueba (U ("CERO LATENCIA a TEMPO (sin demora ninguna): suma, aunque el arranque de cada golpe se le escapa"), gt.media > 2.5 && gt.peor > 1.5 && ct.lat == 0, gt.texto());
        // cuánto gira
        const auto nada = correrAuto (fs, contra, true, 1, 0.0f, 512, [] (Procesador& q) { q.e.faseCuanto = 0.0f; }),
                   medio = correrAuto (fs, contra, true, 1, 0.0f, 512, [] (Procesador& q) { q.e.faseCuanto = 0.5f; });
        const auto g0 = ganAuto (fs, contra.k, contra.t, contra.b, 0, nada.s.l, nada.lat, 3), g5 = ganAuto (fs, contra.k, contra.t, contra.b, 0, medio.s.l, medio.lat, 3);
        // (en 0 % no queda clavado en 0 dB: mientras arranca cada nota, el par de 90° todavía se está acomodando)
        prueba (U ("CUÁNTO GIRA: en 0 % el bajo queda casi como entró y en 50 % gira la mitad"), std::abs (g0.media) < 0.8 && g5.media > 0.3 * g.media && g5.media < 0.9 * g.media,
                "0 %: " + num (g0.media, 2) + " dB \xc2\xb7 50 %: " + num (g5.media, 2) + " dB \xc2\xb7 100 %: " + num (g.media, 2) + " dB");
        // con el bombeo puesto (30 dB, solo los graves y todo): contra el mismo bombeo sin FASE AUTO
        for (const bool todo : { false, true })
        {
            auto pone = [todo] (Procesador& q) { q.e.todo = todo; };
            const auto sinA = correrAuto (fs, contra, false, 1, 30.0f, 512, [todo] (Procesador& q) { q.e.todo = todo; q.e.faseAuto = false; }), conA = correrAuto (fs, contra, true, 1, 30.0f, 512, pone);
            // (sin FASE AUTO la pista se demora 10 ms; con PRECISIÓN, 40)
            const auto gb = ganAuto (fs, contra.k, contra.t, sinA.s.l, sinA.lat, conA.s.l, conA.lat, 2);
            prueba (todo ? U ("con el bombeo puesto (baja TODO): suma en lo que el bombeo deja pasar") : U ("con el bombeo puesto (baja los GRAVES): suma en lo que el bombeo deja pasar"),
                    gb.media > 0.5 && gb.peor > -0.3, gb.texto() + U (" · ") + cuentaAuto (conA.cta));
        }
        // con el bajo corrido a mano para atrás (lo adelanta): el anticipo se achica eso, y tiene que seguir andando
        const auto corr = correrAuto (fs, contra, true, 1, 0.0f, 512, [] (Procesador& q) { Procesador::mover (*q.pCorrer, -5.0f); });
        const auto corrSin = correrAuto (fs, contra, false, 1, 0.0f, 512, [] (Procesador& q) { q.e.faseAuto = false; Procesador::mover (*q.pCorrer, -5.0f); });
        const auto gq = ganAuto (fs, contra.k, contra.t, corrSin.s.l, corrSin.lat, corr.s.l, corr.lat, 3);
        prueba (U ("con CORRER en −5 ms (el bajo adelantado) sigue decidiendo bien"), gq.media > 0.3 && gq.peor > -0.5, gq.texto() + U (" · ") + cuentaAuto (corr.cta));
    }

    // ── ya estaba en fase: no hay nada que ganar
    {
        const auto p = correrAuto (fs, enFase, true, 1, 0.0f);
        const double m = identico (p.s.l, enFase.b, M40, 0, (int) enFase.b.size());
        prueba (U ("si ya suman (el bajo en fase con el bombo), no toca: sale lo mismo que entró"), m == 0.0, "diferencia " + num (m, 9) + U (" · ") + cuentaAuto (p.cta));
    }

    // ── un oscilador libre: cada golpe lo agarra con otra fase (no hay patrón que aprender)
    {
        const auto p = correrAuto (fs, libre, true, 1, 0.0f), c = correrAuto (fs, libre, true, 0, 0.0f, 512, aTempo);
        const auto g = ganAuto (fs, libre.k, libre.t, libre.b, 0, p.s.l, p.lat, 1), gc = ganAuto (fs, libre.k, libre.t, libre.b, 0, c.s.l, c.lat, 1);
        prueba (U ("un bajo sostenido que no repite la fase (oscilador libre): lo sigue y suma, sin empeorar ningún golpe"), g.media > 1.0 && g.peor > -0.5 && p.cta.sigue >= 10,
                U ("PRECISIÓN ") + g.texto() + U (" · ") + cuentaAuto (p.cta));
        prueba (U ("lo mismo en CERO LATENCIA a TEMPO"), gc.media > 0.5 && gc.peor > -0.5, gc.texto());
        const double clic = clicAuto (fs, p.s.l, p.lat, libre.b, 0, libre.b);
        dato (U ("clics con el oscilador libre: ") + num (clic, 1) + " dB");
        const auto n = correrAuto (fs, libreNotas, true, 1, 0.0f), nc = correrAuto (fs, libreNotas, true, 0, 0.0f);
        const auto gn = ganAuto (fs, libreNotas.k, libreNotas.t, libreNotas.b, 0, n.s.l, n.lat, 1), gnc = ganAuto (fs, libreNotas.k, libreNotas.t, libreNotas.b, 0, nc.s.l, nc.lat, 1);
        prueba (U ("una nota nueva en cada golpe, cada vez con otra fase: la escucha y recién gira; nunca empeora"), gn.media > 0.3 && gn.peor > -0.5 && gnc.peor > -0.5,
                U ("PRECISIÓN ") + gn.texto() + U (" · CERO LATENCIA ") + gnc.texto() + U (" · ") + cuentaAuto (n.cta));
        dato (U ("la vuelta de la nota que midió: ") + num (n.periodo, 2) + U (" muestras con la nota nueva y ") + num (p.periodo, 2) + U (" con el oscilador libre (la de verdad, ") + num (fs / 55.0, 2) + ")");
    }

    // ── el bombeo que predice es el que después suena (la cuenta de más adelante contra lo que sale)
    // (un tono de 1 kHz bajando TODO: debajo del corte no hay nada, así que FASE AUTO no gira y lo que sale es el tono por el
    // bombeo. Se divide por la misma pista bajando solo 0,1 dB, que pasa por los mismos filtros.)
    for (const int dispara : { (int) skzb::DISPARA_TEMPO, (int) skzb::DISPARA_BOMBO })
    {
        Vec agudo (contra.k.size());
        for (size_t i = 0; i < agudo.size(); ++i) agudo[i] = (float) (0.5 * std::sin (2.0 * PI * 1000.0 * (double) i / fs));
        Cabezal cabs[2];
        std::unique_ptr<Procesador> ps[2];
        Salida ss[2];
        for (int v = 0; v < 2; ++v)
            ps[v] = nuevo (fs, 512, cabs[v], [dispara, v] (Procesador& q)
            {
                q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; q.e.dispara = dispara; q.e.todo = true; q.e.manual = true; q.e.forma = 3;
                q.e.puntos = skzb::formasDeFabrica()[3].p;
                Procesador::mover (*q.pBaja, v == 0 ? 30.0f : 0.1f);
            });
        Entrada e;
        e.izq = &agudo;
        e.lateral = &contra.k;
        const int M = ps[0]->motor.margen(), n1 = 512 * 80, mira = 512 * 30;
        for (int pos = 0; pos < n1; pos += 512)
            for (int v = 0; v < 2; ++v) tramo (*ps[v], cabs[v], pos, 512, e, ss[v]);
        // lo que dice ahora que va a quedar de la pista de acá en adelante (con el bombo: hasta donde ya conoce los disparos)
        const int cuantas = dispara == skzb::DISPARA_TEMPO ? mira : M - (int) (0.005 * fs) - 8;
        std::vector<float> g[2], gh[2];
        for (int v = 0; v < 2; ++v)
        {
            g[v].assign ((size_t) mira, 1.0f);
            gh[v].assign ((size_t) mira, 1.0f);
            ps[v]->motor.ganancias (ps[v]->motor.faseAuto().hora() - M, mira, 1, g[v].data(), gh[v].data());
        }
        for (int pos = n1; pos < n1 + mira; pos += 512)
            for (int v = 0; v < 2; ++v) tramo (*ps[v], cabs[v], pos, 512, e, ss[v]);
        double peor = 0.0;
        int miradas = 0;
        for (int i = 8; i < cuantas; ++i)
        {
            const double a = ss[0].l[(size_t) (n1 + i)], b = ss[1].l[(size_t) (n1 + i)];
            if (std::abs (b) < 0.2) continue;
            peor = std::max (peor, std::abs (a / b - (double) gh[0][(size_t) i] / (double) gh[1][(size_t) i]));
            ++miradas;
        }
        prueba (dispara == skzb::DISPARA_TEMPO ? U ("sabe de antemano cuánto va a bajar el bombeo a TEMPO (lo que predice es lo que después sale)")
                                               : U ("y con el bombeo disparado por el bombo, hasta donde ya lo oyó"),
                peor < 0.02 && miradas > cuantas / 3 && ps[0]->motor.faseAuto().hora() > 0, "diferencia " + num (peor, 4) + " en " + juce::String (miradas) + " muestras");
    }

    // ── con el bombo por el emisor: lo mismo que por la entrada lateral
    {
        Cabezal cE, cR, cL;
        auto E = nuevo (fs, 512, cE, [] (Procesador& q) { q.e.rol = Procesador::ROL_BOMBO; q.e.canal = 4; });
        auto R = nuevo (fs, 512, cR, [] (Procesador& q) { q.e.canal = 4; q.e.faseAuto = true; Procesador::mover (*q.pBaja, 0.0f); });
        Entrada eE, eR;
        eE.izq = &contra.k;
        eR.izq = &contra.b;
        Salida sE, sR;
        const int total = (int) contra.b.size();
        for (int pos = 0; pos < total; pos += 512)
        {
            const int n = std::min (512, total - pos);
            if ((pos / 512) % 2 == 0) { tramo (*E, cE, pos, n, eE, sE); tramo (*R, cR, pos, n, eR, sR); }
            else { tramo (*R, cR, pos, n, eR, sR); tramo (*E, cE, pos, n, eE, sE); }
        }
        const auto lateral = correrAuto (fs, contra, true, 1, 0.0f);
        const int D = R->retardoDelEmisor();
        const double dif = difMax (sR.l, lateral.s.l, D, 0, total - D);
        const auto g = ganAuto (fs, contra.k, contra.t, contra.b, 0, sR.l, R->getLatencySamples(), 2);
        prueba (U ("con el bombo por el emisor (40 ms + su retardo) da lo mismo que por la entrada lateral"), dif < 1.0e-6 && R->tardes.load() == 0 && R->getLatencySamples() == M40 + D,
                "diferencia " + num (dif, 9) + U (" · ") + g.texto() + U (" · la pista del bajo declara ") + num (1000.0 * R->getLatencySamples() / fs, 1) + U (" ms y la del bombo ")
                    + num (1000.0 * E->getLatencySamples() / fs, 1) + " ms");
    }

    // ── el tema de muestra (bajo rodante y notas largas) y lo que gasta
    {
        Sonido d;
        d.k = demo.bombo;
        for (int cual = 0; cual < 2; ++cual)
        {
            d.b = demo.bajo[(size_t) cual];
            Cabezal cab;
            auto ref = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pBaja, 0.0f); });
            Entrada e;
            e.izq = &d.b;
            e.lateral = &d.k;
            correr (*ref, cab, (int) d.b.size(), B512, e);
            d.t = golpesVistos (*ref);
            const auto p = correrAuto (fs, d, true, 1, 0.0f), c = correrAuto (fs, d, true, 0, 0.0f, 512, aTempo);
            const auto g = ganAuto (fs, d.k, d.t, d.b, 0, p.s.l, p.lat, 1), gc = ganAuto (fs, d.k, d.t, d.b, 0, c.s.l, c.lat, 1);
            prueba (cual == 0 ? U ("el tema de muestra, bajo rodante: no empeora ningún golpe") : U ("el tema de muestra, notas largas: no empeora ningún golpe"), g.peor > -0.5 && gc.peor > -0.5 && g.media > -0.05,
                    U ("PRECISIÓN ") + g.texto() + U (" · CERO LATENCIA ") + gc.texto() + U (" · ") + cuentaAuto (p.cta));
        }
    }
    // ── el bajo AL REVÉS del tema de muestra (arranca con el bombo, dado vuelta): FASE AUTO contra el mejor giro puesto a mano,
    //    medido por afuera (la medida del banco), y contra lo que dice el medidor de la ventana
    {
        Sonido d;
        d.k = demo.bombo;
        d.b = demo.bajo[2];
        {
            Cabezal cab;
            auto ref = nuevo (fs, 512, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; Procesador::mover (*q.pBaja, 0.0f); });
            Entrada e;
            e.izq = &d.b;
            e.lateral = &d.k;
            correr (*ref, cab, (int) d.b.size(), B512, e);
            d.t = golpesVistos (*ref);
        }
        auto medidor = [] (const CorridaAuto& c, float skzb::Golpe::* campo)
        {
            double s = 0.0;
            int n = 0;
            for (size_t i = 2; i < c.golpes.size(); ++i)
                if (c.golpes[i].vale) { s += (double) (c.golpes[i].*campo); ++n; }
            return n > 0 ? s / (double) n : 0.0;
        };
        struct Caso { const char* nombre; float baja; bool todo; };
        const Caso casos[] { { "sin bombeo", 0.0f, false }, { "bajando 30 dB los GRAVES", 30.0f, false }, { "bajando 30 dB TODO", 30.0f, true } };
        bool bien = true, medidorBien = true;
        juce::String resumen, resumenMedidor;
        for (const auto& k : casos)
        {
            auto base = [&k] (Procesador& q) { q.e.todo = k.todo; };
            const auto r0 = correrAuto (fs, d, false, 1, k.baja, 512, base);
            double mejorFijo = -100.0, medFijo = 0.0;
            float mejorGiro = 0.0f;
            for (int a = -180; a < 180; a += 15)
            {
                const float giro = (float) a;
                const auto rg = correrAuto (fs, d, false, 1, k.baja, 512, [&k, giro] (Procesador& q) { q.e.todo = k.todo; Procesador::mover (*q.pGiro, giro); });
                const auto g = ganAuto (fs, d.k, d.t, r0.s.l, r0.lat, rg.s.l, rg.lat, 2);
                if (g.media > mejorFijo) { mejorFijo = g.media; mejorGiro = giro; medFijo = medidor (rg, &skzb::Golpe::ahora); }
            }
            const auto ra = correrAuto (fs, d, true, 1, k.baja, 512, base), rc = correrAuto (fs, d, true, 0, k.baja, 512, base);
            const auto ga = ganAuto (fs, d.k, d.t, r0.s.l, r0.lat, ra.s.l, ra.lat, 2), gc = ganAuto (fs, d.k, d.t, r0.s.l, r0.lat, rc.s.l, rc.lat, 2);
            dato (U ("AL REVÉS, ") + U (k.nombre) + U (" · por afuera: el mejor giro a mano (") + num ((double) mejorGiro, 0) + U ("°) ") + num (mejorFijo, 2) + U (" dB · PRECISIÓN ") + num (ga.media, 2)
                  + U (" (peor ") + num (ga.peor, 2) + U (") · CERO LATENCIA ") + num (gc.media, 2) + U (" (peor ") + num (gc.peor, 2) + ")");
            dato (U ("      el medidor · sin girar ") + num (medidor (r0, &skzb::Golpe::ahora), 2) + U (" dB, dice que conviene ") + num (medidor (r0, &skzb::Golpe::conviene), 0) + U ("° y que daría ")
                  + num (medidor (r0, &skzb::Golpe::mejor), 2) + U (" · con ese giro a mano marca ") + num (medFijo, 2) + U (" · con PRECISIÓN marca ") + num (medidor (ra, &skzb::Golpe::ahora), 2)
                  + U (" (giró ") + num (medidor (ra, &skzb::Golpe::autoGrados), 0) + U ("°) · con CERO LATENCIA ") + num (medidor (rc, &skzb::Golpe::ahora), 2));
            bien = bien && ga.media > mejorFijo - 0.5 && gc.media > mejorFijo - 0.8;
            {   // el medidor de la ventana contra la medida de afuera: el giro que aconseja es el mejor de afuera (la vuelta se probó
                // de a 15°), con ese giro marca lo que prometió, y con FASE AUTO marca eso mismo
                double dif = medidor (r0, &skzb::Golpe::conviene) - (double) mejorGiro;
                while (dif > 180.0) dif -= 360.0;
                while (dif <= -180.0) dif += 360.0;
                const double promete = medidor (r0, &skzb::Golpe::mejor);
                medidorBien = medidorBien && std::abs (dif) < 12.0 && std::abs (medFijo - promete) < 0.3 && std::abs (medidor (ra, &skzb::Golpe::ahora) - promete) < 0.3;
                resumenMedidor += juce::String (resumenMedidor.isEmpty() ? "" : U (" · ")) + U (k.nombre) + U (": aconseja a ") + num (std::abs (dif), 1) + U ("° del mejor de afuera, promete ") + num (promete, 2)
                                  + U (" dB y con FASE AUTO marca ") + num (medidor (ra, &skzb::Golpe::ahora), 2);
            }
            resumen += juce::String (resumen.isEmpty() ? "" : U (" · ")) + U (k.nombre) + ": " + num (ga.media, 2) + U (" contra ") + num (mejorFijo, 2) + " dB";
        }
        prueba (U ("el bajo AL REVÉS del tema de muestra: FASE AUTO llega a lo que da el mejor giro puesto a mano"), bien, resumen);
        prueba (U ("…y el medidor de la ventana dice lo mismo que la medida de afuera"), medidorBien, resumenMedidor);
    }
    {
        // el gasto: una copia en PRECISIÓN con el tema de muestra, en bloques de 64 (lo más exigente): el promedio y los bloques
        // más caros, que son los que deciden un golpe (por patrón con el bajo rodante; siguiendo la nota con las notas largas)
        double gastoPeor = 0.0, golpePeor = 0.0, normal = 0.0;
        juce::String detalle;
        for (int cual = 0; cual < 2; ++cual)
        {
            Cabezal cab;
            auto p = nuevo (fs, 64, cab, [] (Procesador& q) { q.e.llega = Procesador::LLEGA_LATERAL; q.e.faseAuto = true; });
            const int total = (int) (20.0 * fs), nIn = p->getTotalNumInputChannels(), nOut = p->getTotalNumOutputChannels(), nMain = p->getMainBusNumInputChannels();
            juce::AudioBuffer<float> buf (juce::jmax (1, nIn, nOut), 64);
            juce::MidiBuffer midi;
            double suma = 0.0;
            std::vector<double> tiempos;
            tiempos.reserve ((size_t) (total / 64));
            for (int pos = 0; pos + 64 <= total; pos += 64)
            {
                for (int c = 0; c < buf.getNumChannels(); ++c)
                {
                    const Vec& v = c < nMain ? demo.bajo[(size_t) cual] : demo.bombo;
                    for (int i = 0; i < 64; ++i) buf.getWritePointer (c)[i] = v[(size_t) ((pos + i) % (int) v.size())];
                }
                cab.muestra = pos;
                const auto a = juce::Time::getHighResolutionTicks();
                p->processBlock (buf, midi);
                const double ms = 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - a);
                suma += ms;
                tiempos.push_back (ms);
            }
            std::sort (tiempos.begin(), tiempos.end());
            // (en 20 s hay 43 golpes: los 43 bloques más caros son los que deciden un golpe; se mira el del medio de esos y el peor)
            const double golpe = tiempos[tiempos.size() - 22], gasto = 100.0 * suma / (1000.0 * (double) total / fs);
            gastoPeor = std::max (gastoPeor, gasto);
            golpePeor = std::max (golpePeor, golpe);
            normal = tiempos[tiempos.size() / 2];
            detalle += (cual == 0 ? U ("bajo rodante: ") : U (" · notas largas: ")) + num (gasto, 2) + U (" %, decidir un golpe ") + num (golpe, 3) + U (" ms, el peor bloque ") + num (tiempos.back(), 3) + " ms";
           #if SKZ_FA_MIDE
            {
                const auto& m = p->motor.faseAuto().medida;
                const double g = std::max (1, p->motor.faseAuto().cuenta().golpes);
                dato ((cual == 0 ? U ("bajo rodante") : U ("notas largas")) + U (", por golpe (ms): al golpe ") + num (m.golpe / g, 3) + U (" · seguir ") + num (m.seguir / g, 3) + U (" · período ") + num (m.periodo / g, 3)
                      + U (" · evaluar ") + num (m.evaluar / g, 3) + U (" · bombeo ") + num (m.bombeo / g, 3) + U (" · puntuar ") + num (m.puntuar / g, 3) + U (" · vigía y escucha ") + num (m.vigia / g, 3));
            }
           #endif
        }
        const double bloqueMs = 1000.0 * 64.0 / fs;
        prueba (U ("prendida gasta menos del 4 % de un núcleo"), gastoPeor < 4.0, num (gastoPeor, 2) + " %");
        prueba (U ("el bloque más caro (cuando decide un golpe) entra holgado en un bloque de 64 muestras (1,33 ms)"), golpePeor < 0.5 * bloqueMs,
                detalle + U (" · un bloque normal, ") + num (normal, 3) + U (" ms · el bloque dura ") + num (bloqueMs, 2) + " ms");
    }

    // ── otras frecuencias de muestreo
    for (const double f : { 44100.0, 96000.0 })
    {
        const auto x = sonidoAuto (f, 10, 0);
        const auto p = correrAuto (f, x, true, 1, 0.0f);
        const auto g = ganAuto (f, x.k, x.t, x.b, 0, p.s.l, p.lat, 2);
        prueba (U ("a ") + num (f / 1000.0, 1) + U (" kHz hace lo mismo (40 ms de demora)"), g.media > 4.0 && g.peor > 3.0 && p.lat == juce::roundToInt (0.040 * f), g.texto());
    }
}

// ───────────────────────── los casos del banco, por el plugin (--banco <carpeta>) ─────────────────────────
// Cada subcarpeta trae bombo.wav y bajo.wav (los escribe banco/para_cpp.py con los mismos sonidos de la tanda 0). Acá se pasan
// por el plugin sin FASE AUTO, en CERO LATENCIA y en PRECISIÓN, sin bombeo y con bombeo (30 dB en los graves, lo dispara el
// bombo), y se escriben los WAV de lo que sale + corrida.json con las demoras. La medida la hace banco/medir_cpp.py, con la
// misma cuenta de la tanda.
void correrBanco (const juce::File& carpeta)
{
    auto subs = carpeta.findChildFiles (juce::File::findDirectories, false);
    subs.sort();
    for (const auto& sub : subs)
    {
        Wav k, b;
        if (! leerWav (sub.getChildFile ("bombo.wav"), k) || ! leerWav (sub.getChildFile ("bajo.wav"), b)) continue;
        const double fs = k.fs;
        Sonido x;
        x.k = k.l;
        x.b = b.l;
        x.b.resize (x.k.size(), 0.0f);
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        juce::String linea = sub.getFileName() + ":";
        for (const bool bombeo : { false, true })
            for (int modo = -1; modo <= 2; ++modo)   // −1 sin FASE AUTO · 0 cero latencia a TEMPO (sin demora) · 1 precisión · 2 cero latencia con el bombo (10 ms)
            {
                if (bombeo && modo == 0) continue;   // (el bombeo del banco lo dispara el bombo: a TEMPO no se compara)
                const auto r = correrAuto (fs, x, modo >= 0, modo == 1 ? 1 : 0, bombeo ? 30.0f : 0.0f, 512, [modo] (Procesador& q) { if (modo == 0) q.e.dispara = skzb::DISPARA_TEMPO; });
                const juce::String nombre = juce::String (bombeo ? "bombeo" : "sin-bombeo") + (modo < 0 ? "-sin" : modo == 0 ? "-cero" : modo == 1 ? "-precision" : "-cero10");
                guardarWav (sub.getChildFile ("sale-" + nombre + ".wav"), r.s.l, r.s.l, fs);
                juce::DynamicObject::Ptr c = new juce::DynamicObject();
                c->setProperty ("latencia", r.lat);
                c->setProperty ("golpes", r.cta.golpes); c->setProperty ("patron", r.cta.patron); c->setProperty ("sigue", r.cta.sigue); c->setProperty ("nada", r.cta.nada);
                c->setProperty ("escucha", r.cta.escucha); c->setProperty ("rapida", r.cta.rapida); c->setProperty ("vigia", r.cta.vigia);
                c->setProperty ("gasto", r.gasto);
                o->setProperty (nombre, juce::var (c.get()));
                if (modo >= 0) linea += "  " + nombre + " [" + juce::String (r.cta.patron) + "p " + juce::String (r.cta.sigue) + "s " + juce::String (r.cta.nada) + "n " + juce::String (r.cta.vigia) + "v]";
            }
        sub.getChildFile ("corrida.json").replaceWithText (juce::JSON::toString (juce::var (o.get())));
        dice (linea);
    }
}

// ───────────────────────── la nota del bombo ─────────────────────────
// Un bombo hecho acá: un seno que arranca en «desde» y cae hasta «hz» (en «cae» segundos), con su apagado.
struct BomboHecho { double hz = 50.0, desde = 200.0, cae = 0.012, dura = 0.18, sucio = 0.0, segundo = 0.0, platos = 0.0, continua = 0.0; };
Vec hacerBombos (double fs, double cada, int cuantos, const BomboHecho& b)
{
    const int paso = juce::roundToInt (cada * fs);
    Vec v ((size_t) (paso * cuantos), 0.0f);
    juce::Random azar (5);
    for (int g = 0; g < cuantos; ++g)
    {
        double fase = 0.0;
        for (int i = 0; i < paso; ++i)
        {
            const double t = (double) i / fs;
            fase += 2.0 * PI * (b.hz + (b.desde - b.hz) * std::exp (-t / b.cae)) / fs;
            double x = (std::sin (fase) + b.segundo * std::sin (2.0 * fase)) * std::exp (-t / b.dura) * std::min (1.0, (double) (paso - i) / (0.002 * fs));
            if (b.sucio > 0.0) x = std::tanh (b.sucio * x);
            x += b.platos * (2.0 * azar.nextDouble() - 1.0) * std::exp (-std::fmod (t, 0.125) / 0.02) + b.continua;
            v[(size_t) (g * paso + i)] = (float) (0.7 * x);
        }
    }
    return v;
}

// Lo que dice el plugin puesto en EL BOMBO después de oír «v», con la ventana mirando 30 veces por segundo (o recién al final)
skzb::NotaBombo::Nota notaDe (double fs, const Vec& v, const std::vector<int>& bloques, bool alFinal = false, bool sonando = true, double callado = 0.0)
{
    Cabezal cab;
    cab.sonando = sonando;
    auto p = nuevo (fs, *std::max_element (bloques.begin(), bloques.end()), cab, [] (Procesador& q) { q.e.rol = Procesador::ROL_BOMBO; });
    Vec todo = v;
    todo.resize (v.size() + (size_t) (callado * fs), 0.0f);
    Entrada e;
    e.izq = &todo;
    Salida s;
    juce::int64 pos = 0, mira = 0;
    for (size_t k = 0; pos < (juce::int64) todo.size(); ++k)
    {
        const int n = (int) std::min<juce::int64> (bloques[k % bloques.size()], (juce::int64) todo.size() - pos);
        s.l.clear(); s.r.clear();
        tramo (*p, cab, pos, n, e, s);
        pos += n;
        if (! alFinal && pos - mira > (juce::int64) (fs / 30.0)) { mira = pos; p->notaBombo.mirar(); }
    }
    p->notaBombo.mirar();
    return p->notaBombo.nota();
}

juce::String letra (int midi)
{
    static const char* const N[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return N[((midi % 12) + 12) % 12];
}
juce::String notaTexto (const skzb::NotaBombo::Nota& n)
{
    if (! n.hay) return n.sorda ? "sin nota clara" : "nada";
    return letra (n.midi) + " " + num (n.hz, 2) + " Hz, " + num (n.cents, 1) + " cents, firme " + num (n.firme, 2) + ", clara " + num (n.clara, 2) + ", " + juce::String (n.golpes) + " golpes";
}

void probarNota (double fs)
{
    titulo ("La nota del bombo (con el plugin de emisor)");
    auto hz = [] (double midi) { return 440.0 * std::exp2 ((midi - 69.0) / 12.0); };
    const std::vector<int> bloques { 512 };
    {   // las notas donde viven los bombos, de B0 a C3, también corridas 30 cents
        double peor = 0.0;
        int bien = 0, cuantas = 0;
        juce::String mal;
        for (int m = 23; m <= 48; ++m)
            for (const double corrida : { 0.0, 0.3, -0.3 })
            {
                const double f = hz (m + corrida);
                const auto n = notaDe (fs, hacerBombos (fs, 60.0 / 128.0, 5, { f, 4.0 * f }), bloques);
                const double dif = n.hay ? 1200.0 * std::log2 (n.hz / f) : 999.0;
                const bool ok = n.hay && n.midi == m && std::abs (n.cents - 100.0 * corrida) < 10.0 && n.firme >= skzb::NotaBombo::FIRME;
                ++cuantas;
                if (ok) ++bien;
                else if (mal.length() < 300) mal << " | " << letra (m) << " " << num (corrida, 1) << " -> " << notaTexto (n);
                if (std::abs (dif) > std::abs (peor)) peor = dif;
            }
        prueba (U ("dice la nota y cuánto se corre, en ") + juce::String (cuantas) + U (" bombos de 31 a 131 Hz, justos y corridos 30 cents"), bien == cuantas,
                juce::String (bien) + " de " + juce::String (cuantas) + ", lo peor " + num (peor, 1) + " cents" + mal);
    }
    const double F = hz (29), Gs = hz (32);
    {
        juce::String det;
        bool bien = true;
        for (const double q : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            const auto n = notaDe (q, hacerBombos (q, 60.0 / 128.0, 4, { F, 4.0 * F }), q > 90000.0 ? std::vector<int> { 2048 } : std::vector<int> { 1, 64, 333, 1024, 17 });
            bien = bien && n.hay && n.midi == 29 && std::abs (n.cents) < 10.0;
            det << num (q / 1000.0, 1) << "k " << letra (n.midi) << " " << num (n.cents, 1) << "  ";
        }
        prueba (U ("da lo mismo a 44,1, 48, 88,2, 96 y 192 kHz, y con bloques de cualquier tamaño"), bien, det.trim());
    }
    struct Caso { const char* nombre; BomboHecho b; double cada; };
    const Caso casos[] {
        { "un bombo muy distorsionado", { F, 220.0, 0.015, 0.25, 8.0 }, 0.43 },
        { "un bombo con un armónico de arriba más fuerte que la nota", { F, 220.0, 0.015, 0.25, 0.0, 1.1 }, 0.43 },
        { "un bombo con platos encima", { F, 180.0, 0.012, 0.18, 0.0, 0.0, 0.5 }, 0.46875 },
        { "un bombo con la onda corrida del cero", { F, 180.0, 0.012, 0.18, 0.0, 0.0, 0.0, 0.2 }, 0.46875 },
        { "un bombo largo, que se pisa con el que sigue (808)", { F, 160.0, 0.02, 0.9 }, 0.46875 },
        { "un bombo corto (60 ms)", { F, 180.0, 0.008, 0.06 }, 0.46875 },
        { "bombos seguidos, en corcheas a 150 BPM", { F, 180.0, 0.01, 0.12 }, 0.2 },
        { "un bombo de caída lenta, que igual termina en la nota", { F, 200.0, 0.035, 0.3 }, 0.46875 } };
    for (const auto& c : casos)
    {
        const auto n = notaDe (fs, hacerBombos (fs, c.cada, 8, c.b), bloques);
        prueba (U (c.nombre) + U (": la nota es F"), n.hay && n.midi == 29 && std::abs (n.cents) < 25.0 && n.firme >= skzb::NotaBombo::MAS_O_MENOS, notaTexto (n));
    }
    {
        const auto n = notaDe (fs, hacerBombos (fs, 0.5, 4, { 40.0, 95.0, 0.22, 0.3 }), bloques);
        prueba (U ("un bombo que cae todo el tiempo y no se queda en ningún lado: no lo da por seguro y dice por dónde va"), n.hay && n.firme < skzb::NotaBombo::FIRME && n.desde > n.hasta + 15.0f,
                notaTexto (n) + ", de " + num (n.desde, 0) + " a " + num (n.hasta, 0) + " Hz");
    }
    {
        const auto uno = notaDe (fs, hacerBombos (fs, 0.46875, 1, { F, 4.0 * F }), bloques, false, false, 0.3);
        prueba (U ("con un solo bombo, tirado con el tema parado, ya la dice"), uno.hay && uno.midi == 29 && uno.golpes == 1, notaTexto (uno));
        auto v = hacerBombos (fs, 0.46875, 4, { F, 4.0 * F });
        const auto otro = hacerBombos (fs, 0.46875, 2, { Gs, 4.0 * Gs });
        v.insert (v.end(), otro.begin(), otro.end());
        const auto n = notaDe (fs, v, bloques, false, true, 0.5);
        prueba (U ("si cambia el bombo (de F a G#), al segundo golpe ya dice el nuevo"), n.hay && n.midi == 32, notaTexto (n));
        auto w = hacerBombos (fs, 0.46875, 4, { F, 4.0 * F });
        const auto suelto = hacerBombos (fs, 0.46875, 1, { 90.0, 300.0 });
        w.insert (w.end(), suelto.begin(), suelto.end());
        const auto m = notaDe (fs, w, bloques, false, true, 0.5);
        prueba (U ("un solo golpe distinto no la mueve"), m.hay && m.midi == 29, notaTexto (m));
        const auto tarde = notaDe (fs, hacerBombos (fs, 0.46875, 4, { F, 4.0 * F }), bloques, true, true, 20.0);
        prueba (U ("con la ventana cerrada mientras sonaba y abierta 20 segundos después de parar, todavía la dice"), tarde.hay && tarde.midi == 29, notaTexto (tarde));
    }
    {
        const auto nada = notaDe (fs, Vec ((size_t) (3.0 * fs), 0.0f), bloques), platos = notaDe (fs, hacerBombos (fs, 0.5, 6, { F, 4.0 * F, 0.012, 1.0e-5, 0.0, 0.0, 0.8 }), bloques);
        Vec ruido ((size_t) (2.0 * fs), 0.0f);   // un golpe de puro ruido: se oye, pero no tiene nota
        juce::Random azar (9);
        for (size_t i = 0; i < ruido.size(); ++i) ruido[i] = (float) (0.6 * (2.0 * azar.nextDouble() - 1.0) * std::exp (-std::fmod ((double) i / fs, 0.5) / 0.05));
        const auto sordo = notaDe (fs, ruido, bloques);
        prueba (U ("un golpe de puro ruido: dice que no tiene nota clara"), ! sordo.hay && sordo.sorda, notaTexto (sordo));
        auto cola = hacerBombos (fs, 0.5, 4, { F, F, 0.01, 0.6 });   // el mismo golpe de ruido con una cola limpia, pero cien veces más bajita
        for (size_t i = 0; i < cola.size(); ++i) cola[i] = 0.01f * cola[i] + ruido[i];
        const auto engano = notaDe (fs, cola, bloques);
        prueba (U ("un golpe de ruido con una cola bajita afinada: no la da por segura"), ! engano.hay || engano.firme < skzb::NotaBombo::FIRME, notaTexto (engano));
        prueba (U ("con silencio no inventa una nota"), ! nada.hay && ! nada.sorda, notaTexto (nada));
        prueba (U ("con platos solos (sin bombo) no inventa una nota segura"), ! platos.hay || platos.firme < skzb::NotaBombo::FIRME, notaTexto (platos));
    }
    {   // lo que le cuesta: al audio, por segundo de sonido; a la ventana, por golpe
        skzb::NotaBombo nb;
        nb.preparar (fs);
        const auto v = hacerBombos (fs, 0.46875, 40, { F, 4.0 * F });
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        double ventana = 0.0, peor = 0.0;
        for (size_t i = 0; i + 512 <= v.size(); i += 512)
        {
            nb.entra (v.data() + i, 512);
            if ((i / 512) % 3 != 0) continue;
            const double a = juce::Time::getMillisecondCounterHiRes();
            nb.mirar();
            const double d = juce::Time::getMillisecondCounterHiRes() - a;
            ventana += d;
            peor = std::max (peor, d);
        }
        const double audio = (juce::Time::getMillisecondCounterHiRes() - t0 - ventana) / ((double) v.size() / fs);
        prueba (U ("gasta poco: menos del 0,3 % de un núcleo en el audio y menos de 15 ms por golpe en la ventana"), audio < 3.0 && peor < 15.0,
                num (audio / 10.0, 3) + " % en el audio, " + num (ventana / 40.0, 2) + " ms por golpe, el peor " + num (peor, 2) + " ms");
    }
}

// --nota <carpeta>: bombos de verdad. Si el archivo se llama «algo__F#__loquesea.wav», compara con esa nota.
void medirNotas (const juce::File& carpeta)
{
    titulo ("La nota de bombos de verdad");
    auto lista = carpeta.findChildFiles (juce::File::findFiles, true, "*.wav");
    lista.sort();
    int firmes = 0, firmesBien = 0, conEtiqueta = 0, bien = 0, cerca = 0;
    for (const auto& a : lista)
    {
        Wav w;
        if (! leerWav (a, w)) { dato ("no se pudo leer " + a.getFileName()); continue; }
        // como en un tema a 128 BPM: cuatro veces, cortado donde entra el que sigue
        const auto paso = (size_t) (w.fs * 60.0 / 128.0);
        Vec v (paso * 4, 0.0f);
        for (size_t i = 0; i < v.size(); ++i)
            if (const size_t j = i % paso; j < w.l.size()) v[i] = 0.5f * (w.l[j] + w.r[j]);
        const auto n = notaDe (w.fs, v, { 512 });
        const auto partes = juce::StringArray::fromTokens (a.getFileNameWithoutExtension().replace ("__", "|"), "|", {});
        juce::String dif;
        if (partes.size() >= 3 && n.hay)
        {
            int pc = juce::String ("C D EF G A B").indexOfChar (partes[1][0]);
            if (partes[1].contains ("#") || partes[1].contains ("sharp")) ++pc; else if (partes[1].endsWith ("b")) --pc;
            double d = std::fmod ((double) n.midi + n.cents / 100.0 - pc + 606.0, 12.0) - 6.0;
            ++conEtiqueta;
            const bool ok = std::abs (d) <= 0.5;
            if (ok) ++bien;
            if (std::abs (d) <= 1.0) ++cerca;
            if (n.firme >= skzb::NotaBombo::FIRME) { ++firmes; if (ok) ++firmesBien; }
            dif = "etiqueta " + partes[1] + ", dif " + num (d, 2);
        }
        dice (a.getFileName().substring (0, 60).paddedRight (' ', 62) + notaTexto (n) + "  " + dif);
    }
    dice (U ("con etiqueta ") + juce::String (conEtiqueta) + U (" · a menos de medio semitono ") + juce::String (bien) + U (" · a menos de uno ") + juce::String (cerca)
          + U (" · firmes ") + juce::String (firmes) + U (", de esos bien ") + juce::String (firmesBien));
}

// ───────────── la foto del FIX, antes de viajar ─────────────
// (La misma cuenta de SKZ GRAVITY: el buzón corre en un plan que se queda corto arriba de unos 400 KB.)
void probarFotoDelFix (const juce::File& carpeta)
{
    titulo ("La foto del FIX");
    std::thread ([&]   // en un hilo aparte, como en el plugin
    {
        const auto dir = carpeta.getChildFile ("fix-fotos");
        dir.createDirectory();
        auto guardarPng = [] (const juce::Image& img, const juce::File& f)
        {
            f.deleteFile();
            juce::FileOutputStream o (f);
            return o.openedOk() && juce::PNGImageFormat().writeImageToStream (img, o);
        };
        juce::Random azar (8);
        juce::Image grande (juce::Image::RGB, 1600, 1000, false, juce::SoftwareImageType());   // lo peor para un PNG: puro ruido
        {
            juce::Image::BitmapData d (grande, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < d.height; ++y)
                for (int x = 0; x < d.width; ++x) d.setPixelColour (x, y, juce::Colour ((juce::uint32) azar.nextInt() | 0xff000000u));
        }
        const auto fg = dir.getChildFile ("grande.png");
        guardarPng (grande, fg);
        const auto antes = fg.getSize();
        juce::MemoryBlock m;
        const bool va = skz::soporte::fotoParaMandar (fg, m);
        const bool esPng = m.getSize() > 8 && std::memcmp (m.getData(), "\x89PNG", 4) == 0;
        prueba (U ("una foto pesada se achica a menos de 400 KB y la guardada queda igual"), va && esPng && m.getSize() <= skz::soporte::FOTO_LIVIANA && fg.getSize() == antes,
                juce::String (antes / 1024) + " KB a " + juce::String ((int) (m.getSize() / 1024)) + " KB");
        juce::Image chica (juce::Image::RGB, 1100, 620, true, juce::SoftwareImageType());
        {
            juce::Graphics g (chica);
            g.fillAll (juce::Colour (0xff0d0e12));
            g.setColour (juce::Colour (0xfff7a400));
            for (int i = 0; i < 40; ++i) g.fillRect (azar.nextInt (1000), azar.nextInt (560), 20 + azar.nextInt (90), 4 + azar.nextInt (50));
        }
        const auto fc = dir.getChildFile ("chica.png");
        guardarPng (chica, fc);
        juce::MemoryBlock enDisco, viaja;
        fc.loadFileAsData (enDisco);
        prueba (U ("una foto liviana viaja tal cual"), skz::soporte::fotoParaMandar (fc, viaja) && viaja == enDisco, juce::String (fc.getSize() / 1024) + " KB");
    }).join();
}

int main (int argc, char** argv)
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (juce::String::fromUTF8 (argv[i]));
    juce::String vst3;
    if (const int i = args.indexOf ("--vst3"); i >= 0 && i + 1 < args.size()) { vst3 = args[i + 1]; args.removeRange (i, 2); }
    juce::String medir;
    if (const int i = args.indexOf ("--medir"); i >= 0 && i + 1 < args.size()) { medir = args[i + 1]; args.removeRange (i, 2); }
    juce::String banco;
    if (const int i = args.indexOf ("--banco"); i >= 0 && i + 1 < args.size()) { banco = args[i + 1]; args.removeRange (i, 2); }
    juce::String notas;
    if (const int i = args.indexOf ("--nota"); i >= 0 && i + 1 < args.size()) { notas = args[i + 1]; args.removeRange (i, 2); }
    const juce::File carpeta (args.size() > 0 ? args[0] : juce::String ("C:\\dev\\skzb-pruebas"));
    carpeta.createDirectory();
    // nada de lo guardado en la PC se lee ni se toca
    ponerEntorno ("SKZ_BINARY_CARPETA", carpeta.getChildFile ("ajustes-de-prueba").getFullPathName());
    ponerEntorno ("SKZ_CAPTURA", "prueba");
    for (const char* v : { "SKZ_ROL", "SKZ_LLEGA", "SKZ_FORMA", "SKZ_RITMO", "SKZ_DISPARA", "SKZ_LFO", "SKZ_MANUAL", "SKZ_MUDO", "SKZ_COMO_PLUGIN", "SKZ_AVANZADO", "SKZ_IDIOMA", "SKZ_FASE_AUTO", "SKZ_FASE_MODO", "SKZ_FASE_CUANTO", "SKZ_BOMBO_HZ" }) ponerEntorno (v, "");

    juce::ScopedJuceInitialiser_GUI juceVivo;
    const double fs = 48000.0;
    skzb::Demo demo;
    demo.hacer (fs);
    if (medir.isNotEmpty())   // solo medir con sonidos de verdad: no corre las pruebas
    {
        dice ("SKZ BINARY " + juce::String (SKZ_VERSION) + U (" · medición con sonidos de verdad · ") + juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M"));
        medirCarpeta (juce::File (medir));
        carpeta.getChildFile ("medicion.txt").replaceWithText (informe.joinIntoString ("\n") + "\n");
        return 0;
    }
    if (banco.isNotEmpty())   // los casos del banco de la fase, por el plugin: no corre las pruebas
    {
        dice ("SKZ BINARY " + juce::String (SKZ_VERSION) + U (" · los casos del banco por el plugin · ") + juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M"));
        correrBanco (juce::File (banco));
        return 0;
    }
    if (notas.isNotEmpty())   // la nota de bombos de verdad: no corre las pruebas
    {
        medirNotas (juce::File (notas));
        carpeta.getChildFile ("notas.txt").replaceWithText (informe.joinIntoString ("\n") + "\n");
        return 0;
    }
    dice ("SKZ BINARY " + juce::String (SKZ_VERSION) + U (" · pruebas del motor · ") + juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M"));
    if (args.contains ("--actualizar"))   // lo que hace el botón ACTUALIZAR por adentro, contra un servidor de esta PC (herramientas\\probar_servidores.py)
    {
        const int d = args.indexOf ("--desde");   // --desde 0.3.1: como si la instalada fuera esa
        const auto n = skz::soporte::buscar (d >= 0 && d + 1 < args.size() ? args[d + 1] : juce::String (SKZ_VERSION));
        juce::String error;
        const auto bajado = n.hay ? skz::soporte::bajarInstalador (n, error) : juce::File();
        dice ("conexion=" + juce::String ((int) n.conexion) + " estado=" + juce::String (n.estado) + " firmada=" + juce::String ((int) n.firmada) + " hay=" + juce::String ((int) n.hay) + " version=" + n.version
              + " bajado=" + (bajado.existsAsFile() ? bajado.getFullPathName() : "no") + " error=" + error);
        return 0;
    }
    if (args.contains ("--solo-auto"))   // para trabajar en FASE AUTO sin esperar todo lo demás (no vale como corrida)
    {
        probarFaseAuto (fs, demo, carpeta);
        dice ({});
        dice (fallas == 0 ? U ("FASE AUTO: todo bien · ") + juce::String (hechas) + " pruebas" : "FALLARON " + juce::String (fallas) + " de " + juce::String (hechas));
        carpeta.getChildFile ("informe-auto.txt").replaceWithText (informe.joinIntoString ("\n") + "\n");
        return fallas == 0 ? 0 : 1;
    }
    if (args.contains ("--solo-nota"))   // para trabajar en la nota del bombo sin esperar todo lo demás (no vale como corrida)
    {
        probarNota (fs);
        dice (fallas == 0 ? U ("LA NOTA: todo bien · ") + juce::String (hechas) + " pruebas" : "FALLARON " + juce::String (fallas) + " de " + juce::String (hechas));
        return fallas == 0 ? 0 : 1;
    }
    if (args.contains ("--solo-clics"))   // para buscar un clic sin esperar todo lo demás (no vale como corrida)
    {
        probarSinClics (fs);
        carpeta.getChildFile ("informe-clics.txt").replaceWithText (informe.joinIntoString ("\n") + "\n");
        return fallas == 0 ? 0 : 1;
    }

    probarBombeoSolo (fs, demo);
    probarLfo (fs);
    probarVisorParejo (fs);
    probarRegla (fs);
    probarFaseAuto (fs, demo, carpeta);
    probarLatenciaYApagado (fs, demo);
    probarFormas (fs, demo, true);
    probarTempoYMidi (fs);
    probarManual (fs, carpeta, demo);
    probarEmisor (fs, demo, carpeta);
    probarNota (fs);
    probarBloques (fs, demo, carpeta);
    probarGiroYCorrer (fs);
    probarAguja (fs, demo);
    probarGuardar (fs, demo);
    probarSinClics (fs);
    probarQueSeOiga (fs, demo);
    probarMonoYOtras (carpeta);
    probarFotoDelFix (carpeta);
    probarGasto (fs, demo);
   #if JUCE_PLUGINHOST_VST3
    if (vst3.isNotEmpty()) probarVst3 (juce::File (vst3), fs, demo);
   #endif

    dice ({});
    dice (fallas == 0 ? U ("TODO BIEN · ") + juce::String (hechas) + " pruebas" : "FALLARON " + juce::String (fallas) + " de " + juce::String (hechas));
    carpeta.getChildFile ("informe.txt").replaceWithText (informe.joinIntoString ("\n") + "\n");
    return fallas == 0 ? 0 : 1;
}
