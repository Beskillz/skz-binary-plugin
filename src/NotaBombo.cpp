#include "NotaBombo.h"
#include <algorithm>
#include <cmath>

namespace skzb
{
namespace
{
    constexpr double PI_N = 3.14159265358979323846;
    constexpr double VENTANA = 0.045, VUELTA_MAX = 0.040, VUELTA_MIN = 0.0045, PASO = 0.005;   // segundos: de 25 a 220 Hz
    constexpr double LARGO_MAX = 0.8, PUA = 0.03;      // lo más largo que se mira de un golpe · lo que dura la púa (no cuenta)
    constexpr double GRAVE_HZ = 25.0, GRILLA = 5.0, ANCHO = 35.0, CERCA = 60.0;                // el mapa de alturas, en cents
    constexpr double CLARO = 0.8;                       // cuánto tiene que parecerse una vuelta a la siguiente para creerle (con 0,7 y 0,6 acertaba menos)
    constexpr int NMAPA = 797;                          // de 25 a 250 Hz
    double aCents (double hz) { return 1200.0 * std::log2 (hz / GRAVE_HZ); }
    double aHz (double cents) { return GRAVE_HZ * std::exp2 (cents / 1200.0); }
}

void NotaBombo::Filtro::poner (bool alto, double fc, double q, double fs)
{
    const double v = 2.0 * PI_N * fc / fs, c = std::cos (v), al = std::sin (v) / (2.0 * q), a0 = 1.0 + al;
    b0 = (alto ? 1.0 + c : 1.0 - c) * 0.5 / a0;
    b1 = (alto ? -(1.0 + c) : 1.0 - c) / a0;
    b2 = b0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - al) / a0;
    z1 = z2 = 0.0;
}

NotaBombo::NotaBombo() : anillo (new std::atomic<float>[(size_t) N]), y ((size_t) N, 0.0f), mapa ((size_t) NMAPA, 0.0)
{
    for (int i = 0; i < N; ++i) anillo[(size_t) i].store (0.0f, std::memory_order_relaxed);
    preparar (48000.0);
}

void NotaBombo::preparar (double fs)
{
    if (! (fs > 1000.0)) fs = 48000.0;
    cadaCuantas = std::max (1, (int) std::lround (fs / 3000.0));
    filtros[0].poner (true, 20.0, 0.70710678, fs);      // sin lo que no se escucha (ni la continua)
    filtros[1].poner (false, 300.0, 0.54119610, fs);    // un paso bajo de cuarto orden: deja afuera los platos y las puntas de la distorsión
    filtros[2].poner (false, 300.0, 1.30656296, fs);
    cuenta = 0;
    quietoMax = (int) std::lround (fs / cadaCuantas);   // un segundo
    quieto = quietoMax;
    frecuencia.store (fs / cadaCuantas);
    tanda.fetch_add (1, std::memory_order_release);
}

void NotaBombo::entra (const float* mono, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const double v = filtros[2].paso (filtros[1].paso (filtros[0].paso ((double) mono[i])));
        if (++cuenta < cadaCuantas) continue;
        cuenta = 0;
        quieto = std::abs (v) > 0.001 ? 0 : std::min (quieto + 1, quietoMax);
        if (quieto >= quietoMax) continue;              // más de un segundo callado: no pisa los últimos golpes con silencio
        anillo[(size_t) (w & MASCARA)].store ((float) v, std::memory_order_relaxed);
        ++w;
    }
    escrito.store (w, std::memory_order_release);
}

// ───────────── la ventana ─────────────
bool NotaBombo::mirar()
{
    const int t = tanda.load (std::memory_order_acquire);
    const i64 hasta = escrito.load (std::memory_order_acquire);
    if (t != tandaVista)                                // cambió la placa o la frecuencia: se sigue desde acá (la nota de antes queda)
    {
        const bool primera = tandaVista == 0;
        tandaVista = t;
        f = frecuencia.load();
        largoBloque = std::max (1, (int) std::lround (0.0025 * f));
        llevo = 0;
        picoBloque = 0.0f;
        bloques.fill (0.0f);
        nBloque = 0;
        adentro = false;
        picoReciente = 0.0f;
        if (! primera) leido = hasta;
    }
    huboGolpe = false;
    leido = std::max (leido, hasta - (i64) N * 3 / 4);  // si la ventana estuvo cerrada: lo último que haya (lejos de donde se está escribiendo)
    for (; leido < hasta; ++leido)
    {
        const float v = anillo[(size_t) (leido & MASCARA)].load (std::memory_order_relaxed);
        y[(size_t) (leido & MASCARA)] = v;
        picoBloque = std::max (picoBloque, std::abs (v));
        if (++llevo >= largoBloque) pasoBloque();
    }
    return huboGolpe;
}

