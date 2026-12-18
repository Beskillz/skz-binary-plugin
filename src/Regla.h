#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// SKZ BINARY · la regla del visor (0.2.2).
// Sin JUCE: la usa la ventana para dibujar y el probador para comprobar que la regla dice la verdad (contra el motor).
//
// El visor muestra UN ciclo de la forma a lo ancho (x de 0 a 1). La regla dice qué lugar del compás cae en cada x, con los
// números del Ableton: compás · compás.tiempo · compás.tiempo.semicorchea, contando desde donde empieza el ciclo en el tema.
//   1 = donde cae el tiempo (el golpe del bombo) · 1.1.3 = el contratiempo · 1.2 = la negra que sigue
// Con FASE DEL LFO la forma arranca corrida y el «1» ya no queda en el borde; con LARGO (PWM) la primera mitad de la forma
// ocupa más o menos que medio ciclo; con SWING los ciclos se turnan uno largo y uno corto, y la regla es la del largo (el
// primero de cada par). Disparado por el bombo o por notas, el «1» es el disparo.
namespace skzb
{
struct Marca
{
    double x = 0.0;                        // dónde cae en el visor, de 0 a 1
    int nivel = 3;                         // 0 compás · 1 tiempo (negra) · 2 medio tiempo (el contratiempo) · 3 semicorchea
    int compas = 1, tiempo = 1, semi = 1;  // como lo escribe el Ableton (los tres desde 1)
    bool borde = false;                    // es el final del ciclo (el borde derecho del visor)
};

// el LARGO (PWM), la misma cuenta que hace el motor
inline double deformarCiclo (double u, double pwm)
{
    if (std::abs (pwm) <= 0.001) return u;
    const double medio = 0.5 + 0.45 * std::clamp (pwm, -1.0, 1.0);
    return u < medio ? 0.5 * u / medio : 0.5 + 0.5 * (u - medio) / (1.0 - medio);
}

// Por dónde va la forma (x de 0 a 1) cuando el tema está «negras» negras después de un comienzo de ciclo (con swing, de un
// comienzo de par). aTempo: el LFO atado al tempo (valen la fase y el swing); si no (BOMBO o MIDI), desde el disparo.
// segundo: con swing, ese momento cae en el ciclo corto del par (la regla no lo dibuja).
inline double xDelCiclo (double negras, double Lb, double fase, double swing, double pwm, bool aTempo, bool* segundo = nullptr)
{
    if (segundo != nullptr) *segundo = false;
    if (! (Lb > 0.0)) return 0.0;
    double u = 0.0;
    if (! aTempo) u = std::clamp (negras / Lb, 0.0, 1.0);
    else
    {
        const double v = negras / Lb + std::clamp (fase, 0.0, 1.0);
        if (swing > 0.001)
        {
            const double parte1 = 1.0 + 0.5 * std::min (swing, 1.0);
            double par = 0.5 * v;
            par = 2.0 * (par - std::floor (par));
            if (par < parte1) u = par / parte1;
            else
            {
                u = (par - parte1) / (2.0 - parte1);
                if (segundo != nullptr) *segundo = true;
            }
        }
        else u = v - std::floor (v);
    }
    return deformarCiclo (u, pwm);
}

// Las marcas de la regla, de a una semicorchea: dónde cae cada una en el visor y cómo se llama.
// Lb: lo que dura el ciclo, en negras · num/den: el compás del tema (4/4).
inline std::vector<Marca> marcasDeRegla (double Lb, int num, int den, double fase, double swing, double pwm, bool aTempo)
{
    std::vector<Marca> m;
    if (! (Lb > 0.0)) return m;
    if (num < 1) num = 4;
    if (den != 1 && den != 2 && den != 4 && den != 8 && den != 16) den = 4;
    const int semisPorTiempo = 16 / den;                          // en x/4, cuatro; en x/8, dos
    const int semisPorCompas = semisPorTiempo * num;
    const bool conSwing = aTempo && swing > 0.001;
    const double faseV = aTempo ? std::clamp (fase, 0.0, 1.0) : 0.0;
    const bool faseCero = faseV < 1.0e-6 || faseV > 1.0 - 1.0e-6;
    const double tramo = conSwing ? 2.0 * Lb : Lb;                // con swing se recorre el par entero y se dejan las del ciclo largo
    if (tramo * 4.0 > 1024.0) return m;
    auto nombrar = [&] (Marca& a, int k)
    {
        a.compas = k / semisPorCompas + 1;
        const int r = k % semisPorCompas;
        a.tiempo = r / semisPorTiempo + 1;
        a.semi = r % semisPorTiempo + 1;
        a.nivel = r == 0 ? 0 : a.semi == 1 ? 1 : (semisPorTiempo % 2 == 0 && a.semi - 1 == semisPorTiempo / 2) ? 2 : 3;
    };
    for (int k = 0; 0.25 * (double) k < tramo - 1.0e-9; ++k)
    {
        bool segundo = false;
        Marca a;
        a.x = xDelCiclo (0.25 * (double) k, Lb, faseV, swing, pwm, aTempo, &segundo);
        if (segundo) continue;
        nombrar (a, k);
        m.push_back (a);
    }
    // el final del ciclo, si cae justo en una semicorchea: es el borde derecho (sin fase ni swing, que lo corren de ahí)
    const double fin = Lb * 4.0;
    if (! conSwing && faseCero && std::abs (fin - std::round (fin)) < 1.0e-6)
    {
        Marca a;
        a.x = 1.0;
        a.borde = true;
        nombrar (a, (int) std::lround (fin));
        m.push_back (a);
    }
    std::sort (m.begin(), m.end(), [] (const Marca& a, const Marca& b) { return a.x < b.x; });
    return m;
}

// Cuánto vale un tramo de «negras» negras, dicho como figura.
// clase: 0 compases enteros (den = cuántos) · 1 figura derecha 1/den · 2 tresillo de 1/den · 3 1/den con puntillo · 4 otra cosa
struct ValorDeNota { int clase = 4; int den = 0; double negras = 0.0; };
inline ValorDeNota valorDeNota (double negras, double negrasPorCompas)
{
    ValorDeNota v;
    v.negras = negras;
    if (! (negras > 0.0)) return v;
    auto entero = [] (double a) { return std::abs (a - std::round (a)) < 1.0e-4 * std::max (1.0, std::abs (a)); };
    auto potencia = [&entero] (double a) -> int   // 1, 2, 4… 1024, o 0 si no es
    {
        if (! entero (a)) return 0;
        const int n = (int) std::lround (a);
        return n >= 1 && n <= 1024 && (n & (n - 1)) == 0 ? n : 0;
    };
    if (negrasPorCompas > 0.0 && entero (negras / negrasPorCompas) && negras / negrasPorCompas > 0.5)
    {
        v.clase = 0;
        v.den = (int) std::lround (negras / negrasPorCompas);
        return v;
    }
    const double d = 4.0 / negras;                               // 1/d de redonda
    if (const int p = potencia (d)) { v.clase = 1; v.den = p; return v; }
    if (const int p = potencia (d / 1.5)) { v.clase = 2; v.den = p; return v; }     // tres de estas entran en dos de 1/p
    if (const int p = potencia (d * 1.5)) { v.clase = 3; v.den = p; return v; }     // una vez y media 1/p
    return v;
}
} // namespace skzb
