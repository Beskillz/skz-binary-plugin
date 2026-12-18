#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// SKZ BINARY · las formas del bombeo.
// Una forma es una fila de puntos (x, y, t, tipo), con x e y de 0 a 1: x es el ciclo (0 = el golpe, 1 = el final del ritmo) e
// y es cuánto queda del bajo (0 = abajo del todo, 1 = sin tocar). «t» (de -1 a 1) dobla el tramo que SALE de ese punto y «tipo»
// dice cómo es ese tramo: 'c' curva, 's' ese, 'e' escalón. Las de fábrica y la del modo MANUAL están hechas igual.
// Son las mismas cuentas del boceto elegido (PLUGIN-SIDECHAIN/bocetos/src/motor.js).
namespace skzb
{
struct Punto
{
    float x = 0.0f, y = 0.0f, t = 0.0f;
    char tipo = 'c';
    bool operator== (const Punto& o) const { return x == o.x && y == o.y && t == o.t && tipo == o.tipo; }
};
using Puntos = std::vector<Punto>;

constexpr int MAX_PUNTOS = 16;   // cuántos puntos entran en una forma dibujada
constexpr int FILAS = 8;         // filas de la grilla del modo MANUAL
constexpr int N_FORMAS = 16;      // las seis primeras no cambian de número: van guardadas en los proyectos
constexpr double LN8 = 2.0794415416798357;

inline float tension (double k) { return (float) (std::log (k) / LN8); }

inline double tramoForma (char tipo, double t, double u)
{
    if (tipo == 'e') return u >= 1.0 ? 1.0 : 0.0;
    if (tipo == 's')
    {
        const double k = std::pow (8.0, t);
        return u < 0.5 ? 0.5 * std::pow (2.0 * u, k) : 1.0 - 0.5 * std::pow (2.0 * (1.0 - u), k);
    }
    const double k = std::pow (8.0, std::abs (t));
    return t >= 0.0 ? std::pow (u, k) : 1.0 - std::pow (1.0 - u, k);
}

inline double valorForma (const Puntos& p, double x)
{
    for (size_t i = 1; i < p.size(); ++i)
        if (x <= (double) p[i].x)
        {
            const auto& a = p[i - 1];
            const auto& b = p[i];
            const double dx = (double) b.x - (double) a.x;
            return dx < 1e-9 ? (double) a.y : (double) a.y + ((double) b.y - (double) a.y) * tramoForma (a.tipo, a.t, (x - (double) a.x) / dx);
        }
    return p.empty() ? 1.0 : (double) p.back().y;
}

struct FormaDeFabrica
{
    const char* es;
    const char* en;
    Puntos p;
};

inline const std::array<FormaDeFabrica, N_FORMAS>& formasDeFabrica()
{
    static const std::array<FormaDeFabrica, N_FORMAS> f { {
        { "Cl\xc3\xa1sica", "Classic", { { 0.0f, 0.0f, tension (1.6), 'c' }, { 0.45f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Corta", "Short", { { 0.0f, 0.0f, tension (1.3), 'c' }, { 0.2f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Larga", "Long", { { 0.0f, 0.0f, tension (2.2), 'c' }, { 0.9f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Recta", "Straight", { { 0.0f, 0.0f, 0.0f, 'c' }, { 0.6f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Escal\xc3\xb3n", "Step", { { 0.0f, 0.0f, 0.0f, 'c' }, { 0.28f, 0.0f, 1.0f / 3.0f, 's' }, { 0.38f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Contra", "Offbeat", { { 0.0f, 0.0f, tension (1.5), 'c' }, { 0.3f, 1.0f, 0.0f, 'c' }, { 0.36f, 1.0f, 1.0f / 3.0f, 's' },
                                 { 0.5f, 0.25f, 1.0f / 3.0f, 's' }, { 0.64f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        // Las diez que siguen (0.2.0) completan la grilla de 16, del tipo de las que traen los plugins de sidechain de un botón.
        // Son curvas propias, hechas con las mismas cuentas de arriba: no salen de ningún otro plugin.
        { "Seca", "Tight", { { 0.0f, 0.0f, 0.0f, 'c' }, { 0.05f, 0.0f, tension (1.2), 'c' }, { 0.16f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Golpe", "Punch", { { 0.0f, 0.0f, -tension (2.2), 'c' }, { 0.4f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Lenta", "Slow", { { 0.0f, 0.0f, tension (3.0), 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Rampa", "Ramp", { { 0.0f, 0.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Espera", "Hold", { { 0.0f, 0.0f, 0.0f, 'c' }, { 0.25f, 0.0f, 1.0f / 3.0f, 's' }, { 0.62f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Suave", "Soft", { { 0.0f, 0.0f, 1.0f / 3.0f, 's' }, { 0.7f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Doble", "Double", { { 0.0f, 0.0f, tension (1.5), 'c' }, { 0.3f, 1.0f, 0.0f, 'c' }, { 0.5f, 1.0f, 0.0f, 'c' },
                               { 0.5f, 0.0f, tension (1.5), 'c' }, { 0.8f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Anticipo", "Pre-duck", { { 0.0f, 0.0f, tension (1.6), 'c' }, { 0.45f, 1.0f, 0.0f, 'c' }, { 0.88f, 1.0f, 1.0f / 3.0f, 's' }, { 1.0f, 0.0f, 0.0f, 'c' } } },
        { "Cola", "Tail", { { 0.0f, 0.0f, -tension (1.8), 'c' }, { 0.15f, 0.6f, tension (1.3), 'c' }, { 0.9f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } } },
        { "Al rev\xc3\xa9s", "Reverse", { { 0.0f, 1.0f, tension (2.0), 'c' }, { 1.0f, 0.0f, 0.0f, 'c' } } },
    } };
    return f;
}

// La forma hecha tabla: es lo que lee el hilo del audio (no toca los puntos, que son de la ventana).
constexpr int NT = 4096;
using Tabla = std::array<float, NT + 1>;

inline void aTabla (const Puntos& p, Tabla& t)
{
    for (int i = 0; i <= NT; ++i)
        t[(size_t) i] = (float) std::clamp (valorForma (p, (double) i / (double) NT), 0.0, 1.0);
}

inline double deTabla (const Tabla& t, double x)
{
    if (! (x > 0.0)) return (double) t[0];
    if (x >= 1.0) return (double) t[(size_t) NT];
    const double p = x * (double) NT;
    const int a = (int) p;
    return (double) t[(size_t) a] + ((double) t[(size_t) a + 1] - (double) t[(size_t) a]) * (p - (double) a);
}

// El punto chico de un tramo va por donde pasa la curva: de dónde lo dejaron (m = a qué altura entre los dos puntos) sale
// cuánto se dobla el tramo.
inline float tensionDeManija (char tipo, double m)
{
    if (tipo == 's')
        return (float) std::clamp (std::log (std::log (2.0 * std::clamp (m, 0.002, 0.458)) / std::log (0.5)) / LN8, -1.0, 1.0);
    const double mm = std::clamp (m, 0.004, 0.996);
    return (float) (mm <= 0.5 ? std::min (1.0, std::log (std::log (mm) / std::log (0.5)) / LN8)
                              : -std::min (1.0, std::log (std::log (1.0 - mm) / std::log (0.5)) / LN8));
}

// Deja una fila de puntos como tiene que ser: de 2 a 16, el primero en x = 0, el último en x = 1, las x sin retroceder.
inline void arreglar (Puntos& p)
{
    if (p.size() > (size_t) MAX_PUNTOS) p.resize ((size_t) MAX_PUNTOS);
    if (p.size() < 2) { p = { { 0.0f, 0.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } }; return; }
    float antes = 0.0f;
    for (auto& q : p)
    {
        if (! std::isfinite (q.x)) q.x = antes;
        if (! std::isfinite (q.y)) q.y = 1.0f;
        if (! std::isfinite (q.t)) q.t = 0.0f;
        q.x = std::clamp (q.x, antes, 1.0f);
        q.y = std::clamp (q.y, 0.0f, 1.0f);
        q.t = std::clamp (q.t, -1.0f, 1.0f);
        if (q.tipo != 's' && q.tipo != 'e') q.tipo = 'c';
        antes = q.x;
    }
    p.front().x = 0.0f;
    p.back().x = 1.0f;
}

// Para guardarla en el proyecto: "x,y,t,c;x,y,t,s;…"
inline juce::String aTexto (const Puntos& p)
{
    juce::String s;
    for (const auto& q : p)
    {
        if (s.isNotEmpty()) s << ";";
        s << juce::String (q.x, 5) << "," << juce::String (q.y, 5) << "," << juce::String (q.t, 5) << "," << juce::String::charToString ((juce::juce_wchar) q.tipo);
    }
    return s;
}

inline bool deTexto (const juce::String& s, Puntos& p)
{
    Puntos nuevo;
    for (const auto& trozo : juce::StringArray::fromTokens (s, ";", ""))
    {
        const auto v = juce::StringArray::fromTokens (trozo, ",", "");
        if (v.size() < 2) continue;
        Punto q;
        q.x = v[0].getFloatValue();
        q.y = v[1].getFloatValue();
        q.t = v.size() > 2 ? v[2].getFloatValue() : 0.0f;
        q.tipo = v.size() > 3 && v[3].isNotEmpty() ? (char) v[3][0] : 'c';
        nuevo.push_back (q);
    }
    if (nuevo.size() < 2) return false;
    arreglar (nuevo);
    p = nuevo;
    return true;
}
} // namespace skzb