// Cada 2,5 ms: ¿arrancó un golpe, o terminó el que estaba?
void NotaBombo::pasoBloque()
{
    const i64 aca = leido + 1;                          // justo después de la última muestra del bloque
    bloques[(size_t) (nBloque & 63)] = picoBloque;
    picoBloque = 0.0f;
    llevo = 0;
    auto nivel = [this] (int atras)                     // el nivel de hace «atras» bloques, mirando 20 ms: a 30 Hz no tiembla
    {
        float m = 0.0f;
        for (int j = atras; j < atras + 8; ++j) if (nBloque - j >= 0) m = std::max (m, bloques[(size_t) ((nBloque - j) & 63)]);
        return m;
    };
    const float ahora = nivel (0);
    const float antes = std::min (nivel (9), nivel (14));
    ++nBloque;
    picoReciente *= 0.9992f;                            // se olvida de a poco: la mitad en 2 segundos
    const i64 llevaba = aca - inicio;
    const bool arranca = ahora > 0.01f && ahora > 1.6f * antes && ahora > 0.25f * picoReciente && (! adentro || llevaba > (i64) (0.16 * f));   // 160 ms: hay bombos que aflojan y vuelven a subir, y son un solo golpe
    if (arranca)
    {
        const i64 ini = aca - largoBloque;
        if (adentro) cerrar (ini - (i64) (0.004 * f));
        adentro = true;
        inicio = ini;
        picoGolpe = ahora;
    }
    if (! adentro) return;
    picoGolpe = std::max (picoGolpe, ahora);
    picoReciente = std::max (picoReciente, picoGolpe);
    if (aca - inicio > (i64) (0.03 * f) && ahora < 0.02f * picoGolpe) { cerrar (aca); adentro = false; }
    else if (aca - inicio >= (i64) (LARGO_MAX * f))     // muy largo: se mide esto. Si sigue igual de fuerte (no se notó dónde arranca el que viene), sigue midiendo
    {
        cerrar (aca);
        adentro = ahora > 0.5f * picoGolpe;
        inicio = aca;
        picoGolpe = ahora;
    }
}

void NotaBombo::cerrar (i64 fin)
{
    Golpe g;
    if (! medir (inicio, fin, g))
    {
        // uno suelto no borra la nota; tres seguidos, o si todavía no había ninguna, sí
        if (fin - inicio < (i64) (0.03 * f)) return;
        if (++sordos >= 3 || ! ultima.hay) { ultima = {}; ultima.sorda = true; nGolpes = 0; huboGolpe = true; }
        return;
    }
    sordos = 0;
    golpes[(size_t) (nGolpes % (int) golpes.size())] = g;
    ++nGolpes;
    huboGolpe = true;
    resumir();
}

