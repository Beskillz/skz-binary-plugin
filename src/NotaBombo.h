#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

// SKZ BINARY · en qué nota está el bombo.
//
// Un bombo no arranca en su nota: empieza arriba y cae, y la nota que se escucha es donde se queda. Por eso no alcanza con mirar
// el pico del espectro. Acá se sigue la altura de cada golpe cada 5 ms (por parecido consigo mismo, vuelta contra vuelta) y la
// nota es donde más tiempo pasa sonando. Si no se queda en ningún lado, lo dice («firme» baja) en vez de inventar una.
//
// Son dos mitades. El hilo del audio solo junta: se queda con lo grave (20 a 300 Hz), a unas 3000 muestras por segundo, en un
// anillo de 5 segundos. La cuenta la hace la ventana cuando está abierta. Con la ventana cerrada no gasta nada más, y al abrirla
// todavía encuentra los últimos golpes (los silencios largos no se guardan, para no pisarlos).
// No usa JUCE: el probador lo corre suelto.
namespace skzb
{
class NotaBombo
{
public:
    struct Nota
    {
        bool hay = false;
        float hz = 0.0f;
        float clara = 0.0f;        // de 0 a 1: qué parte del golpe tiene una altura (lo demás es golpe, ruido o distorsión)
        float firme = 0.0f;        // de 0 a 1: qué parte del golpe se queda en esa nota (a menos de 60 cents)
        float desde = 0.0f, hasta = 0.0f;   // dónde arranca (pasado el golpe de la púa) y dónde termina, en Hz
        int midi = 0;              // la nota más cercana (60 es el do central)
        float cents = 0.0f;        // cuánto se corre de esa nota, de −50 a 50
        int golpes = 0;            // cuántos bombos se midieron
        bool sorda = false;        // el bombo se oye, pero es puro golpe: no hay una vuelta que se repita, así que no hay nota que decir
    };
    static constexpr float FIRME = 0.6f, MAS_O_MENOS = 0.4f;   // desde dónde es una nota segura, y desde dónde «más o menos»

    NotaBombo();
    void preparar (double fs);                       // con el audio parado; no reserva memoria
    void entra (const float* mono, int n) noexcept;  // el hilo del audio
    bool mirar();                                    // la ventana: mide lo que llegó. Verdadero si hubo un golpe nuevo
    const Nota& nota() const { return ultima; }

private:
    using i64 = std::int64_t;
    static constexpr int N = 1 << 14;                // unos 5,4 s a 3000 por segundo
    static constexpr i64 MASCARA = N - 1;

    // ── el hilo del audio
    struct Filtro
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void poner (bool alto, double f, double q, double fs);
        double paso (double x) noexcept { const double s = b0 * x + z1; z1 = b1 * x - a1 * s + z2; z2 = b2 * x - a2 * s; return s; }
    };
    std::array<Filtro, 3> filtros;
    int cadaCuantas = 16, cuenta = 0, quieto = 0, quietoMax = 3000;
    i64 w = 0;
    std::unique_ptr<std::atomic<float>[]> anillo;
    std::atomic<i64> escrito { 0 };
    std::atomic<double> frecuencia { 3000.0 };
    std::atomic<int> tanda { 0 };                    // sube con cada «preparar»: lo de antes ya no vale

    // ── la ventana
    struct Golpe { float hz = 0.0f, clara = 0.0f, firme = 0.0f, desde = 0.0f, hasta = 0.0f; };
    void pasoBloque();
    void cerrar (i64 fin);
    bool medir (i64 ini, i64 fin, Golpe&);
    void resumir();
    float en (i64 p) const { return y[(size_t) (p & MASCARA)]; }

    std::vector<float> y;                            // lo del anillo, copiado
    double f = 3000.0;
    int tandaVista = 0;
    i64 leido = 0;
    int largoBloque = 8, llevo = 0;
    float picoBloque = 0.0f;
    std::array<float, 64> bloques {};                // el nivel de cada 2,5 ms
    i64 nBloque = 0;
    bool adentro = false, huboGolpe = false;
    i64 inicio = 0;                                  // dónde arrancó el golpe que está sonando
    float picoGolpe = 0.0f, picoReciente = 0.0f;
    std::array<Golpe, 3> golpes {};                  // los últimos tres que se pudieron medir
    int nGolpes = 0, sordos = 0;                     // «sordos»: cuántos seguidos no tenían nota
    Nota ultima;
    std::vector<float> tramo;
    std::vector<double> acumE, parecido, mapa;
};
} // namespace skzb
