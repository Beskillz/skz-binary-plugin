#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <mutex>

// SKZ BINARY · el emisor: cómo viaja el bombo de una pista a la otra sin rutear nada.
//
// Un SKZ BINARY puesto en la pista del bombo con el rol «EL BOMBO» anota acá lo que le entra. Los que están en el bajo (o en los
// pads, las voces…) con el mismo canal lo leen. Vale entre plugins del mismo formato adentro del mismo DAW (los VST3 entre sí,
// los CLAP entre sí): si el DAW corre cada plugin en un programa aparte, no se ven.
//
// Lo difícil: el DAW procesa las pistas en cualquier orden y en hilos distintos, y al exportar cambia el tamaño de los bloques.
// Por eso el bombo NO se lee «lo último que llegó»: cada muestra se anota con su lugar en la línea de tiempo del tema, y el que
// lee pide el lugar exacto que necesita, un margen atrás (más largo que un bloque). Así encuentra siempre lo mismo, se procese
// primero una pista o la otra. Ese margen se le declara al DAW como latencia y el DAW lo compensa.
namespace skzb
{
constexpr int CANALES = 8;
constexpr juce::int64 SIN_LUGAR = std::numeric_limits<juce::int64>::min();

struct Canal
{
    static constexpr int N = 1 << 17;                 // unos 2,7 s a 48 kHz
    static constexpr juce::int64 MASCARA = N - 1;

    Canal() : audio (new std::atomic<float>[(size_t) N]), marca (new std::atomic<juce::int64>[(size_t) N])
    {
        for (int i = 0; i < N; ++i) { audio[(size_t) i].store (0.0f, std::memory_order_relaxed); marca[(size_t) i].store (SIN_LUGAR, std::memory_order_relaxed); }
    }

    // El emisor: anota n muestras del bombo (en mono) que van desde el lugar «linea» de la línea de tiempo.
    void escribir (juce::int64 linea, const float* mono, int n) noexcept
    {
        if (linea != hasta.load (std::memory_order_relaxed)) desde.store (linea, std::memory_order_relaxed);   // saltó (loop, otro lugar del tema)
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 p = linea + i;
            const auto j = (size_t) (p & MASCARA);
            audio[j].store (mono[i], std::memory_order_relaxed);
            marca[j].store (p, std::memory_order_release);
        }
        hasta.store (linea + n, std::memory_order_release);
    }

    // El que escucha: la muestra del bombo de ese lugar. Si no está, devuelve 0; «tarde» dice si no está porque el emisor
    // todavía no llegó ahí (eso es lo que no tiene que pasar nunca).
    float leer (juce::int64 p, bool& tarde) const noexcept
    {
        const auto j = (size_t) (p & MASCARA);
        if (marca[j].load (std::memory_order_acquire) == p) return audio[j].load (std::memory_order_relaxed);
        if (p >= hasta.load (std::memory_order_acquire) && p >= desde.load (std::memory_order_relaxed)) tarde = true;
        return 0.0f;
    }

    bool vivo() const noexcept { return juce::Time::getMillisecondCounterHiRes() - latido.load (std::memory_order_relaxed) < 1000.0; }

    std::unique_ptr<std::atomic<float>[]> audio;
    std::unique_ptr<std::atomic<juce::int64>[]> marca;
    std::atomic<juce::int64> desde { SIN_LUGAR }, hasta { SIN_LUGAR };   // el tramo seguido que lleva anotado el emisor
    std::atomic<double> latido { -1.0e12 };       // cuándo procesó el emisor por última vez (milésimas del reloj)
    std::atomic<float> nivel { 0.0f };            // el pico del bombo en el último bloque
    std::atomic<int> emisores { 0 }, oyentes { 0 };
};

class Emisores
{
public:
    // Nunca se borra («*new»): los plugins guardan punteros a sus canales y los tocan al cerrarse, que puede ser cuando el
    // programa ya se está apagando. Si se borrara ahí, tocarían memoria devuelta (y en Mac la llave ya rota cierra el programa).
    static Emisores& todos() { static Emisores& e = *new Emisores(); return e; }

    // El canal se crea la primera vez que alguien lo pide (nunca desde el hilo del audio) y queda hasta que se cierra el DAW:
    // por eso se puede guardar el puntero.
    Canal* canal (int numero)
    {
        const std::lock_guard<std::mutex> g (llave);
        auto& c = lista[(size_t) juce::jlimit (0, CANALES - 1, numero - 1)];
        if (c == nullptr) c = std::make_unique<Canal>();
        return c.get();
    }

private:
    std::mutex llave;
    std::array<std::unique_ptr<Canal>, CANALES> lista;
};
} // namespace skzb
