#pragma once
#include "Editor.h"

// SKZ BINARY · lo que comparten las dos mitades de la ventana (el dibujo y las manos): los colores del boceto, las letras y
// las cuentas chicas para escribir números.
namespace bin
{
using namespace skz;

// Desde la 1.0.0 son los de SKZ COSMOS: casi negro, brasa, dorado y hielo, con los paneles transparentes para que se vea
// el cielo de atrás.
inline const juce::Colour cFondo { 0xff050506 }, cPanel { 0x9e0b0c11 }, cPanel2 { 0xd9131620 }, cLinea { 0x26cfe3ff }, cTexto { 0xfff4f7fd },
    cPlata { 0xffc9cfdb }, cGris { 0xff99a2b4 }, cHielo { 0xffcfe3ff }, cDorado { 0xfff8a900 }, cSuma { 0xff33d17a }, cResta { 0xffff2a40 },
    cChipOn { 0xffffd27a }, cApagado { 0xff6f7888 }, cNeutro { 0xff78808e }, cSobre { 0xff5a6378 }, cOscuro { 0xff0b0d12 }, cBrasa { 0xffff2a40 };
inline const float PI = juce::MathConstants<float>::pi;

// Las letras del boceto eran de la web (Chakra Petch, IBM Plex, JetBrains Mono). Acá van las del sistema, como en toda la
// familia: Bahnschrift para los títulos, Consolas para los números y Segoe UI para leer. «px» es el tamaño que tenía en el boceto.
inline juce::Font fD (float px, bool negrita = true, float em = 0.0f)
{
    auto f = fuenteGuardada (0, px * 1.2f, negrita);
    return em != 0.0f ? f.withExtraKerningFactor (em / 1.2f) : f;
}
inline juce::Font fM (float px, bool negrita = false) { return fNumero (px * 1.17f, negrita); }
inline juce::Font fT (float px, bool negrita = false) { return fTexto (px * 1.33f, negrita); }
inline float ancho (const juce::Font& f, const juce::String& s) { return pintar::anchoGuardado (f, s); }

// los decimales: con coma en castellano y con punto en inglés (el idioma es uno solo para todas las copias abiertas)
inline bool decimalConPunto = false;
inline juce::String coma (double v, int d) { const juce::String s (std::abs (v), d); return decimalConPunto ? s : s.replaceCharacter ('.', ','); }
inline juce::String signo (double v) { return v > 0.0 ? juce::String ("+") : v < 0.0 ? U ("\xe2\x88\x92") : juce::String(); }
inline juce::String fdb (double v) { return (v >= 0.0 ? juce::String ("+") : U ("\xe2\x88\x92")) + coma (v, 1) + " dB"; }
inline juce::String fgr (double grados)
{
    const int n = juce::roundToInt (grados);
    return signo ((double) n) + juce::String (std::abs (n)) + U ("\xc2\xb0");
}
inline int estadoDe (double v) { return v > 0.3 ? 0 : v < -0.3 ? 1 : 2; }
inline juce::String entorno (const char* n) { return juce::SystemStats::getEnvironmentVariable (n, {}); }
inline double ms() { return juce::Time::getMillisecondCounterHiRes(); }

// un texto largo que puede no entrar: hasta dos renglones, y si no, puntos suspensivos
inline void textoCorto (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, const juce::Font& f, juce::Colour c,
                        juce::Justification j = juce::Justification::centredLeft, int renglones = 2)
{
    // Acomodar un texto en renglones cuesta, y estos casi no cambian: va hecho una vez, como imagen guardada.
    if (s.isEmpty() || r.getWidth() < 4.0f || r.getHeight() < 4.0f) return;
    pintar::estampa (g, "tc" + s + "|" + juce::String (juce::roundToInt (f.getHeight() * 10.0f)) + (f.isBold() ? "b" : "n") + juce::String::toHexString ((int) c.getARGB())
                            + "|" + juce::String (j.getFlags()) + "|" + juce::String (renglones),
                     r.toNearestInt().toFloat(), 1.0f, [&] (juce::Graphics& gi, juce::Rectangle<float> z)
                     {
                         gi.setFont (f);
                         gi.setColour (c);
                         gi.drawFittedText (s, z.toNearestInt(), j, renglones, 0.92f);
                     });
}

// el color lleno de una celda de la tira: más vivo cuanto más suman o más se restan
struct Tinte { juce::Colour c; bool claro = false; };
inline Tinte tinte (double v)
{
    const int e = estadoDe (v);
    const double f = e == 0 ? std::min (1.0, v / 2.5) : e == 1 ? std::min (1.0, -v / 5.0) : 0.0;
    const float kk = e == 2 ? 0.55f : (float) (0.42 + 0.58 * f);
    const juce::Colour base (13, 15, 21);
    return { base.interpolatedWith (e == 0 ? cSuma : e == 1 ? cResta : cNeutro, kk), kk > 0.62f };
}
inline juce::Colour colorEstado (double v) { const int e = estadoDe (v); return e == 0 ? cSuma : e == 1 ? cResta : cNeutro; }
} // namespace bin
