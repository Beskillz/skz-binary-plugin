#include "Escena.h"

namespace skzb
{
using skz::col::brasa;
using skz::col::dorado;
using skz::col::hielo;

namespace
{
    const float DOSPI = juce::MathConstants<float>::twoPi;
    float lim (float v, float a = 0.0f, float b = 1.0f) { return juce::jlimit (a, b, v); }

    // la nebulosa: una imagen chica hecha UNA vez (es siempre la misma), que después se estira y se corre despacio. El color va
    // entero y la luz va en la transparencia: sobre el fondo casi negro se ve igual que sumando luz.
    juce::Image hacerNebulosa (float semilla, juce::Colour a, juce::Colour b)
    {
        constexpr int W = 180, H = 104;
        auto hash = [semilla] (float x, float y) { const double s = std::sin ((double) x * 127.1 + (double) y * 311.7 + (double) semilla * 74.7) * 43758.5453; return (float) (s - std::floor (s)); };
        auto ruido = [&hash] (float x, float y)
        {
            const float X = std::floor (x), Y = std::floor (y), u = x - X, v = y - Y, p = u * u * (3.0f - 2.0f * u), q = v * v * (3.0f - 2.0f * v);
            return (hash (X, Y) * (1.0f - p) + hash (X + 1.0f, Y) * p) * (1.0f - q) + (hash (X, Y + 1.0f) * (1.0f - p) + hash (X + 1.0f, Y + 1.0f) * p) * q;
        };
        auto capas = [&ruido] (float x, float y) { float s = 0.0f, k = 0.5f; for (int i = 0; i < 5; ++i) { s += k * ruido (x, y); x = x * 2.03f + 7.0f; y = y * 2.03f + 3.0f; k *= 0.5f; } return s; };
        std::vector<float> luz ((size_t) (W * H)), tono ((size_t) (W * H));
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const float X = (float) x / 34.0f, Y = (float) y / 34.0f, w = capas (X + 2.0f * capas (X, Y), Y + 1.6f);
                luz[(size_t) (y * W + x)] = std::pow (lim ((w - 0.46f) * 2.7f), 1.7f);
                tono[(size_t) (y * W + x)] = lim (capas (X * 0.7f + 9.0f, Y * 0.7f) * 1.9f - 0.45f);
            }
        // se agranda acá, con un grano finito que no deja ver los escalones de los grises oscuros
        constexpr int E = 3;
        juce::Image img (juce::Image::ARGB, W * E, H * E, true, juce::SoftwareImageType());
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            juce::Random r (7);
            auto leer = [] (const std::vector<float>& v, float x, float y)
            {
                const int x0 = juce::jlimit (0, W - 2, (int) x), y0 = juce::jlimit (0, H - 2, (int) y);
                const float u = lim (x - (float) x0), q = lim (y - (float) y0);
                const auto* p = v.data() + y0 * W + x0;
                return (p[0] * (1.0f - u) + p[1] * u) * (1.0f - q) + (p[W] * (1.0f - u) + p[W + 1] * u) * q;
            };
            for (int y = 0; y < H * E; ++y)
                for (int x = 0; x < W * E; ++x)
                {
                    const float fx = ((float) x + 0.5f) / (float) E - 0.5f, fy = ((float) y + 0.5f) / (float) E - 0.5f;
                    const float v = lim (leer (luz, fx, fy) + (r.nextFloat() - 0.5f) * 0.018f);
                    bd.setPixelColour (x, y, a.interpolatedWith (b, leer (tono, fx, fy)).withAlpha (v));
                }
        }
        return skz::pintar::aLaPlaca (img);
    }
    const juce::Image& nebulosa (int cual)
    {
        static auto& hechas = *new std::array<juce::Image, 2>();
        static const bool anotada = skz::alVaciar ([] { hechas = {}; });
        juce::ignoreUnused (anotada);
        auto& i = hechas[(size_t) cual];
        if (! i.isValid()) i = cual == 0 ? hacerNebulosa (3.0f, brasa, juce::Colour (0xff7a1030)) : hacerNebulosa (11.0f, juce::Colour (0xff24407a), dorado);
        return i;
    }
    // del fondo al frente: ciruela, brasa, dorado
    juce::Colour colorDeLejos (float q)
    {
        return q > 0.55f ? brasa.interpolatedWith (dorado, (q - 0.55f) / 0.45f) : juce::Colour (0xff3c1030).interpolatedWith (brasa, q / 0.55f);
    }
}

