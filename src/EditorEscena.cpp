#include "EditorComun.h"

// SKZ BINARY · la ventana, lo que se mueve: el visor de SENCILLO (el terreno), FASE AUTO buscándose y la ventana del bombo.
// Es la mezcla de la A y la C de los bocetos. Las piezas están en Escena.h.
using namespace bin;
using skz::pintar::texto;
using skzb::Escena;

namespace
{
    const auto IZQ = juce::Justification::left;
    const auto CEN = juce::Justification::horizontallyCentred;
    float lim (float v, float a = 0.0f, float b = 1.0f) { return juce::jlimit (a, b, v); }
    // cuánto suena la pista ahí: rojo hundida, dorado a la mitad, hielo entera
    juce::Colour colorDeGanancia (float g) { return g < 0.5f ? cBrasa.interpolatedWith (cDorado, g * 2.0f) : cDorado.interpolatedWith (cHielo, g * 2.0f - 1.0f); }
}

// ───────────── los golpes ─────────────
// Se llama una vez por dibujo del visor, con el cursor ya puesto. A TEMPO hay un golpe por negra (o por ciclo, si es más corto que
// una negra); con el bombo o con notas, en cada disparo.
void Editor::latir()
{
    const double ahora = ms();
    bool hay = false;
    float u = 0.0f;
    if (proc.e.dispara == skzb::DISPARA_TEMPO)
    {
        const auto& V = proc.motor.visor;
        const double Lb = skzb::negrasDeRitmo (proc.e.ritmo, juce::jmax (1, V.num.load (std::memory_order_relaxed)), juce::jmax (1, V.den.load (std::memory_order_relaxed)), proc.e.ritmoTipo);
        const int n = Lb > 1.01 ? (int) std::floor ((double) cursorX * Lb + 1.0e-3) : 0;
        const bool vuelta = cursorX < cursorAntes - 0.5f, suena = proc.hostSonando.load (std::memory_order_relaxed) || proc.demoTocando.load (std::memory_order_relaxed);
        if (suena && (vuelta || n == negraAntes + 1)) { hay = true; u = vuelta ? 0.0f : (float) ((double) n / Lb); }
        negraAntes = n;
        cursorAntes = cursorX;
    }
    else
    {
        const double d = proc.motor.msUltimoDisparo.load (std::memory_order_relaxed);
        hay = d > disparoVisto && ahora - d < 250.0;
        disparoVisto = d;
    }
    if (! hay) return;
    const float fuerza = ahora - msLatido < 220.0 ? 0.45f : 1.0f;   // con 1/16 o 1/32 son muchos: cada uno pega menos
    msLatido = ahora;
    escena.golpe (fuerza);
    const auto G = geoVisor();
    const float x = G.x0 + u * G.an;
    if (avanzado) { escena.salpicar (x + 2.0f, G.yB - 6.0f, juce::roundToInt (14.0f * fuerza), -0.5f * PI + (u < 0.02f ? 0.5f : 0.0f), cDorado, 0.8f); return; }
    const auto r = rectVisor();
    escena.salpicar (x + 2.0f, G.yB - 8.0f, juce::roundToInt (34.0f * fuerza), -0.5f * PI + (u < 0.02f ? 0.5f : 0.0f), cDorado, 1.15f);
    escena.salpicar (r.getCentreX(), r.getY() + 68.0f, juce::roundToInt (12.0f * fuerza), -0.5f * PI, cBrasa, 0.7f);
}

// ───────────── SENCILLO: el visor ─────────────
// La forma se hunde o se achata con la perilla (como el MIX de un Kickstart): con CUÁNTO BAJA en 0 queda derecha, arriba. Va por
// volumen, no por dB: −30 dB ya es el fondo y −6 dB es la mitad.
float Editor::profundidad() const { return 1.0f - std::pow (10.0f, -juce::jlimit (0.0f, skzb::PISO_DB, proc.pBaja->get()) / 20.0f); }

void Editor::caminoForma (juce::Path& p, const Geo& G, int desde, int hasta, float prof) const
{
    const auto& P = proc.e.puntos;
    auto X = [&G] (float v) { return G.x0 + v * G.an; };
    auto Y = [&G, prof] (float v) { return G.yB - (1.0f - (1.0f - v) * prof) * G.alto; };
    p.startNewSubPath (X (P[(size_t) desde].x), Y (P[(size_t) desde].y));
    for (int i = desde; i < hasta; ++i)
    {
        const auto& a = P[(size_t) i];
        const auto& b = P[(size_t) i + 1];
        const float dx = b.x - a.x;
        const int pasos = std::max (1, (int) std::ceil (dx * G.an / 3.0f));
        if (a.tipo == 'e') p.lineTo (X (b.x), Y (a.y));
        else if (dx > 1.0e-9f && a.y != b.y)
            for (int s = 1; s < pasos; ++s)
                p.lineTo (X (a.x + dx * (float) s / (float) pasos), Y (a.y + (b.y - a.y) * (float) skzb::tramoForma (a.tipo, (double) a.t, (double) s / (double) pasos)));
        p.lineTo (X (b.x), Y (b.y));
    }
}

