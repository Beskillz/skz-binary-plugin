#pragma once
#include "PintarUtil.h"
#include <array>
#include <vector>

// SKZ BINARY · lo que se mueve: el cielo (estrellas y nebulosa), el sol, el terreno, las chispas y las ondas.
// Es la mezcla de los bocetos A y C. La
// ventana queda donde estaba y adentro del visor va el terreno: cada lomo es un golpe que ya pasó, con la forma del bombeo.
// Cómo está hecho para que no pese: nada se calcula de nuevo si no cambió. El terreno son «losas», imágenes de UN ciclo de la
// forma, hechas para ocho distancias; en cada cuadro solo se estampan más lejos o más cerca. Cuando cambia la forma se rehace una
// losa por cuadro, de adelante hacia atrás: el cambio se ve irse para el fondo.
// Con el MOVIMIENTO en 0 queda quieto y sin cielo: la misma información, nada más.
namespace skzb
{
class Escena
{
public:
    // el lienzo del visor y dónde va la forma adentro
    struct Lienzo { float x = 0, y = 0, w = 0, h = 0, x0 = 0, an = 1, yB = 0, alto = 1; };
    static constexpr int NP = 256;            // cuántos tramos tiene el perfil de un ciclo
    using Perfil = std::array<float, NP + 1>;

    // una vez por dibujo de la ventana: cuánto tiempo pasó y cómo viene la mano
    void avanzar (double ahoraMs, float movimiento, bool suena, float bpm);
    void golpe (float fuerza);                                      // entró un bombo: late todo
    void salpicar (float x, float y, int cuantas, float hacia, juce::Colour, float fuerza = 1.0f);
    bool viva() const { return ! chispas.empty() || paso > 0.02f || pulso > 0.02f || pendiente; }   // ¿queda algo moviéndose?

    void cielo (juce::Graphics&, float W, float H, float cx, float cy);
    // la forma de un ciclo (de 0 a 1, ya con cuánto baja) y cuánto sonó la pista en cada parte: con eso se hacen las losas
    void ponerPerfil (const Perfil& forma, const Perfil& nivel, double ahoraMs);
    void sol (juce::Graphics&, const Lienzo&);
    void terreno (juce::Graphics&, const Lienzo&);
    void volando (juce::Graphics&);                                 // las chispas

    static void mancha (juce::Graphics&, juce::Colour, float x, float y, float r, float alfa);   // una luz redonda
    static void aro (juce::Graphics& g, juce::Colour c, float x, float y, float r, float grosor, float alfa);   // un círculo que se agranda (las ondas de cada golpe)
    static void neon (juce::Graphics&, const juce::Path&, juce::Colour, float grosor, float halo);
    static float horizonte (const Lienzo& L) { return L.y + 74.0f; }

    float mov = 0.7f, pulso = 0.0f, pulsoLento = 0.0f, dt = 0.016f;
    double t = 0.0;                                                 // segundos desde que se abrió
    int losasHechas = 0;                                            // para las pruebas

private:
    struct Chispa { float x, y, vx, vy, v, d; juce::Colour c; };
    struct Estrella { float x, y, z, f; int color; };
    struct Losa { juce::Image img; float esc = 0.0f, an = 0.0f, alto = 0.0f; int version = -1; };
    static constexpr int DISTANCIAS = 8, VARIANTES = 2, LOMOS = 18;
    static constexpr float HONDO = 5.2f, ARRIBA = 8.0f, ABAJO = 60.0f;
    float azar() { return juce::Random::getSystemRandom().nextFloat(); }
    Estrella nueva();
    void hacerLosa (int distancia, int variante, const Lienzo&, float esc);

    std::vector<Chispa> chispas;
    std::vector<Estrella> estrellas;
    std::array<std::array<Losa, VARIANTES>, DISTANCIAS> losas;
    Perfil perfil {}, env {};
    int version = 0;
    bool pendiente = false;                                         // quedan losas viejas por rehacer
    double tAntes = -1.0, msEnv = -1.0e12, avance = 0.0;
    float paso = 0.0f;                                              // a cuántos lomos por segundo se va el terreno (frena y arranca suave)
};
} // namespace skzb
