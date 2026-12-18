#pragma once
#include "Motor.h"
#include <cstdint>

// SKZ BINARY · el tema de muestra de la app suelta: un bombo en negras y tres bajos para elegir, a 128 BPM, cuatro compases.
// Son los mismos sonidos del boceto elegido (PLUGIN-SIDECHAIN/bocetos/src/motor.js) y del banco de pruebas: así la app suena
// igual que en el boceto. El plugin no usa nada de esto.
namespace skzb
{
struct Demo
{
    static constexpr double BPM = 128.0;
    static constexpr int NEGRAS = 16, BAJOS = 3;
    std::vector<float> bombo;
    std::array<std::vector<float>, BAJOS> bajo;   // 0: rodante con notas · 1: notas largas · 2: pegado y al revés
    int largo = 0;

    void hacer (double fs)
    {
        const double DOSPI = juce::MathConstants<double>::twoPi, PI = juce::MathConstants<double>::pi;
        const double negra = 60.0 / BPM, sem = negra / 4.0, dur = (double) NEGRAS * negra;
        const int n = juce::roundToInt (dur * fs);
        largo = n;
        auto mod = [n] (int i) { return ((i % n) + n) % n; };

        // un bombo: un seno que cae de 180 a 50 Hz, con un clic de ruido arriba
        const int nk = juce::roundToInt (0.45 * fs);
        std::vector<double> kb ((size_t) nk), clic ((size_t) nk);
        {
            std::uint32_t a = 7u;
            auto azar = [&a]
            {
                a += 0x6D2B79F5u;
                std::uint32_t t = (a ^ (a >> 15)) * (1u | a);
                t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
                return (double) (t ^ (t >> 14)) / 4294967296.0;
            };
            Biquad pa;
            pa.poner (true, 2000.0, fs);
            double fase = 0.0, picoC = 0.0, pico = 0.0;
            for (int i = 0; i < nk; ++i)
            {
                const double t = (double) i / fs, f = 50.0 + 130.0 * std::exp (-t / 0.012);
                fase += DOSPI * f / fs;
                kb[(size_t) i] = std::sin (fase) * (1.0 - std::exp (-t / 0.0005)) * std::exp (-t / 0.18);
                const double ru = (azar() + azar() + azar() - 1.5) * 2.0 * std::exp (-t / 0.0015);
                const double y = pa.paso (ru);
                clic[(size_t) i] = y;
                picoC = std::max (picoC, std::abs (y));
            }
            const int fade = juce::roundToInt (0.02 * fs);
            for (int i = 0; i < nk; ++i)
            {
                kb[(size_t) i] += 0.15 * clic[(size_t) i] / (picoC + 1.0e-12);
                if (i >= nk - fade) kb[(size_t) i] *= (double) (nk - 1 - i) / (double) fade;
                pico = std::max (pico, std::abs (kb[(size_t) i]));
            }
            for (auto& v : kb) v *= 0.9 / pico;
        }
        std::vector<double> golpes;
        for (int i = 0; i < NEGRAS; ++i) golpes.push_back ((double) i * negra);
        golpes.push_back (15.5 * negra);   // el último es un bombo de más
        std::vector<double> k ((size_t) n, 0.0);
        const int H = (int) golpes.size();
        for (int h = 0; h < H; ++h)
        {
            const int i0 = juce::roundToInt (golpes[(size_t) h] * fs);
            const int hueco = juce::roundToInt (((h + 1 < H ? golpes[(size_t) h + 1] : dur) - golpes[(size_t) h]) * fs);
            const int lk = std::min (nk, hueco), corte = juce::roundToInt (0.003 * fs);
            for (int j = 0; j < lk; ++j)
                k[(size_t) mod (i0 + j)] += kb[(size_t) j] * (lk < nk && j >= lk - corte ? (double) (lk - 1 - j) / (double) corte : 1.0);
        }
        bombo.assign ((size_t) n, 0.0f);
        for (int i = 0; i < n; ++i) bombo[(size_t) i] = (float) k[(size_t) i];

        // los bajos: una nota es un seno con dos armónicos, que entra en 3 ms y sale en 15
        auto nota = [&] (std::vector<double>& b, double t0, double d, double f, double fase0)
        {
            const int i0 = juce::roundToInt (t0 * fs), m = juce::roundToInt ((d + 0.015) * fs), at = juce::roundToInt (0.003 * fs), s = juce::roundToInt (0.015 * fs);
            for (int j = 0; j < m; ++j)
            {
                const double w = DOSPI * f * (double) j / fs + fase0;
                double env = 1.0;
                if (j < at) env = 0.5 - 0.5 * std::cos (PI * (double) j / (double) at);
                else if (j >= m - s) env = 0.5 + 0.5 * std::cos (PI * (double) (j - (m - s)) / (double) s);
                b[(size_t) mod (i0 + j)] += 0.5 * env * (std::sin (w) + 0.30 * std::sin (2.0 * w) + 0.12 * std::sin (3.0 * w));
            }
        };
        for (int cual = 0; cual < BAJOS; ++cual)
        {
            std::vector<double> b ((size_t) n, 0.0);
            if (cual == 0)
            {
                const double compas[4][3] { { 49.0, 49.0, 49.0 }, { 49.0, 49.0, 98.0 }, { 49.0, 49.0, 49.0 }, { 49.0, 58.27, 43.65 } };
                for (int i = 0; i < NEGRAS; ++i)
                    for (int j = 1; j <= 3; ++j) nota (b, (double) i * negra + (double) j * sem, sem - 0.02, compas[i % 4][j - 1], 0.0);
            }
            else if (cual == 1)
            {
                const double f[4] { 43.65, 55.0, 49.0, 73.42 };
                for (int c = 0; c < 4; ++c) nota (b, (double) c * 4.0 * negra - 0.002, 4.0 * negra - 0.03, f[c], 0.0);
            }
            else
            {
                const double desfase = DOSPI * 130.0 * 0.012 + PI;
                for (int i = 0; i < NEGRAS; ++i) nota (b, (double) i * negra, i == NEGRAS - 1 ? 0.2 : 0.40, 50.0, desfase);
            }
            bajo[(size_t) cual].assign ((size_t) n, 0.0f);
            for (int i = 0; i < n; ++i) bajo[(size_t) cual][(size_t) i] = (float) b[(size_t) i];
        }
    }
};
} // namespace skzb