// Lo que va debajo de la forma (linea = false) y la línea dorada con su luz (linea = true). En SENCILLO, abajo va el corte de
// adelante del terreno, como cortado con un cuchillo; en AVANZADO, un dorado suave. Mientras no cambian van hechos imagen (los trazos
// anchos de la luz, en cada cuadro, eran lo más caro de la ventana); mientras se gira la perilla o se dibuja, se hacen en el momento
// y sin la luz.
void Editor::pintarFrente (juce::Graphics& g, juce::Rectangle<float> r, const Geo& G, float prof, bool linea)
{
    const auto& P = proc.e.puntos;
    if (P.size() < 2) return;
    auto corte = [&] (juce::Graphics& gi)
    {
        juce::Path p;
        caminoForma (p, G, 0, (int) P.size() - 1, prof);
        if (avanzado)   // el suelo, como el corte de SENCILLO pero sin el terreno: arriba de la línea queda el cielo
        {
            p.lineTo (G.x0 + G.an, G.yB);
            p.lineTo (G.x0, G.yB);
            p.closeSubPath();
            gi.setGradientFill (juce::ColourGradient (juce::Colour (0xf01a1204), 0.0f, G.yT, juce::Colour (0xf00a0608), 0.0f, G.yB, false));
            gi.fillPath (p);
            return;
        }
        const float yFin = G.yB - (1.0f - (1.0f - P.back().y) * prof) * G.alto;
        p.lineTo (r.getRight() + 4.0f, yFin);
        p.lineTo (r.getRight() + 4.0f, r.getBottom() + 4.0f);
        p.lineTo (r.getX() - 4.0f, r.getBottom() + 4.0f);
        p.lineTo (r.getX() - 4.0f, yFin);
        p.lineTo (G.x0, yFin);
        p.closeSubPath();
        gi.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1204), 0.0f, G.yB - G.alto, juce::Colour (0xff0a0608), 0.0f, G.yB, false));
        gi.fillPath (p);
    };
    const auto oro = juce::Colour (0xffffc044);   // desde el 18/12 la misma en los dos modos (en AVANZADO, apenas más fina: ahí se dibuja)
    const float grosor = avanzado ? 2.8f : 3.4f;
    auto trazo = [&] (juce::Graphics& gi, bool luz)
    {
        juce::Path p;
        caminoForma (p, G, 0, (int) P.size() - 1, prof);
        if (luz)
        {
            gi.setColour (oro.withAlpha (0.16f)); gi.strokePath (p, juce::PathStrokeType (grosor + 16.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            gi.setColour (oro.withAlpha (0.26f)); gi.strokePath (p, juce::PathStrokeType (grosor + 7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else { gi.setColour (oro); gi.strokePath (p, juce::PathStrokeType (grosor, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    };
    const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    auto& F = frente;
    if (! linea)   // el corte va primero: acá se ve si cambió algo
    {
        const bool igual = F.p == P && F.prof == prof && F.esc == esc && F.r == r;
        if (! igual) { F.p = P; F.prof = prof; F.esc = esc; F.r = r; F.igual = 0; F.corte = F.linea = F.halo = {}; }
        else ++F.igual;
        if (F.igual >= 2 && ! F.corte.isValid())
        {
            auto hacer = [&] (auto&& dibujar)
            {
                juce::Image img (juce::Image::ARGB, juce::jmax (1, (int) std::ceil (r.getWidth() * esc)), juce::jmax (1, (int) std::ceil (r.getHeight() * esc)), true, juce::SoftwareImageType());
                {
                    juce::Graphics gi (img);
                    gi.addTransform (juce::AffineTransform::translation (-r.getX(), -r.getY()).scaled (esc));
                    dibujar (gi);
                }
                return pintar::aLaPlaca (img);
            };
            F.corte = hacer (corte);
            F.linea = hacer ([&] (juce::Graphics& gi) { trazo (gi, false); });
            F.halo = hacer ([&] (juce::Graphics& gi) { trazo (gi, true); });
        }
    }
    const float luz = lim (escena.mov * (0.55f + 0.45f * escena.pulso));
    if (F.corte.isValid())
    {
        const juce::Rectangle<float> donde (std::round (r.getX() * esc) / esc, std::round (r.getY() * esc) / esc, (float) F.corte.getWidth() / esc, (float) F.corte.getHeight() / esc);
        if (! linea) g.drawImage (F.corte, donde);
        else
        {
            if (luz > 0.01f) { g.setOpacity (luz); g.drawImage (F.halo, donde); g.setOpacity (1.0f); }
            g.drawImage (F.linea, donde);
        }
        return;
    }
    if (! linea) corte (g); else trazo (g, false);
}

// Lo que suena, de abajo para arriba y por debajo de la forma: el bombo en rojo y la pista con el color de cuánto la deja pasar.
void Editor::pintarBarras (juce::Graphics& g, const Geo& G, float prof, bool conEntra)
{
    const auto& V = ondas;
    const auto& P = proc.e.puntos;
    constexpr int PASO = 3;
    const int n = juce::jmax (8, (int) (G.an / (float) PASO));
    const float dx = G.an / (float) n, esc = juce::jmax (0.2f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    const float hueco = std::max (1.0f, std::round (0.28f * dx * esc));
    float pico = 0.0f;
    for (int c = 0; c < skzb::NC; ++c)
    {
        const auto q = (size_t) c;
        pico = std::max ({ pico, -V.kMin[q], V.kMax[q], -V.aMin[q], V.aMax[q] });
    }
    picoVisor = std::max ({ 0.02f, pico, picoVisor * std::pow (0.86f, dtVisor) });   // se achica 14 % por segundo, dibuje a 30 o a 144
    const float amp = G.alto * (avanzado ? 0.80f : 0.94f) / picoVisor;   // en AVANZADO no llegan arriba: ahí van la leyenda y los rótulos
    juce::RectangleList<float> bombo, cerca, entra;
    std::array<juce::RectangleList<float>, 9> pista;
    for (int i = 0; i < n; ++i)
    {
        const int c0 = i * skzb::NC / n, c1 = std::max (c0 + 1, (i + 1) * skzb::NC / n);
        float kv = 0.0f, dv = 0.0f, av = 0.0f;
        for (int j = c0; j < c1 && j < skzb::NC; ++j)
        {
            const auto q = (size_t) j;
            kv = std::max ({ kv, -V.kMin[q], V.kMax[q] });
            dv = std::max ({ dv, -V.dMin[q], V.dMax[q] });
            av = std::max ({ av, -V.aMin[q], V.aMax[q] });
        }
        // cada barra cae en píxeles enteros, con su rendija: con medidas sueltas, en unos lados se pegaban y en otros no
        const float xa = std::round ((G.x0 + (float) i * dx) * esc), xb = std::round ((G.x0 + (float) (i + 1) * dx) * esc), x = xa / esc, ancho1 = std::max (1.0f, xb - xa - hueco) / esc;
        const float hk = std::min (G.alto, kv * amp), hd = std::min (G.alto, dv * amp), u = ((float) i + 0.5f) / (float) n;
        if (hk > 1.0f) bombo.addWithoutMerging ({ x, G.yB - hk, ancho1, hk });
        if (conEntra && (i / 2) % 2 == 0)   // cómo entra: una rayita punteada arriba; lo que va de la rayita a la barra es lo que bajó
        {
            const float ha = std::min (G.alto, av * amp);
            if (ha > 1.0f) entra.addWithoutMerging ({ x, G.yB - ha - 0.5f, ancho1, 1.2f });
        }
        if (hd > 1.0f)
        {
            const float gan = 1.0f - (1.0f - (float) skzb::valorForma (P, (double) u)) * prof;
            pista[(size_t) juce::jlimit (0, 8, juce::roundToInt (gan * 8.0f))].addWithoutMerging ({ x, G.yB - hd, ancho1, hd });
            float atras = cursorX - u;   // lo recién pasado por el cursor brilla más
            if (atras < 0.0f) atras += 1.0f;
            if (atras < 0.11f) cerca.addWithoutMerging ({ x, G.yB - hd, ancho1, hd });
        }
    }
    // en AVANZADO las barras van más suaves: arriba se dibuja y la grilla tiene que leerse
    g.setColour (cBrasa.withAlpha (avanzado ? 0.40f : 0.46f));
    g.fillRectList (bombo);
    for (int i = 0; i < 9; ++i)
        if (! pista[(size_t) i].isEmpty()) { g.setColour (colorDeGanancia ((float) i / 8.0f).withAlpha (avanzado ? 0.58f : 0.74f)); g.fillRectList (pista[(size_t) i]); }
    if (! entra.isEmpty()) { g.setColour (cHielo.withAlpha (0.55f)); g.fillRectList (entra); }
    if (cursorAlfa > 0.01f && ! cerca.isEmpty()) { g.setColour (juce::Colours::white.withAlpha (0.30f * cursorAlfa)); g.fillRectList (cerca); }
}

void Editor::pintarTerreno (juce::Graphics& g, juce::Rectangle<float> r)
{
    seguirVisor();
    const auto G = geoVisor();
    const Escena::Lienzo L { r.getX(), r.getY(), r.getWidth(), r.getHeight(), G.x0, G.an, G.yB, G.alto };
    const float prof = profundidad();
    const auto& P = proc.e.puntos;
    auto alturaEn = [&] (float u) { return 1.0f - (1.0f - (float) juce::jlimit (0.0, 1.0, skzb::valorForma (P, (double) u))) * prof; };
    zona (r, Z_VISOR, 0, "La línea dorada es la forma: cuánto deja pasar en cada parte del golpe. Debajo, lo que suena; atrás, los golpes que ya pasaron. Clic derecho: cuánto se mueve el dibujo.",
          "The golden line is the shape: how much it lets through at each point of the hit. Below it, what is playing; behind it, the hits that already went by. Right click: how much the drawing moves.", false);
    g.saveState();
    g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
    g.setColour (juce::Colour (0x73050507));
    g.fillRect (r);
    {
        Escena::Perfil forma, nivel;
        constexpr int cada = skzb::NC / Escena::NP;
        for (int i = 0; i <= Escena::NP; ++i)
        {
            forma[(size_t) i] = alturaEn ((float) i / (float) Escena::NP);
            float v = 0.0f;
            for (int j = 0; j < cada; ++j)
            {
                const auto q = (size_t) ((i * cada + j) % skzb::NC);
                v = std::max ({ v, -ondas.aMin[q], ondas.aMax[q] });
            }
            nivel[(size_t) i] = lim (v / picoVisor);
        }
        Escena::Perfil parejo {};   // emparejado con los de al lado: la onda cruda dejaba los lomos llenos de dientes
        for (int i = 0; i < Escena::NP; ++i)
        {
            float v = 0.0f;
            for (int j = -5; j <= 5; ++j) v += nivel[(size_t) ((i + j + Escena::NP) % Escena::NP)];
            parejo[(size_t) i] = v / 11.0f;
        }
        parejo[(size_t) Escena::NP] = parejo[0];
        escena.ponerPerfil (forma, parejo, ms());
    }
    escena.sol (g, L);
    escena.terreno (g, L);
    pintarFrente (g, r, G, prof, false);
    pintarBarras (g, G, prof);
    g.setColour (cHielo.withAlpha (0.22f));
    g.fillRect (G.x0, G.yB, G.an, 1.0f);
    pintarRegla (g, G, true);
    pintarFrente (g, r, G, prof, true);
    // si el golpe siguiente entra antes de que termine el ciclo, lo que queda no llega a sonar
    const float fin = proc.e.dispara == skzb::DISPARA_TEMPO ? 1.0f : juce::jlimit (0.0f, 1.0f, proc.motor.visor.cicloFin.load());
    if (fin < 1.0f - 1.0e-4f)
    {
        const float xf = G.x0 + fin * G.an;
        g.setColour (juce::Colour (0x9e050609));
        g.fillRect (xf, G.yT - 8.0f, r.getRight() - xf, G.yB - G.yT + 9.0f);
        if ((1.0f - fin) * G.an > 320.0f)
            texto (g, T ("acá ya entró el golpe siguiente", "the next hit is already in here"), xf + 8.0f, G.yT + 12.0f, fD (10.5f, false), cPlata);
    }
    if (cursorAlfa > 0.01f)   // el cursor: una bolita de luz que corre por la forma
    {
        const float u = lim (cursorX), xc = G.x0 + u * G.an, yc = G.yB - alturaEn (u) * G.alto;
        g.setColour (juce::Colours::white.withAlpha (0.6f * cursorAlfa));
        g.fillRect (xc - 0.6f, yc, 1.2f, G.yB - yc);
        Escena::mancha (g, juce::Colour (0xfffff1d0), xc, yc, 24.0f, (0.45f + 0.35f * escena.mov) * cursorAlfa);
        g.setColour (juce::Colours::white.withAlpha (cursorAlfa));
        g.fillEllipse (xc - 5.0f, yc - 5.0f, 10.0f, 10.0f);
    }
    escena.volando (g);
    pintarBusca (g, r);
    g.restoreState();
    pintar::marco (g, r, juce::Colours::transparentBlack, cLinea, 10.0f);
}

// ───────────── FASE AUTO recién prendida: dos ondas cruzadas que se buscan ─────────────
// Termina como terminó de verdad: si los golpes que midió suman, se juntan y lo dice; si falta el bombo, dice que falta.
void Editor::pintarBusca (juce::Graphics& g, juce::Rectangle<float> r)
{
    constexpr float DURA = 3.4f;
    float T1 = (float) ((ms() - buscaDesde) / 1000.0);
    static const juce::String fija = entorno ("SKZ_BUSCA");   // para la foto: en qué segundo está
    if (fija.isNotEmpty()) T1 = fija.getFloatValue();
    if (T1 < 0.0f || T1 > DURA || escena.mov <= 0.01f) return;
    const float a = lim (std::min (T1 / 0.25f, (DURA - T1) / 0.4f)), e = r.getHeight() / 300.0f, cx = r.getCentreX();
    const float q = 1.0f - std::pow (1.0f - lim ((T1 - 0.4f) / 1.6f), 3.0f);
    const bool midio = estado <= 2 && T1 > 2.0f;
    const float listo = midio ? lim ((T1 - 2.0f) / 0.3f) : 0.0f;
    const float f = PI * (midio && estado == 1 ? 0.2f + 0.75f * listo : midio ? (1.0f - q) * 0.95f + 0.14f * (1.0f - listo) : (1.0f - 0.8f * q) * 0.95f + 0.12f * std::sin (T1 * 5.0f));
    const auto color = ! midio ? cHielo : estado == 0 ? cSuma : estado == 1 ? cResta : cPlata;
    const float x0 = cx - 250.0f, w = 500.0f, y = r.getY() + 112.0f * e, amp = 44.0f * e, va = (float) escena.t * 3.0f * escena.mov;
    g.setColour (cFondo.withAlpha (0.86f * a));
    g.fillRect (r);
    Escena::mancha (g, midio ? color : cDorado, cx, y, 300.0f * e, a * (0.16f + 0.4f * listo * escena.mov));
    auto ola = [&] (auto&& altura)
    {
        juce::Path p;
        for (int i = 0; i <= 150; ++i)
        {
            const float u = (float) i / 150.0f, s = std::pow (std::max (0.0f, std::sin (PI * u)), 0.6f), z = u * 2.0f * PI * 3.5f - va;   // sin el max, en la punta el seno da apenas negativo, la potencia no existe y la curva entera no se dibuja
            const juce::Point<float> c (x0 + w * u, y - amp * s * altura (z));
            if (i == 0) p.startNewSubPath (c); else p.lineTo (c);
        }
        return p;
    };
    Escena::neon (g, ola ([] (float z) { return std::sin (z); }), cBrasa.withAlpha (a), 2.6f, escena.mov * a);
    Escena::neon (g, ola ([f] (float z) { return std::sin (z + f); }), cDorado.withAlpha (a), 2.6f, escena.mov * a);
    // la suma va apenas más baja de lo que daría la cuenta: entera, pisaba la palabra de abajo
    Escena::neon (g, ola ([f] (float z) { return 0.78f * (std::sin (z) + std::sin (z + f)); }), color.withAlpha (a * (0.25f + 0.75f * listo)), 3.0f, 1.4f * escena.mov * a * listo);
    const juce::String dice = midio ? palabra : T1 < 2.0f || estado > 4 ? T ("BUSCANDO LA FASE", "FINDING THE PHASE") : estado == 4 ? T ("FALTA EL BAJO", "NO BASS YET") : T ("FALTA EL BOMBO", "NO KICK YET");
    const juce::String porque = midio && estado == 0 ? T ("El bombo y el bajo empujan juntos en los graves", "Kick and bass push together in the lows")
                              : midio && estado == 1 ? T ("Todavía se restan: en unos golpes más lo acomoda", "They still cancel: it will settle in a few more hits")
                              : midio ? T ("Ni se ayudan ni se molestan en los graves", "They neither help nor hurt each other in the lows")
                              : T1 < 2.0f || estado > 4 ? T ("Compara el bombo con el bajo, golpe por golpe", "It compares the kick with the bass, hit by hit")
                              : estado == 4 ? T ("Llega el bombo, pero en esta pista no suena nada", "The kick arrives, but nothing plays on this track")
                              : app ? T ("Tocá TOCAR y lo escucha", "Press PLAY and it will hear it") : T ("Abajo a la derecha decile por dónde llega", "Tell it where the kick comes from, bottom right");
    texto (g, dice, cx, r.getY() + 212.0f * e, fD (28.0f, true, 0.08f), (midio ? color : cTexto).withAlpha (a), CEN, 600.0f);
    texto (g, porque, cx, r.getY() + 242.0f * e, fT (12.5f), cPlata.withAlpha (a), CEN, 600.0f);
}

// ───────────── cuánto se mueve ─────────────
void Editor::menuMovimiento()
{
    const int v = juce::roundToInt (movimiento * 100.0f);
    juce::PopupMenu m;
    m.addSectionHeader (T ("CUÁNTO SE MUEVE EL DIBUJO", "HOW MUCH THE DRAWING MOVES"));
    m.addItem (1 + 0, T ("Preciso: todo quieto", "Precise: everything still"), true, v == 0);
    m.addItem (1 + 35, T ("Poco", "A little"), true, v == 35);
    m.addItem (1 + 70, T ("Normal", "Normal"), true, v == 70);
    m.addItem (1 + 100, "Show", true, v == 100);
    juce::Component::SafePointer<Editor> yo (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [yo] (int r)
    {
        if (yo == nullptr || r <= 0) return;
        yo->ponerRango (R_MOVER, (float) (r - 1));
        yo->proc.guardarGlobal();
    });
}

// ───────────── la ventana chica: este plugin está en el bombo y solo manda ─────────────
// ¿Entró un bombo? Se mira el nivel: un salto es un golpe. (La nota tarda un poco más en estar: la mide NotaBombo.)
void Editor::latirEmisor()
{
    const double ahora = ms();
    const float nivel = proc.nivelEntrada.load();
    if (nivel > 0.02f && nivel > nivelLento * 1.7f && ahora - msLatido > 170.0)
    {
        msLatido = ahora;
        escena.golpe (1.0f);
        ondasEmisor.push_back (ahora);
    }
    nivelLento += (nivel - nivelLento) * (1.0f - std::exp (-escena.dt / (nivel > nivelLento ? 0.02f : 0.12f)));
    ondasEmisor.erase (std::remove_if (ondasEmisor.begin(), ondasEmisor.end(), [ahora] (double t) { return ahora - t > 1500.0; }), ondasEmisor.end());
}

// La nota del bombo: la letra grande, los Hz, cuánto le falta para estar justo y qué hacer. Cada golpe suelta una onda.
void Editor::pintarNota (juce::Graphics& g, juce::Rectangle<float> r)
{
    // con sostenidos y contando las octavas como el Live, que es donde se afina (en su piano el do central es C3)
    static const char* const N[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    auto letra = [] (int midi) { return juce::String (N[((midi % 12) + 12) % 12]); };
    const auto& n = proc.notaBombo.nota();
    const bool firme = n.hay && n.firme >= skzb::NotaBombo::FIRME, masOMenos = n.hay && ! firme && n.firme >= skzb::NotaBombo::MAS_O_MENOS;
    const int cents = juce::roundToInt (n.cents), cuanto = std::abs (cents);
    const bool justo = firme && cuanto <= 8;
    const auto L = letra (n.midi);
    const auto va = juce::String (juce::roundToInt (n.desde)) + T (" a ", " to ") + juce::String (juce::roundToInt (n.hasta)) + " Hz";
    notaTxt = n.hay ? L : juce::String();
    if (n.sorda) notaFrase = T ("El bombo entra, pero es puro golpe: no tiene una nota clara.", "The kick is coming in, but it is all punch: it has no clear note.");
    else if (! n.hay) notaFrase = T ("Tirá el bombo y acá te digo en qué nota está.", "Play the kick and I will tell you its note here.");
    else if (justo) notaFrase = T ("Está justo en ", "It is right on ") + L + ".";
    else if (firme && cuanto > 35) notaFrase = T ("Está entre ", "It sits between ") + letra (cents > 0 ? n.midi : n.midi - 1) + T (" y ", " and ") + letra (cents > 0 ? n.midi + 1 : n.midi)
                                               + T (": a ", ": ") + juce::String (cuanto) + T (" cents de ", " cents from ") + L + ".";
    else if (firme) notaFrase = T ("Está ", "It is ") + juce::String (cuanto) + (cents > 0 ? T (" cents arriba de ", " cents above ") : T (" cents abajo de ", " cents below ")) + L
                                + (cents > 0 ? T (". Para dejarlo justo, bajalo ", ". To put it right on, tune it down ") : T (". Para dejarlo justo, subilo ", ". To put it right on, tune it up "))
                                + juce::String (cuanto) + ".";
    else if (masOMenos) notaFrase = T ("Más o menos ", "Roughly ") + L + T (": la nota se va moviendo, de ", ": the pitch keeps moving, from ") + va + ".";
    else if (n.clara < 0.5f) notaFrase = T ("Casi no tiene nota: es más golpe que otra cosa. Lo más parecido es ", "It hardly has a note: it is mostly punch. The closest is ") + L + ".";
    else notaFrase = T ("No se queda en una nota: va de ", "It does not settle on a note: it goes from ") + va + T (". Lo más parecido es ", ". The closest is ") + L + ".";

    caja (g, r);
    g.saveState();
    g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
    const double ahora = ms();
    const float mov = escena.mov, late = escena.pulso, cx = r.getX() + 140.0f, cy = r.getY() + 128.0f, R = 74.0f, xd = r.getX() + 262.0f;
    const auto color = n.sorda ? cGris : ! n.hay ? cApagado : justo ? cSuma : firme || masOMenos ? cDorado : cGris;
    // las ondas: una por bombo, del color de la afinación; si es puro golpe, rotas
    for (const double t0 : ondasEmisor)
    {
        const float e = (float) ((ahora - t0) / 1500.0), ro = R + 150.0f * e, al = (1.0f - e) * (1.0f - e) * 0.8f * mov;
        if (e < 0.0f || e > 1.0f || al < 0.01f) continue;
        if (! n.sorda) { Escena::aro (g, color, cx, cy, ro, 1.0f + 4.0f * (1.0f - e), al); continue; }
        g.setColour (color.withAlpha (al));
        juce::Path p;
        for (int i = 0; i <= 90; ++i)
        {
            const float an = (float) i / 90.0f * 2.0f * PI, rr = ro + 13.0f * std::sin (an * 17.0f) * std::sin (an * 7.0f);
            const juce::Point<float> c (cx + std::cos (an) * rr, cy + std::sin (an) * rr);
            if (i == 0) p.startNewSubPath (c); else p.lineTo (c);
        }
        g.strokePath (p, juce::PathStrokeType (1.0f + 3.0f * (1.0f - e)));
    }
    Escena::mancha (g, color, cx, cy, 100.0f + 70.0f * late, mov * (0.22f + 0.6f * late) * (n.hay || n.sorda ? 1.0f : 0.5f));
    g.setColour (juce::Colour (0xff08090c));
    g.fillEllipse (cx - R, cy - R, 2.0f * R, 2.0f * R);
    g.setColour (color.withAlpha (0.45f + 0.55f * late));
    g.drawEllipse (cx - R, cy - R, 2.0f * R, 2.0f * R, 2.0f);
    {   // el nivel de lo que entra, como un arco alrededor de la letra
        const float nivel = proc.nivelEntrada.load(), db = nivel > 1.0e-5f ? 20.0f * std::log10 (nivel) : -100.0f, u = lim ((db + 48.0f) / 48.0f);
        if (u > 0.01f)
        {
            juce::Path p;
            p.addCentredArc (cx, cy, R - 7.0f, R - 7.0f, 0.0f, -0.75f * PI, (-0.75f + 1.5f * u) * PI, true);
            g.setColour (cHielo.withAlpha (0.55f));
            g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    texto (g, n.hay ? L : U ("\xe2\x80\x93"), cx, cy + 27.0f, fD (L.length() > 1 ? 66.0f : 80.0f, true), n.hay && (firme || masOMenos) ? color : cGris, CEN);

    titulo3 (g, T ("LA NOTA DEL BOMBO", "THE KICK'S NOTE"), r.getX() + 12.0f, r.getY() + 20.0f);
    const float yA = r.getY() + 130.0f, xa = xd + 6.0f, xb = r.getRight() - 30.0f, xm = 0.5f * (xa + xb);
    if (n.hay)
    {
        texto (g, coma (n.hz, 1) + " Hz", xd, r.getY() + 66.0f, fM (24.0f, true), firme ? cTexto : cPlata);
        texto (g, T ("En el Live: ", "In Live: ") + L + juce::String ((int) std::floor (n.midi / 12.0) - 2), xd, r.getY() + 88.0f, fT (12.5f), cGris);
    }
    // el afinador: en el medio está la nota justa; las puntas son la mitad del camino a las de al lado
    g.setColour (cPlata.withAlpha (0.2f));
    g.fillRoundedRectangle (xa, yA - 2.0f, xb - xa, 4.0f, 2.0f);
    for (int i = 0; i <= 10; ++i)
    {
        const float l = i == 5 ? 13.0f : i % 5 == 0 ? 9.0f : 5.0f;
        g.fillRect (xa + (xb - xa) * (float) i / 10.0f - 0.7f, yA - l, 1.4f, 2.0f * l);
    }
    if (n.hay)
    {
        Escena::mancha (g, cSuma, xm, yA, 40.0f, 0.28f * mov);
        if (firme || masOMenos)
        {
            centsVisto += (n.cents - centsVisto) * (1.0f - std::exp (-escena.dt / 0.14f));   // la bolita va, no salta
            if (escena.dt <= 0.0f || mov <= 0.01f) centsVisto = n.cents;
            const float xp = xm + juce::jlimit (-0.5f, 0.5f, centsVisto / 100.0f) * (xb - xa);
            g.setColour (color);
            g.fillRoundedRectangle (std::min (xm, xp), yA - 2.0f, std::max (1.0f, std::abs (xp - xm)), 4.0f, 2.0f);
            Escena::mancha (g, color, xp, yA, 24.0f + 20.0f * late, 0.5f + 0.5f * late);
            g.setColour (juce::Colours::white);
            g.fillEllipse (xp - 7.0f, yA - 7.0f, 14.0f, 14.0f);
        }
        texto (g, letra (n.midi - 1), xa, yA + 30.0f, fD (12.5f, true), cGris, CEN, 34.0f);
        texto (g, L, xm, yA + 30.0f, fD (12.5f, true), cTexto, CEN, 34.0f);
        texto (g, letra (n.midi + 1), xb, yA + 30.0f, fD (12.5f, true), cGris, CEN, 34.0f);
    }
    textoCorto (g, notaFrase, { xd, yA + 44.0f, r.getRight() - xd - 14.0f, r.getBottom() - yA - 52.0f }, fT (13.0f), n.hay ? cTexto : cPlata, juce::Justification::centredLeft, 3);
    zona (r, Z_NADA, 0, "La nota donde se queda el bombo después del golpe. Se mide sola con cada bombo que entra, también con el tema parado. 100 cents son un semitono.",
          "The note the kick settles on after the hit. It is measured on every kick that comes in, even with the song stopped. 100 cents are one semitone.", false);
    g.restoreState();
}

void Editor::pintarEmisor (juce::Graphics& g)
{
    latirEmisor();
    auto* canal = proc.canalActual();
    const bool manda = proc.emisorMandando.load(), suena = proc.hostSonando.load();
    const int oyentes = canal != nullptr ? canal->oyentes.load() : 0, emisores = canal != nullptr ? canal->emisores.load() : 1;
    const float x = 16.0f, w = baseW - 32.0f;
    const auto fE = fD (28.0f, true, 0.08f);
    texto (g, T ("EMISOR", "SENDER"), x, 90.0f, fE, manda ? cSuma : cGris);
    const float xe = x + ancho (fE, T ("EMISOR", "SENDER")) + 16.0f;
    textoCorto (g, T ("Le manda este bombo a los SKZ BINARY del canal ", "Sends this kick to the SKZ BINARYs on channel ") + juce::String (proc.e.canal)
                       + T (". No cambia el sonido.", ". It does not change the sound."),
                { xe, 60.0f, x + w - xe, 38.0f }, fT (13.0f), cPlata);

    pintarNota (g, { 10.0f, 104.0f, baseW - 20.0f, 250.0f });

    // el cable: los golpes viajan por el canal hacia el bajo; si no viaja nada, no está mandando. Al lado, qué está pasando.
    juce::Colour c = cGris;
    juce::String dice;
    if (emisores > 1) { c = cResta; dice = T ("Hay ", "There are ") + juce::String (emisores) + T (" emisores en el canal ", " senders on channel ") + juce::String (proc.e.canal) + T (": dejá uno solo o cambiá el canal.", ": keep only one or change the channel."); }
    else if (! suena) dice = T ("Esperando: el emisor manda cuando el tema está sonando.", "Waiting: the sender works while the song is playing.");
    else if (! manda) dice = T ("El plugin está apagado en el DAW: no manda.", "The plugin is bypassed in the DAW: it is not sending.");
    else if (oyentes <= 0) { c = cDorado; dice = T ("Mandando, pero todavía nadie escucha el canal ", "Sending, but nobody listens to channel ") + juce::String (proc.e.canal) + T (".", " yet."); }
    else { c = cSuma; dice = T ("Mandando · lo escuchan ", "Sending · listeners: ") + juce::String (oyentes); }
    const float yc = 374.0f, x0 = 92.0f, x1 = 196.0f;
    texto (g, T ("EL BOMBO", "THE KICK"), x, yc + 4.5f, fD (11.5f, true, 0.06f), juce::Colour (0xffff8a96));
    g.setColour (cPlata.withAlpha (0.18f));
    g.fillRect (x0, yc - 1.0f, x1 - x0, 2.0f);
    if (manda && escena.mov > 0.01f)
        for (const double t0 : ondasEmisor)
        {
            const float e = (float) ((ms() - t0) / 700.0);
            if (e < 0.0f || e > 1.0f) continue;
            const float xp = x0 + (x1 - x0) * e;
            Escena::mancha (g, cBrasa, xp, yc, 16.0f, 1.0f - 0.5f * e);
            g.setColour (juce::Colours::white);
            g.fillEllipse (xp - 3.0f, yc - 3.0f, 6.0f, 6.0f);
        }
    g.setColour (c);
    g.fillEllipse (x1 + 8.0f, yc - 4.0f, 8.0f, 8.0f);
    textoCorto (g, dice, { x1 + 24.0f, yc - 17.0f, x + w - x1 - 24.0f, 34.0f }, fT (12.5f), cPlata, juce::Justification::centredLeft, 2);

    const juce::Rectangle<float> c1 (10.0f, 396.0f, baseW - 20.0f, 94.0f);
    caja (g, c1);
    const float xi = c1.getX() + 12.0f, y0 = c1.getY() + 8.0f;
    titulo3 (g, T ("ESTE PLUGIN ESTÁ EN", "THIS PLUGIN IS ON"), xi, y0 + 10.0f);
    chip (g, { xi, y0 + 17.0f, 150.0f, 28.0f }, T ("EL BAJO", "THE BASS"), false, Z_ROL, Procesador::ROL_BAJO,
          "Volvé a esto si este SKZ BINARY va en la pista que tiene que bajar (el bajo). Se abre la ventana grande.",
          "Go back to this if this SKZ BINARY sits on the track that must duck (the bass). The big window opens.");
    chip (g, { xi + 154.0f, y0 + 17.0f, 170.0f, 28.0f }, T ("EL BOMBO (emisor)", "THE KICK (sender)"), true, Z_ROL, Procesador::ROL_BOMBO,
          "Este SKZ BINARY está en la pista del bombo: le manda el bombo a los demás sin rutear nada y no cambia el sonido.",
          "This SKZ BINARY is on the kick track: it sends the kick to the others with no routing and does not change the sound.");
    const float xs = c1.getRight() - 12.0f - 84.0f;
    titulo3 (g, T ("CANAL", "CHANNEL"), xs - (en ? 76.0f : 62.0f), y0 + 17.0f + 18.0f);
    chip (g, { xs, y0 + 19.0f, 24.0f, 24.0f }, U ("\xe2\x88\x92"), false, Z_CANAL, -1, "El canal: del 1 al 8. Lo escuchan los SKZ BINARY que tengan el mismo número.",
          "The channel: 1 to 8. The SKZ BINARYs with the same number listen to it.", proc.e.canal > 1);
    texto (g, juce::String (proc.e.canal), xs + 42.0f, y0 + 19.0f + 17.0f, fM (15.0f, true), cTexto, CEN, 30.0f);
    chip (g, { xs + 60.0f, y0 + 19.0f, 24.0f, 24.0f }, "+", false, Z_CANAL, 1, "El canal: del 1 al 8. Lo escuchan los SKZ BINARY que tengan el mismo número.",
          "The channel: 1 to 8. The SKZ BINARYs with the same number listen to it.", proc.e.canal < skzb::CANALES);
    const double fs = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 48000.0;
    const int msLat = juce::roundToInt (1000.0 * (double) proc.getLatencySamples() / fs);
    textoCorto (g, T ("Demora esta pista ", "It delays this track ") + juce::String (msLat) + T (" ms: el DAW lo compensa solo. ", " ms: the DAW compensates it. ")
                       + (esInstalada ? T ("Versión instalada.", "Installed version.") : T ("Copia de prueba.", "Test copy.")),
                { xi, y0 + 50.0f, c1.getWidth() - 24.0f, 30.0f }, fT (11.5f), cGris, juce::Justification::centredLeft, 2);
}
