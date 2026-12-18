#pragma once
#include <algorithm>
#include <cmath>

// SKZ BINARY · el cursor del visor, parejo (0.2.1).
// El audio anota por dónde va el ciclo UNA vez por bloque: cada 1 a 45 ms según el DAW, y ni siquiera a intervalos parejos. La
// ventana dibuja 60 veces por segundo o más. Dibujar derecho lo anotado hace que el cursor avance a los saltos.
// Acá el cursor tiene velocidad propia (la del ciclo, que el audio también anota) y se corrige de a poco contra lo anotado; salta
// solo cuando el ciclo saltó de verdad (un disparo, un cambio de ritmo, un salto del tema). Va un bloque atrás de lo anotado: es
// lo que ya está en las ondas del visor y, más o menos, lo que está saliendo por los parlantes.
// No usa nada de JUCE: el programa de pruebas lo corre con relojes de mentira.
namespace skzb
{
// Cada cuánto llegan los bloques de audio, en milisegundos: el intervalo más largo de los últimos, que se va olvidando en un par
// de segundos. (Hay DAW que parten un bloque en pedacitos y los piden uno atrás del otro: el promedio diría «cada nada».)
struct Periodo
{
    double ms = 10.0, antes = -1.0;
    void bloque (double ahoraMs)
    {
        if (antes >= 0.0)
        {
            const double d = ahoraMs - antes;
            if (d >= 0.0 && d < 250.0) ms = std::clamp (std::max (d, ms * std::exp (-d / 2000.0)), 1.0, 60.0);
        }
        antes = ahoraMs;
    }
};

struct Seguidor
{
    double x = 0.0;            // por dónde va el cursor que se dibuja, de 0 a 1
    bool salto = false;        // en este cuadro saltó: las ondas hay que copiarlas enteras otra vez
    bool vivo = false;         // el audio está corriendo

    static constexpr double TAU_S = 0.08;     // en cuánto se corrige contra lo anotado
    static constexpr double SALTA_S = 0.03;   // un error más grande que esto (más un bloque) no se corrige: se salta

    static double vuelta (double v) { return v - std::floor (v); }

    // ahoraMs: el reloj de la ventana · xo: por dónde iba el ciclo al final del último bloque · vel: a qué velocidad, en ciclos por
    // segundo · msAnotado: cuándo se anotó · periodoMs: cada cuánto llegan los bloques · gira: el ciclo vuelve a empezar solo (a
    // TEMPO); si no, llega a 1 y se queda ahí hasta el disparo siguiente.
    double avanzar (double ahoraMs, double xo, double vel, double msAnotado, double periodoMs, bool gira)
    {
        const double dt = tAntes < 0.0 ? 0.0 : std::clamp ((ahoraMs - tAntes) / 1000.0, 0.0, 0.1);
        tAntes = ahoraMs;
        salto = false;
        const double edad = (ahoraMs - msAnotado) / 1000.0;
        vivo = edad < 0.25;
        const bool anda = vel > 1.0e-9;
        if (anda) velAntes = vel;
        const double per = std::clamp (periodoMs, 0.0, 60.0) / 1000.0;
        // Dónde tendría que estar: lo anotado es el final del bloque, y el cursor lo va recorriendo mientras llega el siguiente.
        double obj = xo;
        if (vivo && anda) obj += vel * (std::clamp (edad, 0.0, per + 0.02) - per);
        obj = gira ? vuelta (obj) : std::clamp (obj, 0.0, 1.0);
        if (! listo || ! vivo)
        {
            salto = ! listo || std::abs (obj - x) > 1.0e-9;
            x = obj;
            listo = true;
            return x;
        }
        if (anda)
        {
            x += vel * dt;
            double err = obj - x;
            if (gira) err -= std::round (err);
            if (std::abs (err) > vel * (SALTA_S + per)) { x = obj; salto = true; }
            else x += err * (1.0 - std::exp (-dt / TAU_S));
        }
        else   // el ciclo terminó y espera el disparo siguiente: llega al final con la velocidad que traía
        {
            const double err = obj - x;
            if (err > 0.0 && err <= velAntes * 0.1) x += std::min (err, velAntes * dt);
            else if (std::abs (err) > 1.0e-9) { x = obj; salto = true; }
        }
        x = gira ? vuelta (x) : std::clamp (x, 0.0, 1.0);
        return x;
    }

private:
    double tAntes = -1.0, velAntes = 0.0;
    bool listo = false;
};
} // namespace skzb