void Escena::mancha (juce::Graphics& g, juce::Colour c, float x, float y, float r, float alfa)
{
    if (r < 0.5f || alfa <= 0.004f) return;
    static auto& hechas = *new std::map<juce::uint32, juce::Image>();
    static const bool anotada = skz::alVaciar ([] { hechas.clear(); });
    juce::ignoreUnused (anotada);
    const auto clave = c.withAlpha (1.0f).getARGB();
    auto it = hechas.find (clave);
    if (it == hechas.end())
    {
        juce::Image img (juce::Image::ARGB, 192, 192, true, juce::SoftwareImageType());
        {
            juce::Graphics gi (img);
            juce::ColourGradient gr (c.withAlpha (1.0f), 96.0f, 96.0f, c.withAlpha (0.0f), 192.0f, 96.0f, true);
            gr.addColour (0.12, c.withAlpha (0.62f));
            gr.addColour (0.30, c.withAlpha (0.25f));
            gr.addColour (0.60, c.withAlpha (0.06f));
            gi.setGradientFill (gr);
            gi.fillEllipse (0.0f, 0.0f, 192.0f, 192.0f);
        }
        it = hechas.emplace (clave, skz::pintar::aLaPlaca (img)).first;
    }
    g.setOpacity (lim (alfa));
    g.drawImage (it->second, juce::Rectangle<float> (x - r, y - r, 2.0f * r, 2.0f * r));
    g.setOpacity (1.0f);
}

// Un aro de luz que se agranda. Dibujarlo como círculo cuesta cada vez más cuanto más grande es (medido el 16/12 en la ventana del
// bombo al 160 %: 45 % de un núcleo con los círculos, 12 a 26 % sin ellos): acá son ocho grosores hechos una vez, que se estiran.
void Escena::aro (juce::Graphics& g, juce::Colour c, float x, float y, float r, float grosor, float alfa)
{
    if (r < 1.0f || alfa <= 0.012f) return;
    constexpr int PASOS = 8, D = 340;
    constexpr float RADIO = 160.0f, FINO = 0.005f, GORDO = 0.07f;
    static auto& hechos = *new std::map<juce::uint32, std::array<juce::Image, PASOS>>();
    static const bool anotada = skz::alVaciar ([] { hechos.clear(); });
    juce::ignoreUnused (anotada);
    const int i = juce::jlimit (0, PASOS - 1, juce::roundToInt ((float) (PASOS - 1) * (grosor / r - FINO) / (GORDO - FINO)));
    auto& img = hechos[c.withAlpha (1.0f).getARGB()][(size_t) i];
    if (! img.isValid())
    {
        juce::Image nueva (juce::Image::ARGB, D, D, true, juce::SoftwareImageType());
        {
            juce::Graphics gi (nueva);
            gi.setColour (c.withAlpha (1.0f));
            gi.drawEllipse ((float) D * 0.5f - RADIO, (float) D * 0.5f - RADIO, 2.0f * RADIO, 2.0f * RADIO, RADIO * (FINO + (GORDO - FINO) * (float) i / (float) (PASOS - 1)));
        }
        img = skz::pintar::aLaPlaca (nueva);
    }
    const float m = r * (float) D * 0.5f / RADIO;
    g.setOpacity (lim (alfa));
    g.drawImage (img, juce::Rectangle<float> (x - m, y - m, 2.0f * m, 2.0f * m));
    g.setOpacity (1.0f);
}

