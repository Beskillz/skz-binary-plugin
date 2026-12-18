#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

// Colores, letras y utilidades de dibujo de SKZ BINARY (los mismos de SKZ COSMOS y de la marca).
namespace skz
{
namespace col
{
    const juce::Colour negro { 0xff050506 }, carbon { 0xff0d0e12 }, plata { 0xffc9d1d8 }, plataB { 0xff8c959d },
        brasa { 0xffff2a40 }, brasaO { 0xff7a1420 }, dorado { 0xfff8a900 }, hielo { 0xffcfe3ff }, ok { 0xff33d17a },
        blanco { 0xffffffff };
}

inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

// Las cachés de dibujo (letras, textos e íconos hechos imagen) se vacían cuando se cierra la última ventana, y además viven en
// memoria que nunca se devuelve («*new»): así no queda nada de JUCE para borrar cuando el programa ya se está apagando.
// Por qué: si quedaban llenas, se borraban al final de todo, DESPUÉS de que JUCE apagó lo suyo. En Windows eso trababa el DAW
// al sacar el plugin (lo arregló SKZ COSMOS en su 0.20.0); en Mac cerraba de golpe el programa anfitrión al salir («mutex lock
// failed»: lo encontró pluginval en la Mac de GitHub el 14/12/2026, con todas las pruebas ya pasadas).
inline std::vector<std::function<void()>>& vaciadores() { static auto& v = *new std::vector<std::function<void()>>(); return v; }
inline bool alVaciar (std::function<void()> f) { vaciadores().push_back (std::move (f)); return true; }
inline void vaciarCaches() { for (auto& f : vaciadores()) f(); }
inline int& ventanasAbiertas() { static int n = 0; return n; }   // solo se toca en el hilo de la interfaz
// Las letras se guardan la primera vez que se piden: buscarlas por nombre en cada texto de cada cuadro era caro.
// (Solo se usan al dibujar, que siempre pasa en el hilo de la interfaz.)
// El tamaño de las letras que eligió el usuario (chico, medio o grande): multiplica todas. Cada ventana pone el suyo antes de dibujar.
inline float& escalaLetra() { static float e = 1.0f; return e; }

inline juce::Font fuenteGuardada (int tipo, float h, bool negrita)
{
    h *= escalaLetra();
    static auto& guardadas = *new std::map<int, juce::Font>();
    static const bool anotada = alVaciar ([] { guardadas.clear(); });
    juce::ignoreUnused (anotada);
    const int clave = tipo * 100000 + juce::roundToInt (h * 10.0f) * 2 + (negrita ? 1 : 0);
    if (auto it = guardadas.find (clave); it != guardadas.end()) return it->second;
    // Las letras son las del sistema. En Mac no existen las de Windows: van las que más se les parecen (sin probar en una Mac todavía).
   #if JUCE_MAC
    static const char* const nombres[] { "DIN Alternate", "Menlo", "Helvetica Neue" };
   #else
    static const char* const nombres[] { "Bahnschrift", "Consolas", "Segoe UI" };
   #endif
    return guardadas.emplace (clave, juce::Font (juce::FontOptions (nombres[tipo], h, negrita ? juce::Font::bold : juce::Font::plain))).first->second;
}
inline juce::Font fTitulo (float h) { return fuenteGuardada (0, h, true); }
inline juce::Font fNumero (float h, bool negrita = false) { return fuenteGuardada (1, h, negrita); }
inline juce::Font fTexto (float h, bool negrita = false) { return fuenteGuardada (2, h, negrita); }

// Los tres colores con que se pinta lo que depende de la frecuencia: graves, medios y agudos. De fábrica son los de BE SKILLZ
// (brasa, dorado y hielo); se cambian con clic derecho → Colores. Cada ventana pone los suyos antes de dibujar.
struct Paleta { juce::Colour lo { 0xffff2a40 }, mi { 0xfff8a900 }, hi { 0xffcfe3ff }; };
inline Paleta& paleta() { static Paleta p; return p; }

// graves, medios y agudos, cada uno con su color (como las ondas a color de los CDJ)
inline juce::Colour colorFrec (float f)
{
    const auto& p = paleta();
    const float l = std::log2 (std::max (1.0f, f));
    const float a = std::log2 (150.0f), b = std::log2 (400.0f), c = std::log2 (2000.0f), d = std::log2 (5000.0f);
    if (l <= a) return p.lo;
    if (l < b) return p.lo.interpolatedWith (p.mi, (l - a) / (b - a));
    if (l <= c) return p.mi;
    if (l < d) return p.mi.interpolatedWith (p.hi, (l - c) / (d - c));
    return p.hi;
}
inline juce::Colour colorMezcla (float lo, float mi, float hi)
{
    const float s = lo + mi + hi + 1e-9f;
    auto canal = [&] (juce::uint8 x, juce::uint8 y, juce::uint8 z) { return (juce::uint8) juce::jlimit (0.0f, 255.0f, (lo * x + mi * y + hi * z) / s); };
    const auto& p = paleta();
    return juce::Colour (canal (p.lo.getRed(), p.mi.getRed(), p.hi.getRed()),
                         canal (p.lo.getGreen(), p.mi.getGreen(), p.hi.getGreen()),
                         canal (p.lo.getBlue(), p.mi.getBlue(), p.hi.getBlue()));
}
// Color de la forma de onda, como en los CDJ y en MiniMeters: graves rojo, medios verde, agudos azul. Si suena todo junto
// da blanco; bombo solo, rojo; bombo y medios, amarillo; platos, celeste. Los pesos compensan que los agudos traen menos energía.
inline juce::Colour colorBandas (float lo, float mi, float hi)
{
    const float a = lo, b = mi * 1.15f, c = hi * 2.3f;
    const float m = std::max (1.0e-6f, std::max (a, std::max (b, c)));
    // el exponente separa los colores: lo que manda se ve puro y lo demás lo tiñe apenas (con 0,8 todo se iba al blanco)
    const float r = std::pow (a / m, 1.5f), g = std::pow (b / m, 1.5f), z = std::pow (c / m, 1.5f);
    return juce::Colour ((juce::uint8) juce::jmin (255.0f, 255.0f * r + 50.0f * g + 60.0f * z),
                         (juce::uint8) juce::jmin (255.0f, 40.0f * r + 235.0f * g + 150.0f * z),
                         (juce::uint8) juce::jmin (255.0f, 64.0f * r + 110.0f * g + 255.0f * z));
}
inline juce::ColourGradient gradFrec (float x0, float x1, float fMin, float fMax, float alfa)
{
    const auto& p = paleta();
    juce::ColourGradient g (p.lo.withAlpha (alfa), x0, 0, p.hi.withAlpha (alfa), x1, 0, false);
    const float span = std::log2 (fMax / fMin);
    auto pos = [&] (float f) { return juce::jlimit (0.0f, 1.0f, std::log2 (f / fMin) / span); };
    g.addColour (pos (150), p.lo.withAlpha (alfa));
    g.addColour (pos (400), p.mi.withAlpha (alfa));
    g.addColour (pos (2000), p.mi.withAlpha (alfa));
    g.addColour (pos (5000), p.hi.withAlpha (alfa));
    return g;
}

// brillo: un sprite radial por color, guardado
inline const juce::Image& sprite (juce::Colour c)
{
    static auto& cache = *new std::map<juce::uint32, juce::Image>();
    static const bool anotada = alVaciar ([] { cache.clear(); });
    juce::ignoreUnused (anotada);
    const juce::uint32 k = c.withAlpha ((juce::uint8) 255).getARGB() & 0xfff8f8f8u;
    auto it = cache.find (k);
    if (it != cache.end()) return it->second;
    juce::Image img (juce::Image::ARGB, 64, 64, true);
    juce::Graphics g (img);
    juce::ColourGradient gr (juce::Colours::white, 32, 32, c.withAlpha (0.0f), 64, 32, true);
    gr.addColour (0.10, c.interpolatedWith (juce::Colours::white, 0.55f).withAlpha (0.95f));
    gr.addColour (0.30, c.withAlpha (0.42f));
    gr.addColour (0.65, c.withAlpha (0.10f));
    g.setGradientFill (gr);
    g.fillEllipse (0, 0, 64, 64);
    return cache.emplace (k, img).first->second;
}
inline void brillo (juce::Graphics& g, juce::Colour c, float x, float y, float r, float alfa)
{
    if (r < 0.5f || alfa <= 0.01f) return;
    g.setOpacity (juce::jlimit (0.0f, 1.0f, alfa));
    g.drawImage (sprite (c), juce::Rectangle<float> (x - r, y - r, r * 2, r * 2));
    g.setOpacity (1.0f);
}

inline juce::String fmtDb (float v, int dec = 1, bool signo = false)
{
    if (! std::isfinite (v)) return U ("\xe2\x80\x94");
    juce::String s (std::abs (v), dec);
    if (v < -0.0499f) return U ("\xe2\x88\x92") + s;
    return (signo && v > 0.0f ? "+" : "") + s;
}
inline juce::String fmtHz (float f)
{
    if (f >= 1000.0f)
    {
        auto s = juce::String (f / 1000.0f, f >= 10000.0f ? 1 : 2);
        if (s.containsChar ('.')) s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        return s + " kHz";
    }
    return juce::String (juce::roundToInt (f)) + " Hz";
}
inline juce::String nombreNota (int pc, bool en)
{
    static const char* es[] { "Do", "Do#", "Re", "Mi\xe2\x99\xad", "Mi", "Fa", "Fa#", "Sol", "La\xe2\x99\xad", "La", "Si\xe2\x99\xad", "Si" };
    static const char* in[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    if (pc < 0 || pc > 11) return U ("\xe2\x80\x94");
    return U (en ? in[pc] : es[pc]);
}

// controles con los colores de la casa
class Aspecto final : public juce::LookAndFeel_V4
{
public:
    Aspecto()
    {
        setColour (juce::ResizableWindow::backgroundColourId, col::negro);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff16181d));
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff1d2026));
        setColour (juce::TextButton::textColourOffId, col::plataB);
        setColour (juce::TextButton::textColourOnId, col::blanco);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff16181d));
        setColour (juce::ComboBox::textColourId, col::plata);
        setColour (juce::ComboBox::outlineColourId, col::plata.withAlpha (0.15f));
        setColour (juce::ComboBox::arrowColourId, col::plataB);
        setColour (juce::PopupMenu::backgroundColourId, col::carbon);
        setColour (juce::PopupMenu::textColourId, col::plata);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff1d2026));
        setColour (juce::PopupMenu::highlightedTextColourId, col::dorado);
        setColour (juce::Slider::thumbColourId, col::dorado);
        setColour (juce::Slider::trackColourId, col::dorado.withAlpha (0.6f));
        setColour (juce::Slider::backgroundColourId, col::plata.withAlpha (0.15f));
        setColour (juce::Label::textColourId, col::plata);
    }
    // un botón puede pedir letra más chica (propiedad «letra») cuando hay muchos en una fila angosta
    juce::Font getTextButtonFont (juce::TextButton& b, int altura) override
    {
        return fTexto (std::min ((float) (double) b.getProperties().getWithDefault ("letra", 14.0), (float) (altura - 10)));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return fTexto (13.5f); }
    juce::Font getPopupMenuFont() override { return fTexto (14.0f); }
};
} // namespace skz