// La altura del golpe cada 5 ms y, con eso, dónde se queda.
bool NotaBombo::medir (i64 ini, i64 fin, Golpe& g)
{
    const int W = (int) (VENTANA * f), L = (int) (VUELTA_MAX * f), l0 = std::max (2, (int) (VUELTA_MIN * f)), h = std::max (1, (int) (PASO * f));
    ini = std::max (ini, leido - (i64) N + 8);
    const int largo = (int) (fin - ini);
    if (largo < (int) (0.05 * f)) return false;
    tramo.assign ((size_t) (largo + W + L + 8), 0.0f);  // después del final, silencio (nunca el golpe que sigue)
    for (int i = 0; i < largo; ++i) tramo[(size_t) i] = en (ini + i);
    struct Cuadro { double t, cents, peso; float nivel; bool conNota; };
    std::vector<Cuadro> cuadros;
    acumE.resize ((size_t) (W + L + 2));
    parecido.resize ((size_t) (L + 1));
    float nivelMax = 0.0f;
    for (int a = 0; a < largo; a += h)
    {
        const float* s = tramo.data() + a;
        acumE[0] = 0.0;
        for (int i = 0; i <= W + L; ++i) acumE[(size_t) i + 1] = acumE[(size_t) i] + (double) s[i] * s[i];
        const double e0 = acumE[(size_t) W];
        const auto nivel = (float) std::sqrt (e0 / W);
        nivelMax = std::max (nivelMax, nivel);
        // Sin una vuelta que se repita, el cuadro igual se anota: si no, un golpe sucio con una cola bajita y limpia pasaba por «seguro».
        // (Los del final no: ahí la ventana ya mira el silencio de después y no se parece a nada.)
        auto sinNota = [&] { if (a + W + L <= largo) cuadros.push_back ({ a / f, 0.0, 1.0, nivel, false }); };
        for (int d = 0; d <= L; ++d)
        {
            double c = 0.0;
            for (int i = 0; i < W; ++i) c += (double) s[i] * s[i + d];
            parecido[(size_t) d] = 2.0 * c / (e0 + acumE[(size_t) (d + W)] - acumE[(size_t) d] + 1.0e-12);
        }
        int z = 1;
        while (z <= L && parecido[(size_t) z] >= 0.0) ++z;   // hay que pasar por media vuelta antes de buscar la vuelta entera
        z = std::max (z, l0);
        double mayor = 0.0;
        auto esPico = [this] (int d) { return parecido[(size_t) d] >= parecido[(size_t) d - 1] && parecido[(size_t) d] > parecido[(size_t) d + 1]; };
        for (int d = z + 1; d < L; ++d) if (esPico (d)) mayor = std::max (mayor, parecido[(size_t) d]);
        if (mayor < CLARO) { sinNota(); continue; }
        int k = -1;
        for (int d = z + 1; d < L && k < 0; ++d) if (esPico (d) && parecido[(size_t) d] >= 0.88 * mayor) k = d;   // el primero que alcanza: si no, caería una octava
        if (k < 0 || parecido[(size_t) k] < CLARO) { sinNota(); continue; }
        const double p0 = parecido[(size_t) k - 1], p1 = parecido[(size_t) k], p2 = parecido[(size_t) k + 1], den = p0 - 2.0 * p1 + p2;
        const double lag = k + (std::abs (den) > 1.0e-12 ? 0.5 * (p0 - p2) / den : 0.0);
        cuadros.push_back ({ a / f, aCents (f / lag), p1 - CLARO + 0.1, nivel, true });
    }
    // afuera la púa y lo que casi no se escucha
    cuadros.erase (std::remove_if (cuadros.begin(), cuadros.end(), [&] (const Cuadro& c) { return c.t < PUA || c.nivel < 0.05f * nivelMax; }), cuadros.end());
    double conNota = 0.0, todos = 0.0;
    for (auto& c : cuadros)
    {
        const double n = (double) c.nivel / nivelMax;
        c.peso *= std::sqrt (n);
        todos += n;                     // acá pesa lo que suena: una cola casi inaudible no puede dar una nota segura
        if (c.conNota) conNota += n;
    }
    cuadros.erase (std::remove_if (cuadros.begin(), cuadros.end(), [] (const Cuadro& c) { return ! c.conNota; }), cuadros.end());
    if (cuadros.size() < 4) return false;
    g.clara = (float) (conNota / todos);

    // el mapa: cuánto tiempo (y con cuánta fuerza) suena en cada altura
    std::fill (mapa.begin(), mapa.end(), 0.0);
    for (const auto& c : cuadros)
    {
        const int b0 = std::max (0, (int) std::ceil ((c.cents - 4.0 * ANCHO) / GRILLA)), b1 = std::min (NMAPA - 1, (int) std::floor ((c.cents + 4.0 * ANCHO) / GRILLA));
        for (int b = b0; b <= b1; ++b)
        {
            const double d = (b * GRILLA - c.cents) / ANCHO;
            mapa[(size_t) b] += c.peso * std::exp (-0.5 * d * d);
        }
    }
    double centro = GRILLA * (double) (std::max_element (mapa.begin(), mapa.end()) - mapa.begin()), suma = 0.0, pesos = 0.0, total = 0.0, adentroP = 0.0;
    for (const auto& c : cuadros) if (std::abs (c.cents - centro) < CERCA) { suma += c.peso * c.cents; pesos += c.peso; }
    if (pesos <= 0.0) return false;
    centro = suma / pesos;
    for (const auto& c : cuadros) { total += c.peso; if (std::abs (c.cents - centro) < CERCA) adentroP += c.peso; }
    g.hz = (float) aHz (centro);
    g.firme = (float) (adentroP / total) * g.clara;
    auto punta = [&] (size_t desde, size_t cuantos)     // la altura del medio de unos cuadros
    {
        std::vector<double> v;
        for (size_t i = desde; i < std::min (cuadros.size(), desde + cuantos); ++i) v.push_back (cuadros[i].cents);
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end());
        return (float) aHz (v[v.size() / 2]);
    };
    g.desde = punta (0, 3);
    g.hasta = punta (cuadros.size() - std::max<size_t> (3, cuadros.size() / 5), cuadros.size());
    return true;
}

// Con los últimos tres golpes: el del medio. Uno suelto que salga distinto (un redoble, otro sonido) no la mueve; si el bombo cambió, al segundo ya lo dice.
void NotaBombo::resumir()
{
    const int n = std::min (nGolpes, (int) golpes.size());
    std::array<Golpe, 3> o = golpes;
    std::sort (o.begin(), o.begin() + n, [] (const Golpe& a, const Golpe& b) { return a.hz < b.hz; });
    const Golpe g = n == 2 ? golpes[(size_t) ((nGolpes - 1) % (int) golpes.size())] : o[(size_t) (n / 2)];
    const double m = 69.0 + 12.0 * std::log2 ((double) g.hz / 440.0);
    ultima.hay = true;
    ultima.sorda = false;
    ultima.hz = g.hz;
    ultima.clara = g.clara;
    ultima.firme = g.firme;
    ultima.desde = g.desde;
    ultima.hasta = g.hasta;
    ultima.midi = (int) std::lround (m);
    ultima.cents = (float) (100.0 * (m - ultima.midi));
    ultima.golpes = nGolpes;
}
} // namespace skzb
