#pragma once
#include "Estilo.h"

// Ayudas de dibujo que comparten los paneles.
namespace skz::pintar
{
inline float clampf (float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// Para afinar (SKZ_PERFIL=1): cuánto tarda cada tramo de un panel. El Editor dice dónde anotar; sin eso, no cuesta nada.
//   double tp = perfilAhora();  …dibujo…  perfilTramo ("gal 1 fijo", tp);  …más dibujo…  perfilTramo ("gal 2 puntos", tp);
inline std::map<juce::String, double>*& perfilDestino() { static std::map<juce::String, double>* d = nullptr; return d; }
inline double perfilAhora() { return perfilDestino() != nullptr ? juce::Time::getMillisecondCounterHiRes() : 0.0; }
inline void perfilTramo (const char* nombre, double& t0)
{
    if (auto* d = perfilDestino())
    {
        const double t = juce::Time::getMillisecondCounterHiRes();
        auto& m = (*d)[nombre];
        m += ((t - t0) - m) * 0.1;
        t0 = t;
    }
}

// Para medir (se cambia acá a mano): con esto en false, los títulos y los avisos se arman en cada cuadro, como antes.
inline bool& textosGuardados() { static bool b = true; return b; }

// El ancho de un texto, medido una sola vez (medirlo en cada cuadro es caro: hay que acomodar letra por letra).
inline float anchoGuardado (const juce::Font& f, const juce::String& s)
{
    if (! textosGuardados()) return juce::GlyphArrangement::getStringWidth (f, s);
    static auto& anchos = *new std::map<juce::String, float>();
    static const bool anotada = alVaciar ([] { anchos.clear(); });
    juce::ignoreUnused (anotada);
    const juce::String clave = s + "|" + f.getTypefaceName() + (f.isBold() ? "b" : "n") + juce::String (juce::roundToInt (f.getHeight() * 10.0f)) + "k"
                             + juce::String (juce::roundToInt (f.getExtraKerningFactor() * 100.0f));
    auto it = anchos.find (clave);
    if (it == anchos.end())
    {
        if (anchos.size() > 600) anchos.clear();
        it = anchos.emplace (clave, juce::GlyphArrangement::getStringWidth (f, s)).first;
    }
    return it->second;
}

// Las imágenes guardadas (textos, íconos, el logo) van como «imagen del sistema»: quedan en la placa de video y estamparlas es
// casi gratis. Medido: como imagen común, JUCE la convierte y la vuelve a subir a la placa en CADA dibujo, y eran unas 130 por
// cuadro. En false quedan comunes, para medir la diferencia.
inline bool& estampasNativas() { static bool b = true; return b; }
inline juce::Image aLaPlaca (const juce::Image& comun) { return estampasNativas() ? juce::NativeImageType().convert (comun) : comun; }

// Un texto que casi no cambia (un nombre, un cartel), hecho una vez y guardado como imagen: estamparlo cuesta mucho menos que
// escribirlo en cada cuadro (medido: lo caro de un panel son sus textos). Misma idea que «texto»: «y» es la línea de base.
inline void rotulo (juce::Graphics& g, const juce::String& s, float x, float y, const juce::Font& f, juce::Colour c,
                    juce::Justification j = juce::Justification::left)
{
    if (s.isEmpty() || c.getAlpha() == 0) return;
    struct Hecho { juce::Image img; float ancho = 0.0f, alto = 0.0f, base = 0.0f; };
    static auto& guardados = *new std::map<juce::String, Hecho>();
    static const bool anotada = alVaciar ([] { guardados.clear(); });
    juce::ignoreUnused (anotada);
    const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    const juce::String clave = s + "|" + f.getTypefaceName() + (f.isBold() ? "b" : "n") + juce::String (juce::roundToInt (f.getHeight() * 10.0f)) + "k"
                             + juce::String (juce::roundToInt (f.getExtraKerningFactor() * 100.0f)) + "|" + juce::String::toHexString ((int) (c.getARGB() & 0xffffffu))
                             + "|" + juce::String (juce::roundToInt (esc * 8.0f));
    auto it = guardados.find (clave);
    if (it == guardados.end())
    {
        if (guardados.size() > 600) guardados.clear();
        Hecho h;
        // El tamaño se elige para que caiga justo en píxeles de la pantalla: así la imagen se estampa uno a uno, sin estirarse ni
        // un pelo (con la pantalla al 150 %, un ancho impar la estiraba medio píxel y el texto quedaba blando).
        const int wpx = juce::jmax (1, (int) std::ceil ((juce::GlyphArrangement::getStringWidth (f, s) + 4.0f) * esc));
        const int hpx = juce::jmax (1, (int) std::ceil ((f.getHeight() + 2.0f) * esc));
        h.ancho = (float) wpx / esc;
        h.alto = (float) hpx / esc;
        h.base = f.getAscent() + 1.0f;
        h.img = juce::Image (juce::Image::ARGB, wpx, hpx, true, juce::SoftwareImageType());
        {
            juce::Graphics gi (h.img);
            gi.addTransform (juce::AffineTransform::scale (esc));
            gi.setFont (f);
            gi.setColour (c.withAlpha (1.0f));
            gi.drawText (s, juce::Rectangle<float> (2.0f, 1.0f, h.ancho - 2.0f, h.alto - 1.0f), juce::Justification::topLeft, false);
        }
        h.img = aLaPlaca (h.img);
        it = guardados.emplace (clave, std::move (h)).first;
    }
    const auto& h = it->second;
    float x0 = x - 2.0f;
    if (j.testFlags (juce::Justification::horizontallyCentred)) x0 = x - h.ancho * 0.5f;
    else if (j.testFlags (juce::Justification::right)) x0 = x - h.ancho + 2.0f;
    x0 = std::round (x0 * esc) / esc;                       // en un píxel justo: si no, queda borroso
    const float y0 = std::round ((y - h.base) * esc) / esc;
    g.setOpacity (c.getFloatAlpha());
    g.drawImage (h.img, juce::Rectangle<float> (x0, y0, h.ancho, h.alto));
    g.setOpacity (1.0f);
}

// texto con la línea de base en «y»; con centrado o a la derecha, «x» es el centro o el borde derecho.
// Los textos sin números (nombres, carteles, títulos) casi no cambian: van por «rotulo», que los guarda hechos.
inline void texto (juce::Graphics& g, const juce::String& s, float x, float y, const juce::Font& f, juce::Colour c,
                   juce::Justification j = juce::Justification::left, float ancho = 400.0f)
{
    // Probado y descartado (0.11.0): guardar también los textos con números (escalas, valores) no ahorra nada que se pueda medir.
    if (s.length() <= 72 && ! s.containsAnyOf ("0123456789")) { rotulo (g, s, x, y, f, c, j); return; }
    g.setFont (f);
    g.setColour (c);
    float x0 = x;
    if (j.testFlags (juce::Justification::horizontallyCentred)) x0 = x - ancho / 2;
    else if (j.testFlags (juce::Justification::right)) x0 = x - ancho;
    g.drawText (s, juce::Rectangle<float> (x0, y - f.getAscent(), ancho, f.getHeight()), j.getOnlyHorizontalFlags() | juce::Justification::top, false);
}

// Un dibujito fijo (un ícono) hecho una vez y guardado como imagen, por la misma razón.
template <typename Dibujar>
inline void estampa (juce::Graphics& g, const juce::String& clave, juce::Rectangle<float> donde, float alfa, Dibujar&& dibujar)
{
    static auto& guardadas = *new std::map<juce::String, juce::Image>();
    static const bool anotada = alVaciar ([] { guardadas.clear(); });
    juce::ignoreUnused (anotada);
    const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::jmax (1, juce::roundToInt (donde.getWidth() * esc)), h = juce::jmax (1, juce::roundToInt (donde.getHeight() * esc));
    const juce::String k = clave + "|" + juce::String (w) + "x" + juce::String (h);
    auto it = guardadas.find (k);
    if (it == guardadas.end())
    {
        if (guardadas.size() > 800) guardadas.clear();
        juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        {
            juce::Graphics gi (img);
            gi.addTransform (juce::AffineTransform::scale (esc));
            dibujar (gi, donde.withPosition (0.0f, 0.0f));
        }
        it = guardadas.emplace (k, aLaPlaca (img)).first;
    }
    g.setOpacity (juce::jlimit (0.0f, 1.0f, alfa));
    g.drawImage (it->second, juce::Rectangle<float> (std::round (donde.getX() * esc) / esc, std::round (donde.getY() * esc) / esc, donde.getWidth(), donde.getHeight()));
    g.setOpacity (1.0f);
}

// El fondo y el borde de un panel (un rectángulo de esquinas redondas). Medido: Windows calcula en el procesador, píxel por
// píxel, cada figura «redonda» grande, y los fondos de los paneles eran lo que más cargaba a los hilos gráficos. Acá el cuerpo va
// con rectángulos lisos (los hace la placa sola) y solo las cuatro esquinas, chiquitas, salen de una imagen guardada.
// En false vuelve a la forma de antes, para medir.
inline bool& marcosLivianos() { static bool b = true; return b; }
inline void marco (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fondo, juce::Colour borde, float radio = 10.0f)
{
    const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    auto enPixel = [esc] (float v) { return std::round (v * esc) / esc; };   // todo cae en píxeles enteros: las piezas calzan sin rendijas
    const float x0 = enPixel (r.getX()), y0 = enPixel (r.getY()), x1 = enPixel (r.getRight()), y1 = enPixel (r.getBottom()), q = enPixel (radio);
    if (! marcosLivianos() || x1 - x0 < 2.0f * q + 2.0f || y1 - y0 < 2.0f * q + 2.0f)
    {
        g.setColour (fondo); g.fillRoundedRectangle (r, radio);
        g.setColour (borde); g.drawRoundedRectangle (r.reduced (0.5f), radio, 1.0f);
        return;
    }
    const float w = x1 - x0, h = y1 - y0;
    g.setColour (fondo);
    g.fillRect (juce::Rectangle<float> (x0 + q, y0, w - 2.0f * q, h));
    g.fillRect (juce::Rectangle<float> (x0, y0 + q, q, h - 2.0f * q));
    g.fillRect (juce::Rectangle<float> (x1 - q, y0 + q, q, h - 2.0f * q));
    g.setColour (borde);
    g.fillRect (juce::Rectangle<float> (x0 + q, y0, w - 2.0f * q, 1.0f));
    g.fillRect (juce::Rectangle<float> (x0 + q, y1 - 1.0f, w - 2.0f * q, 1.0f));
    g.fillRect (juce::Rectangle<float> (x0, y0 + q, 1.0f, h - 2.0f * q));
    g.fillRect (juce::Rectangle<float> (x1 - 1.0f, y0 + q, 1.0f, h - 2.0f * q));
    const juce::String clave = "marco" + juce::String::toHexString ((int) fondo.getARGB()) + juce::String::toHexString ((int) borde.getARGB()) + "r" + juce::String (juce::roundToInt (radio * 10.0f));
    for (int k = 0; k < 4; ++k)   // las esquinas: arriba a la izquierda, arriba a la derecha, abajo a la izquierda, abajo a la derecha
    {
        const bool der = (k & 1) != 0, abajo = (k & 2) != 0;
        estampa (g, clave + juce::String (k), juce::Rectangle<float> (der ? x1 - q : x0, abajo ? y1 - q : y0, q, q), 1.0f,
                 [=] (juce::Graphics& gi, juce::Rectangle<float> z)
                 {
                     // un rectángulo redondo grande del que en esta imagen entra solo la esquina que toca
                     const juce::Rectangle<float> todo (der ? z.getRight() - 4.0f * q : z.getX(), abajo ? z.getBottom() - 4.0f * q : z.getY(), 4.0f * q, 4.0f * q);
                     gi.setColour (fondo); gi.fillRoundedRectangle (todo, radio);
                     gi.setColour (borde); gi.drawRoundedRectangle (todo.reduced (0.5f), radio, 1.0f);
                 });
    }
}

// texto centrado en «cx» con borde oscuro (para leer números encima de un brillo)
inline void textoConBorde (juce::Graphics& g, const juce::String& s, float cx, float y, const juce::Font& f, juce::Colour c, float borde)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0, 0);
    const auto caja = ga.getBoundingBox (0, -1, true);
    juce::Path p;
    ga.createPath (p);
    p.applyTransform (juce::AffineTransform::translation (cx - caja.getCentreX(), y));
    if (borde > 0)
    {
        g.setColour (juce::Colour (0xb8050506));
        g.strokePath (p, juce::PathStrokeType (borde, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.fillPath (p);
}
} // namespace skz::pintar