void Escena::neon (juce::Graphics& g, const juce::Path& p, juce::Colour c, float grosor, float halo)
{
    if (halo > 0.01f)
    {
        g.setColour (c.withMultipliedAlpha (lim (0.07f * halo)));
        g.strokePath (p, juce::PathStrokeType (grosor + 16.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withMultipliedAlpha (lim (0.13f * halo)));
        g.strokePath (p, juce::PathStrokeType (grosor + 7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (grosor, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

Escena::Estrella Escena::nueva()
{
    const float c = azar();
    return { azar() * 2.0f - 1.0f, azar() * 2.0f - 1.0f, 0.15f + azar() * 0.85f, azar() * DOSPI, c < 0.12f ? 0 : c < 0.2f ? 1 : 2 };
}

void Escena::avanzar (double ahora, float movimiento, bool suena, float bpm)
{
    mov = lim (movimiento);
    dt = tAntes < 0.0 ? 0.0f : (float) juce::jlimit (0.0, 0.1, (ahora - tAntes) / 1000.0);
    tAntes = ahora;
    t += (double) dt;
    pulso *= std::exp (-dt / 0.15f);
    pulsoLento *= std::exp (-dt / 0.32f);
    // el terreno se va a dos lomos por negra; al parar, frena en vez de clavarse
    const float quiere = suena && mov > 0.01f ? lim (bpm, 40.0f, 260.0f) / 30.0f : 0.0f;
    paso += (quiere - paso) * (1.0f - std::exp (-dt / 0.35f));
    if (quiere <= 0.0f && paso < 0.02f) paso = 0.0f;
    if (mov <= 0.01f) { paso = 0.0f; avance = std::floor (avance); chispas.clear(); }
    avance += (double) (paso * dt);
    for (auto& c : chispas)
    {
        c.v -= c.d * dt;
        c.vy += 220.0f * dt;
        c.vx *= std::pow (0.985f, dt * 60.0f);
        c.x += c.vx * dt;
        c.y += c.vy * dt;
    }
    chispas.erase (std::remove_if (chispas.begin(), chispas.end(), [] (const Chispa& c) { return c.v <= 0.0f; }), chispas.end());
}

void Escena::golpe (float fuerza)
{
    pulso = std::max (pulso, lim (fuerza));
    pulsoLento = std::max (pulsoLento, lim (fuerza));
}

void Escena::salpicar (float x, float y, int cuantas, float hacia, juce::Colour color, float fuerza)
{
    if (mov < 0.05f) return;
    const int n = juce::roundToInt ((float) cuantas * mov);
    for (int i = 0; i < n && chispas.size() < 160; ++i)
    {
        const float a = hacia + (azar() - 0.5f) * 2.4f, v = (60.0f + azar() * 240.0f) * fuerza;
        chispas.push_back ({ x, y, std::cos (a) * v, std::sin (a) * v, 1.0f, 1.4f + azar() * 2.2f, azar() < 0.3f ? juce::Colour (0xfffff1d0) : color });
    }
}

void Escena::volando (juce::Graphics& g)
{
    for (const auto& c : chispas)
    {
        g.setColour (c.c.withAlpha (lim (c.v * 0.9f)));
        g.drawLine (c.x, c.y, c.x - c.vx * 0.022f, c.y - c.vy * 0.022f, 1.5f * c.v + 0.4f);
    }
}

// ───────────── el cielo ─────────────
void Escena::cielo (juce::Graphics& g, float W, float H, float cx, float cy)
{
    g.setColour (skz::col::negro);
    g.fillRect (0.0f, 0.0f, W, H);
    if (mov < 0.01f) return;
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    const float s = (float) t;
    for (int i = 0; i < 2; ++i)
    {
        const float fi = (float) i, z = 1.3f + 0.12f * std::sin (s * 0.05f + fi * 2.0f), w = W * z, h = H * z;
        g.setOpacity (lim (mov * (i == 1 ? 0.5f : 0.3f + 0.55f * pulsoLento)));
        g.drawImage (nebulosa (i), juce::Rectangle<float> ((W - w) * 0.5f + 60.0f * std::sin (s * 0.031f + fi * 3.0f), (H - h) * 0.5f + 34.0f * std::cos (s * 0.023f + fi), w, h));
    }
    g.setOpacity (1.0f);
    if (estrellas.empty()) for (int i = 0; i < 300; ++i) estrellas.push_back (nueva());
    // las estrellas vienen hacia uno, y con el bombo se apuran. Van juntadas por color y por brillo: doce dibujos, no trescientos.
    static const juce::Colour colores[3] { dorado, brasa, juce::Colour (0xffdfe8f7) };
    std::array<juce::RectangleList<float>, 12> grupos;
    const auto ve = g.getClipBounds().toFloat().expanded (2.0f);
    const float v = 0.022f * mov * (1.0f + 5.0f * pulsoLento) * dt;
    for (auto& e : estrellas)
    {
        e.z -= v * 0.6f;
        if (e.z < 0.12f) { e = nueva(); e.z = 1.0f; }
        const float x = cx + e.x * W * 0.42f / e.z, y = cy + e.y * H * 0.42f / e.z;
        if (! ve.contains (x, y) || x < 0.0f || y < 0.0f || x > W || y > H) continue;
        const float r = lim (1.25f - e.z) * 1.9f + 0.6f, a = lim ((1.05f - e.z) * 1.5f, 0.12f, 1.0f) * (0.65f + 0.35f * std::sin (s * 2.0f + e.f));
        grupos[(size_t) (e.color * 4 + juce::jlimit (0, 3, (int) (a * 4.0f)))].addWithoutMerging ({ x - r * 0.5f, y - r * 0.5f, r, r });
    }
    for (int i = 0; i < 12; ++i)
        if (! grupos[(size_t) i].isEmpty())
        {
            g.setColour (colores[i / 4].withAlpha (mov * (0.14f + 0.25f * (float) (i % 4))));
            g.fillRectList (grupos[(size_t) i]);
        }
}

// ───────────── el sol ─────────────
void Escena::sol (juce::Graphics& g, const Lienzo& L)
{
    static auto& disco = *new juce::Image();
    static const bool anotada = skz::alVaciar ([] { disco = {}; });
    juce::ignoreUnused (anotada);
    constexpr int D = 220;
    if (! disco.isValid())
    {
        juce::Image img (juce::Image::ARGB, D, D, true, juce::SoftwareImageType());
        {
            juce::Graphics gi (img);
            juce::ColourGradient gr (juce::Colour (0xffffd778), 0.0f, 0.0f, brasa, 0.0f, (float) D, false);
            gr.addColour (0.45, juce::Colour (0xffff8a2a));
            gi.setGradientFill (gr);
            gi.fillEllipse (2.0f, 2.0f, (float) D - 4.0f, (float) D - 4.0f);
            gi.setColour (juce::Colour (0xff12060b));
            const float e = (float) D / 92.0f;   // las rayas, medidas para un sol de 46 de radio
            juce::Path redondo;
            redondo.addEllipse (2.0f, 2.0f, (float) D - 4.0f, (float) D - 4.0f);
            gi.reduceClipRegion (redondo);
            for (int i = 0; i < 5; ++i) gi.fillRect (0.0f, (42.0f + (float) i * 8.5f) * e, (float) D, (1.2f + (float) i * 0.7f) * e);
        }
        disco = skz::pintar::aLaPlaca (img);
    }
    const float cx = L.x + L.w * 0.5f, cy = horizonte (L) - 8.0f, R = 46.0f + 9.0f * pulso * mov, luz = 0.2f + 0.8f * mov;
    mancha (g, brasa, cx, cy, 210.0f + 130.0f * pulso, (0.25f + 0.7f * pulso) * luz);
    mancha (g, dorado, cx, cy, 2.0f * R, 0.3f + 0.4f * pulso);
    g.drawImage (disco, juce::Rectangle<float> (cx - R, cy - R, 2.0f * R, 2.0f * R));
}

// ───────────── el terreno ─────────────
void Escena::ponerPerfil (const Perfil& forma, const Perfil& nivel, double ahora)
{
    float cambioF = 0.0f, cambioN = 0.0f;
    for (size_t i = 0; i < forma.size(); ++i)
    {
        cambioF = std::max (cambioF, std::abs (forma[i] - perfil[i]));
        cambioN += std::abs (nivel[i] - env[i]);
    }
    const bool otraForma = cambioF > 0.004f, otroNivel = cambioN > 0.05f * (float) NP && ahora - msEnv > 700.0;   // el dibujo de lo que suena, a lo sumo una vez y pico por segundo
    if (! otraForma && ! otroNivel && version > 0) return;
    perfil = forma;
    if (otroNivel || version == 0) { env = nivel; msEnv = ahora; }
    ++version;
}

void Escena::hacerLosa (int distancia, int variante, const Lienzo& L, float escPlaca)
{
    auto& losa = losas[(size_t) distancia][(size_t) variante];
    const float d = (float) distancia / (float) DISTANCIAS, e = 1.0f / (1.0f + d * HONDO), q = 1.0f - d, s = e * escPlaca, borde = 3.0f;
    const int wpx = juce::jmax (8, (int) std::ceil (L.an * s + 2.0f * borde)), hpx = juce::jmax (8, (int) std::ceil ((L.alto + ARRIBA + ABAJO) * s));
    juce::Image img (juce::Image::ARGB, wpx, hpx, true, juce::SoftwareImageType());
    {
        juce::Graphics g (img);
        const float liso = std::min (1.0f, d * 9.0f + 0.35f), rara = variante == 0 ? 0.0f : 2.4f;
        auto altoEn = [&] (int i)
        {
            const float u = (float) i / (float) NP, v = perfil[(size_t) i], b = env[(size_t) i];
            return v * (1.0f - 0.2f * liso * (1.0f - b)) + liso * v * b * (0.10f * std::abs (std::sin (u * 37.0f + rara)) + 0.07f * std::sin (u * 83.0f - rara) + 0.06f * std::sin (u * 19.0f + rara * 0.5f));
        };
        auto Y = [&] (float v) { return (ARRIBA + L.alto * (1.0f - v)) * s; };
        juce::Path linea;
        const int salto = juce::jmax (1, (int) std::floor ((float) NP * 2.5f / (L.an * s)));   // un punto cada dos píxeles y medio: las de lejos llevan pocos
        linea.startNewSubPath (-borde, Y (altoEn (NP)));
        linea.lineTo (borde, Y (altoEn (NP)));            // viene del ciclo de antes…
        for (int i = 0; i < NP; i += salto) linea.lineTo (borde + (float) i / (float) NP * L.an * s, Y (altoEn (i)));
        linea.lineTo (borde + L.an * s, Y (altoEn (NP)));
        linea.lineTo ((float) wpx + borde, Y (altoEn (NP)));   // …y sigue en el que viene
        juce::Path lleno (linea);
        lleno.lineTo ((float) wpx + borde, (float) hpx);
        lleno.lineTo (-borde, (float) hpx);
        lleno.closeSubPath();
        g.setColour (juce::Colour (0xff07070a));
        g.fillPath (lleno);
        const auto c = colorDeLejos (q);
        if (distancia < 2)
        {
            g.setColour (c.withAlpha (0.08f * q));
            g.strokePath (linea, juce::PathStrokeType (6.0f * escPlaca, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));
        }
        g.setColour (c.withAlpha (0.14f + 0.62f * q * q));
        g.strokePath (linea, juce::PathStrokeType ((0.7f + 1.1f * q * q) * escPlaca, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));
    }
    losa.img = skz::pintar::aLaPlaca (img);
    losa.esc = s;
    losa.an = L.an;
    losa.alto = L.alto;
    losa.version = version;
    ++losasHechas;
}

void Escena::terreno (juce::Graphics& g, const Lienzo& L)
{
    const float escPlaca = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    // Una losa por cuadro, la más atrasada primero y, a igual atraso, la de más adelante (las que nunca se hicieron, todas juntas).
    int dv = -1, vv = 0, cuantas = 0, masVieja = version + 1;
    for (int d = 0; d < DISTANCIAS; ++d)
        for (int v = 0; v < VARIANTES; ++v)
        {
            const auto& losa = losas[(size_t) d][(size_t) v];
            if (! losa.img.isValid() || losa.an != L.an || losa.alto != L.alto) { hacerLosa (d, v, L, escPlaca); continue; }
            const bool otroTamano = std::abs (losa.esc - escPlaca / (1.0f + (float) d / (float) DISTANCIAS * HONDO)) > 1.0e-4f;   // estiraron la ventana: mientras, la vieja se ve un poco blanda
            if (! otroTamano && losa.version == version) continue;
            ++cuantas;
            if (losa.version < masVieja) { masVieja = losa.version; dv = d; vv = v; }
        }
    if (dv >= 0) hacerLosa (dv, vv, L, escPlaca);
    pendiente = cuantas > 1;

    const float cx = L.x + L.w * 0.5f, hor = horizonte (L), izq = L.x - 2.0f, der = L.x + L.w + 2.0f;
    const double base = std::floor (avance);
    const float fr = (float) (avance - base);
    const auto num = (juce::int64) base;
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    for (int i = LOMOS - 1; i >= 0; --i)
    {
        const float d = ((float) i + fr) / (float) LOMOS, z = 1.0f + d * HONDO, e = 1.0f / z;
        const auto& losa = losas[(size_t) juce::jmin (DISTANCIAS - 1, (int) (d * (float) DISTANCIAS))][(size_t) ((((juce::int64) i - num) % 2 + 2) % 2)];
        if (! losa.img.isValid()) continue;
        const float q = e / losa.esc, w = (float) losa.img.getWidth() * q, h = (float) losa.img.getHeight() * q, y = hor + (L.yB - hor) * e - (L.alto + ARRIBA) * e;
        const int j0 = (int) std::floor ((cx + (izq - cx) * z - L.x0) / L.an), j1 = (int) std::floor ((cx + (der - cx) * z - L.x0) / L.an);
        g.setOpacity (i == LOMOS - 1 ? 1.0f - fr : i == 0 ? lim (0.15f + 3.0f * fr) : 1.0f);   // el de más lejos se apaga y el de adelante aparece, sin saltos
        for (int j = j0; j <= j1; ++j)
            g.drawImage (losa.img, juce::Rectangle<float> (cx + (L.x0 + (float) j * L.an - cx) * e - 3.0f * q, y, w, h));
    }
    g.setOpacity (1.0f);
}
} // namespace skzb
