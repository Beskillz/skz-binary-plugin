#include "EditorComun.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
#include <thread>

// SKZ BINARY · la ventana, segunda mitad: las manos. El mouse, las teclas, lo que se lee del motor para escribir la frase,
// FIX, Actualizar y las pruebas automáticas.
using namespace bin;

namespace
{
    struct Red { const char* nombre; const char* url; };
    const Red REDES[] = {
        { "Instagram",         "https://www.instagram.com/beskillz.music" },
        { "SoundCloud",        "https://soundcloud.com/beskillz" },
        { "Spotify",           "https://open.spotify.com/artist/3Nhg1M2RXA1gwTpSnS7TW2" },
        { "YouTube",           "https://www.youtube.com/@Beskillzmusic" },
        { "Beatport",          "https://www.beatport.com/artist/be-skillz/1268777" },
        { "TikTok",            "https://www.tiktok.com/@beskillz" },
        { "beskillzmusic.com", "https://beskillzmusic.com" } };
    const int N_REDES = (int) (sizeof (REDES) / sizeof (REDES[0]));
    const juce::ModifierKeys SIN_TECLAS;
    const double PI_D = juce::MathConstants<double>::pi;
}

// ───────────── buscar en lo dibujado ─────────────
const Editor::Zona* Editor::zonaEn (juce::Point<float> p) const
{
    for (auto it = zonas.rbegin(); it != zonas.rend(); ++it)
        if (it->r.contains (p)) return &*it;
    return nullptr;
}

const Editor::Zona* Editor::zonaDe (int id, int dato) const
{
    for (const auto& z : zonas)
        if (z.id == id && z.dato == dato) return &z;
    return nullptr;
}

// El punto o el punto chico que está debajo del mouse: primero los puntos (son los que mandan), después los chicos.
const Editor::Manija* Editor::cerca (const std::vector<Manija>& m, juce::Point<float> p) const
{
    const Manija* mejor = nullptr;
    float d2 = 12.0f * 12.0f;
    for (const auto& q : m)
        if (! q.curva)
        {
            const float d = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y);
            if (d <= d2) { d2 = d; mejor = &q; }
        }
    if (mejor != nullptr) return mejor;
    d2 = 11.0f * 11.0f;
    for (const auto& q : m)
        if (q.curva)
        {
            const float d = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y);
            if (d <= d2) { d2 = d; mejor = &q; }
        }
    return mejor;
}

// de la pantalla a la forma (x e y de 0 a 1); con el imán, pegado a la grilla
juce::Point<float> Editor::aValor (juce::Point<float> p, bool libre) const
{
    const auto G = geoVisor();
    float x = juce::jlimit (0.0f, 1.0f, (p.x - G.x0) / G.an), y = juce::jlimit (0.0f, 1.0f, (G.yB - p.y) / G.alto);
    if (proc.e.iman && ! libre)
    {
        x = std::round (x * (float) proc.e.grilla) / (float) proc.e.grilla;
        y = std::round (y * (float) skzb::FILAS) / (float) skzb::FILAS;
    }
    return { x, y };
}

juce::String Editor::getTooltip()
{
    if (agarre != Z_NADA) return {};
    if (const auto* z = zonaEn (raton); z != nullptr && z->es != nullptr && z->in != nullptr) return U (en ? z->in : z->es);
    return {};
}

// ───────────── cambiar cosas ─────────────
void Editor::abrirGesto (juce::AudioParameterFloat& p)
{
    cerrarGesto();
    gesto = &p;
    p.beginChangeGesture();
}

void Editor::cerrarGesto()
{
    if (gesto != nullptr) gesto->endChangeGesture();
    gesto = nullptr;
}

void Editor::ponerParam (juce::AudioParameterFloat& p, float valor)
{
    const bool suelto = gesto != &p;
    if (suelto) p.beginChangeGesture();
    Procesador::mover (p, valor);
    if (suelto) p.endChangeGesture();
}

void Editor::ponerRango (int cual, float valor)
{
    float mn, mx, salto, fabrica;
    limitesRango (cual, mn, mx, salto, fabrica);
    valor = juce::jlimit (mn, mx, std::round (valor / salto) * salto);
    switch (cual)
    {
        case R_MOVER:   // es de la ventana, no del sonido: se guarda con el idioma y el tamaño, cuando dejó de moverse
            movimiento = valor / 100.0f;
            proc.ajustes.setProperty ("movimiento", juce::roundToInt (valor), nullptr);
            escalaSucia = true;
            tEscala = ms();
            break;
        case R_GIRO: ponerParam (*proc.pGiro, valor); break;
        case R_CORRER: ponerParam (*proc.pCorrer, valor); break;
        case R_CORTE: proc.e.corte = valor; proc.aplicar (agarre != Z_RANGO); break;      // mientras se arrastra no se le avisa al DAW en cada paso
        case R_UMBRAL: proc.e.umbral = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
        case R_FASE: proc.e.fase = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
        case R_SWING: proc.e.swing = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
        case R_PWM: proc.e.pwm = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
        case R_CUANTO: proc.e.faseCuanto = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
        default: proc.e.suave = valor / 100.0f; proc.aplicar (agarre != Z_RANGO); break;
    }
    repaint();
}

void Editor::leerMovimiento()
{
    static const juce::String fijo = entorno ("SKZ_MOVIMIENTO");   // para las fotos y para medir
    movimiento = juce::jlimit (0.0f, 1.0f, (fijo.isNotEmpty() ? fijo.getFloatValue() : (float) (double) proc.ajustes.getProperty ("movimiento", 70)) / 100.0f);
}

void Editor::cambio()
{
    proc.aplicar();
    repaint();
}

void Editor::guardarPaso()
{
    historia.push_back ({ proc.e.puntos, sel, proc.e.propia, proc.e.forma });
    if (historia.size() > 40) historia.erase (historia.begin());
}

void Editor::ponerPuntos (const skzb::Puntos& p, int elegido)
{
    proc.e.puntos = p;
    proc.e.propia = true;
    sel = elegido;
    cambio();
}

void Editor::ponerTipo (int i, char tipo)
{
    auto P = proc.e.puntos;
    if (i < 0 || i >= (int) P.size() - 1) return;
    guardarPaso();
    auto& q = P[(size_t) i];
    q.tipo = tipo;
    if (tipo == 's' && std::abs (q.t) < 0.05f) q.t = 1.0f / 3.0f;   // una ese derecha no es una ese
    ponerPuntos (P, i);
}

void Editor::deshacer()
{
    if (historia.empty()) return;
    const auto h = historia.back();
    historia.pop_back();
    proc.e.puntos = h.p;
    proc.e.propia = h.propia;
    proc.e.forma = h.forma;
    sel = h.sel;
    cambio();
}

void Editor::elegirForma (int i)
{
    i = juce::jlimit (0, skzb::N_FORMAS - 1, i);
    if (proc.e.manual)   // en MANUAL la carga en el visor para retocarla (y se puede deshacer)
    {
        guardarPaso();
        proc.e.puntos = skzb::formasDeFabrica()[(size_t) i].p;
        proc.e.propia = false;
        sel = -1;
    }
    proc.e.forma = i;
    cambio();
}

void Editor::ponerIdioma (bool ingles)
{
    const bool cambia = ingles != en;
    en = ingles;
    bRedes.setTooltip (T ("BE SKILLZ: mis redes. Seguime: es gratis y me ayuda un montón.", "BE SKILLZ: my links. Follow me: it is free and helps a lot."));
    if (cambia)
    {
        proc.ajustes.setProperty ("idioma", en ? "en" : "es", nullptr);
        proc.guardarGlobal();
    }
    repaint();
}

void Editor::ponerAvanzado (bool si)
{
    if (si == avanzado) return;
    avanzado = si;
    // Queda anotado en el plugin y en ningún otro lado (ni en el proyecto ni en los ajustes de la PC): cada SKZ BINARY que se pone
    // arranca en SENCILLO, y el que pasaste a AVANZADO sigue en AVANZADO aunque escondas y vuelvas a mostrar su ventana.
    proc.ajustes.setProperty ("avanzado", si, nullptr);
    cerrarGesto();
    agarre = Z_NADA;
    sel = -1;
    repaint();
}

// El estado cambió sin pasar por la ventana (el DAW abrió un proyecto con la ventana a la vista).
void Editor::sincronizar()
{
    cerrarGesto();
    agarre = Z_NADA;
    sel = -1;
    historia.clear();
    en = proc.ajustes.getProperty ("idioma").toString() == "en";
    avanzado = (bool) proc.ajustes.getProperty ("avanzado");
    leerMovimiento();
    ponerIdioma (en);
    acomodarVentana();
    repaint();
}

// ───────────── el mouse ─────────────
void Editor::abajo (juce::Point<float> p, juce::ModifierKeys mods)
{
    raton = p;
    const auto* z = zonaEn (p);
    if (z != nullptr && z->id == Z_VISOR && ! avanzado && ! chico && mods.isPopupMenu()) { menuMovimiento(); return; }   // en SENCILLO la forma no se dibuja: el clic derecho es para el movimiento
    if (z == nullptr || ! z->vale) return;
    const int id = z->id, dato = z->dato;
    const auto r = z->r;

    if (mods.isPopupMenu())
    {
        if (id == Z_ACT) menuActualizar();
        else if (id == Z_VISOR && proc.e.manual)   // el tramo que está debajo del mouse cambia de clase: curva, ese, escalón
        {
            const auto& P = proc.e.puntos;
            const int n = (int) P.size();
            const auto G = geoVisor();
            const auto mj = manijas (G);
            int i = -1;
            if (const auto* m = cerca (mj, p)) i = m->i;
            else
            {
                const float x = (p.x - G.x0) / G.an;
                for (int j = 0; j + 1 < n; ++j)
                    if (P[(size_t) j + 1].x > P[(size_t) j].x && x >= P[(size_t) j].x && x <= P[(size_t) j + 1].x) { i = j; break; }
            }
            if (i >= 0 && i < n - 1) ponerTipo (i, P[(size_t) i].tipo == 'c' ? 's' : P[(size_t) i].tipo == 's' ? 'e' : 'c');
        }
        repaint();
        return;
    }

    switch (id)
    {
        case Z_SIMPLE: ponerAvanzado (false); break;
        case Z_AVANZADO: ponerAvanzado (true); break;
        case Z_ES: ponerIdioma (false); break;
        case Z_EN: ponerIdioma (true); break;
        case Z_FIX: botonFix(); break;
        case Z_MANUAL: abrirInstructivo(); break;
        case Z_ACT:
            if (hayNovedad()) mostrarActualizacion (busquedaSola().n); else botonActualizar();
            break;
        case Z_VERSION:
            if (hayNovedad()) mostrarActualizacion (busquedaSola().n);
            break;
        case Z_TOCAR: proc.demoTocando.store (! proc.demoTocando.load()); break;
        case Z_DEMO: proc.demoBajo.store (dato); break;
        case Z_PERILLA:
            agarre = Z_PERILLA;
            agarreY = p.y;
            agarreV = proc.pBaja->get();
            abrirGesto (*proc.pBaja);
            break;
        case Z_FORMA: elegirForma (dato); break;
        case Z_RITMO:
            proc.e.ritmo = dato;
            if (! avanzado) proc.e.ritmoTipo = 0;   // en SENCILLO no hay tresillo ni puntillo a la vista: elegir un ritmo los saca
            cambio();
            break;
        case Z_TIPO_RITMO: proc.e.ritmoTipo = proc.e.ritmoTipo == dato ? 0 : dato; cambio(); break;   // otro clic en el que está puesto lo saca
        case Z_DISPARA: proc.e.dispara = dato; cambio(); break;
        case Z_LLEGA: proc.e.llega = dato; cambio(); break;
        case Z_ROL:
            if (proc.e.rol != dato)
            {
                proc.e.rol = dato;
                cambio();
                acomodarVentana();
            }
            break;
        case Z_CANAL: proc.e.canal = juce::jlimit (1, (int) skzb::CANALES, proc.e.canal + dato); cambio(); break;
        case Z_TODO: proc.e.todo = dato == 1; cambio(); break;
        case Z_USAR: ponerParam (*proc.pGiro, std::round (sugGiro)); break;
        case Z_AUTO:
            proc.e.faseAuto = ! proc.e.faseAuto;
            buscaDesde = proc.e.faseAuto ? ms() : -1.0e12;   // las dos ondas que se buscan (pintarBusca)
            cambio();
            break;
        case Z_AUTO_MODO: proc.e.faseModo = dato; cambio(); break;
        case Z_IMAN: proc.e.iman = ! proc.e.iman; cambio(); break;
        case Z_GRILLA: proc.e.grilla = dato; cambio(); break;
        case Z_TIPO: ponerTipo (sel, (char) dato); break;
        case Z_DESHACER: deshacer(); break;
        case Z_LIMPIAR:
            guardarPaso();
            ponerPuntos ({ { 0.0f, 0.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } }, -1);
            break;
        case Z_RANGO:
        {
            float mn, mx, salto, fabrica;
            limitesRango (dato, mn, mx, salto, fabrica);
            agarre = Z_RANGO;
            agarreDato = dato;
            agarreR = r.reduced (6.0f, 0.0f);
            agarreX = p.x;
            agarreV = valorRango (dato);
            if (dato == R_GIRO) abrirGesto (*proc.pGiro);
            else if (dato == R_CORRER) abrirGesto (*proc.pCorrer);
            const float xv = agarreR.getX() + (agarreV - mn) / (mx - mn) * agarreR.getWidth();
            if (std::abs (p.x - xv) > 8.0f)   // un clic lejos de la perillita: salta ahí
            {
                agarreV = mn + (mx - mn) * juce::jlimit (0.0f, 1.0f, (p.x - agarreR.getX()) / agarreR.getWidth());
                ponerRango (dato, agarreV);
            }
            break;
        }
        case Z_VISOR:
            if (proc.e.manual)
            {
                const auto G = geoVisor();
                const auto mj = manijas (G);
                if (const auto* m = cerca (mj, p))
                {
                    agarre = Z_VISOR;
                    agarreDato = m->i;
                    agarreCurva = m->curva;
                    agarreMovido = false;
                    sel = m->i;
                }
                else sel = -1;
            }
            break;
        default: break;
    }
    repaint();
}

void Editor::arrastre (juce::Point<float> p, juce::ModifierKeys mods)
{
    raton = p;
    if (agarre == Z_PERILLA)
    {
        agarreV += (agarreY - p.y) / (mods.isShiftDown() ? 700.0f : 200.0f) * skzb::PISO_DB;
        agarreY = p.y;
        ponerParam (*proc.pBaja, juce::jlimit (0.0f, skzb::PISO_DB, agarreV));
    }
    else if (agarre == Z_RANGO)
    {
        float mn, mx, salto, fabrica;
        limitesRango (agarreDato, mn, mx, salto, fabrica);
        agarreV += (p.x - agarreX) * (mods.isShiftDown() ? 0.15f : 1.0f) / agarreR.getWidth() * (mx - mn);
        agarreX = p.x;
        ponerRango (agarreDato, agarreV);
    }
    else if (agarre == Z_VISOR && proc.e.manual)
    {
        auto P = proc.e.puntos;
        const int i = agarreDato, n = (int) P.size();
        if (i < 0 || i >= n) return;
        const auto G = geoVisor();
        if (agarreCurva)   // el punto chico: va por donde pasa la curva, y de ahí sale cuánto se dobla el tramo
        {
            if (i + 1 >= n) return;
            const auto& a = P[(size_t) i];
            const auto& b = P[(size_t) i + 1];
            const float dy = b.y - a.y;
            if (std::abs (dy) < 1.0e-6f) return;
            if (! agarreMovido) { guardarPaso(); agarreMovido = true; }
            const double m = ((double) ((G.yB - p.y) / G.alto) - (double) a.y) / (double) dy;
            P[(size_t) i].t = skzb::tensionDeManija (a.tipo, m);
        }
        else   // un punto: el primero y el último no se mueven de costado; los demás, entre sus vecinos
        {
            if (! agarreMovido) { guardarPaso(); agarreMovido = true; }
            auto v = aValor (p, mods.isAltDown());
            if (i == 0) v.x = 0.0f;
            else if (i == n - 1) v.x = 1.0f;
            else v.x = juce::jlimit (P[(size_t) i - 1].x, P[(size_t) i + 1].x, v.x);
            P[(size_t) i].x = v.x;
            P[(size_t) i].y = v.y;
        }
        proc.e.puntos = P;
        proc.e.propia = true;
        sel = i;
        proc.aplicar (false);   // al DAW se le avisa al soltar
    }
    repaint();
}

void Editor::arriba (juce::Point<float> p)
{
    raton = p;
    const bool avisar = (agarre == Z_VISOR && agarreMovido) || (agarre == Z_RANGO && agarreDato >= R_CORTE && agarreDato != R_MOVER);
    cerrarGesto();
    agarre = Z_NADA;
    agarreMovido = false;
    if (avisar) proc.aplicar();
    repaint();
}

void Editor::paso (juce::Point<float> p)
{
    raton = p;
    auto flecha = juce::MouseCursor::NormalCursor;
    if (const auto* z = zonaEn (p); z != nullptr && z->vale)
    {
        if (z->id == Z_VISOR)
        {
            if (proc.e.manual)
            {
                const auto G = geoVisor();
                const auto mj = manijas (G);
                if (const auto* m = cerca (mj, p)) flecha = m->curva ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor;
                else flecha = juce::MouseCursor::CrosshairCursor;
            }
        }
        else if (z->id == Z_PERILLA) flecha = juce::MouseCursor::UpDownResizeCursor;
        else if (z->id == Z_RANGO) flecha = juce::MouseCursor::LeftRightResizeCursor;
        else if (z->id == Z_VERSION) flecha = hayNovedad() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor;
        else if (z->id != Z_NADA) flecha = juce::MouseCursor::PointingHandCursor;
    }
    setMouseCursor (flecha);
}

void Editor::doble (juce::Point<float> p, juce::ModifierKeys mods)
{
    raton = p;
    cerrarGesto();          // el segundo clic ya había agarrado algo: se suelta
    agarre = Z_NADA;
    agarreMovido = false;
    const auto* z = zonaEn (p);
    if (z == nullptr || ! z->vale) return;
    const int id = z->id, dato = z->dato;
    if (id == Z_PERILLA) ponerParam (*proc.pBaja, 30.0f);
    else if (id == Z_RANGO)
    {
        float mn, mx, salto, fabrica;
        limitesRango (dato, mn, mx, salto, fabrica);
        ponerRango (dato, fabrica);
    }
    else if (id == Z_VISOR && proc.e.manual)
    {
        auto P = proc.e.puntos;
        const int n = (int) P.size();
        const auto G = geoVisor();
        const auto mj = manijas (G);
        if (const auto* m = cerca (mj, p))
        {
            if (m->curva)   // el punto chico: el tramo vuelve a ser derecho
            {
                guardarPaso();
                P[(size_t) m->i].t = 0.0f;
                P[(size_t) m->i].tipo = 'c';
                ponerPuntos (P, m->i);
            }
            else if (m->i > 0 && m->i < n - 1)   // un punto del medio: se borra
            {
                guardarPaso();
                P.erase (P.begin() + m->i);
                ponerPuntos (P, -1);
            }
        }
        else if (n < skzb::MAX_PUNTOS)   // en el vacío: punto nuevo
        {
            const auto v = aValor (p, mods.isAltDown());
            int en_ = n - 1;
            for (int j = 1; j < n - 1; ++j)
                if (P[(size_t) j].x > v.x) { en_ = j; break; }
            guardarPaso();
            P.insert (P.begin() + en_, skzb::Punto { v.x, v.y, 0.0f, 'c' });
            ponerPuntos (P, en_);
        }
    }
    repaint();
}

void Editor::rueda (juce::Point<float> p, float dy, juce::ModifierKeys mods)
{
    if (dy == 0.0f) return;
    const float hacia = dy > 0.0f ? 1.0f : -1.0f;
    if (mods.isCtrlDown() || mods.isCommandDown())   // Ctrl + rueda: la ventana entera más grande o más chica
    {
        const float esc = juce::jlimit (0.6f, 2.4f, std::round ((k + hacia * 0.1f) * 10.0f) / 10.0f);
        setSize (juce::roundToInt (baseW * esc), juce::roundToInt (baseH * esc));
        return;
    }
    const auto* z = zonaEn (p);
    if (z == nullptr || ! z->vale) return;
    if (z->id == Z_PERILLA) ponerParam (*proc.pBaja, juce::jlimit (0.0f, skzb::PISO_DB, std::round (proc.pBaja->get()) + hacia));
    else if (z->id == Z_RANGO)
    {
        float mn, mx, salto, fabrica;
        limitesRango (z->dato, mn, mx, salto, fabrica);
        const float veces = (z->dato == R_GIRO || z->dato >= R_FASE) && ! mods.isShiftDown() ? 5.0f : 1.0f;   // de a 5; con Mayús, de a 1
        ponerRango (z->dato, valorRango (z->dato) + hacia * salto * veces);
    }
}

bool Editor::keyPressed (const juce::KeyPress& tecla)
{
    if (app && tecla == juce::KeyPress::spaceKey)
    {
        proc.demoTocando.store (! proc.demoTocando.load());
        repaint();
        return true;
    }
    if (! chico && proc.e.manual && avanzado)   // la forma se dibuja en AVANZADO
    {
        if (tecla == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { deshacer(); return true; }
        if (tecla == juce::KeyPress::deleteKey || tecla == juce::KeyPress::backspaceKey)
        {
            auto P = proc.e.puntos;
            if (sel > 0 && sel < (int) P.size() - 1)
            {
                guardarPaso();
                P.erase (P.begin() + sel);
                ponerPuntos (P, -1);
            }
            return true;
        }
    }
    return false;
}

// el ritmo en palabras, para la frase: «1/4», «1/8 con tresillo», «2 compases»
juce::String Editor::nombreRitmo() const
{
    static const char* const es[] { "1/16", "1/8", "1/4", "compás", "2 compases", "4 compases", "1/2", "1/32" };
    static const char* const in[] { "1/16", "1/8", "1/4", "bar", "2 bars", "4 bars", "1/2", "1/32" };
    juce::String s = U ((en ? in : es)[juce::jlimit (0, skzb::N_RITMOS - 1, proc.e.ritmo)]);
    if (proc.e.ritmoTipo == 1) s << T (" con tresillo", " triplet");
    if (proc.e.ritmoTipo == 2) s << T (" con puntillo", " dotted");
    return s;
}

// ───────────── lo que se lee del motor, para la frase, la aguja y los avisos ─────────────
// Lo que hizo FASE AUTO en un golpe, en palabras.
juce::String Editor::queHizoAuto (const skzb::Golpe& u) const
{
    const juce::String N = T ("FASE AUTO", "AUTO PHASE");
    if (u.autoModo < 0) return N + T (": esperando el próximo golpe.", ": waiting for the next hit.");
    const juce::String grados = juce::String (juce::roundToInt (std::abs (u.autoGrados))) + U ("\xc2\xb0");
    if (u.autoParte <= 0.15f)   // casi no giró: o no hacía falta, o no estaba seguro
        return (u.autoModo == skzb::FaseAuto::PATRON || u.autoModo == skzb::FaseAuto::SIGUE)
                   ? N + T (" no tocó este golpe: girando no sumaba más.", " left this hit alone: rotating added nothing.")
                   : N + T (" no tocó este golpe: no reconoció la nota (si no sabe, no toca).", " left this hit alone: it did not recognise the note (if unsure, it does not touch).");
    switch (u.autoModo)
    {
        case skzb::FaseAuto::PATRON: return N + T (" giró ", " rotated ") + grados + T (": ya conoce el patrón.", ": it knows the pattern.");
        case skzb::FaseAuto::SIGUE: return N + T (" giró ", " rotated ") + grados + T (" siguiendo la nota.", " following the note.");
        case skzb::FaseAuto::ESCUCHA: return N + T (" escuchó la nota y giró ", " heard the note and rotated ") + grados + ".";
        default: return N + T (" giró ", " rotated ") + grados + ".";
    }
}

void Editor::leer (float dt)
{
    decimalConPunto = en;
    auto& M = proc.motor;
    const double ahora = ms();
    skzb::Golpe q;
    while (M.sacarGolpe (q))
    {
        ultimos.push_back (q);
        while (ultimos.size() > 16) ultimos.pop_front();
        ++nGolpes;
        pulso = 1.0f;
    }
    pulso = std::max (0.0f, pulso - dt * 2.5f);
    if (M.nivelBajo.load() > 0.003f) tBajo = ahora;
    if (M.nivelBombo.load() > 0.003f) tLlega = ahora;
    hayBajo = ahora - tBajo < 2500.0;
    hayBombo = ahora - M.msUltimoGolpe.load() < 2500.0;
    const bool llegaAudio = ahora - tLlega < 2500.0;

    // la palabra sale de los últimos cuatro golpes (un compás): así no cambia en cada golpe
    int nv = 0, nt = 0;
    float sAhora = 0.0f, sAntes = 0.0f, sTodos = 0.0f;
    for (int i = (int) ultimos.size() - 1; i >= 0 && i >= (int) ultimos.size() - 4; --i)
        if (ultimos[(size_t) i].vale) { ++nv; sAhora += ultimos[(size_t) i].ahora; sAntes += ultimos[(size_t) i].antes; }
    for (const auto& g : ultimos)
        if (g.vale) { ++nt; sTodos += g.ahora; }
    mediaAhora = nt > 0 ? sTodos / (float) nt : 0.0f;
    float objAhora = 0.0f, objAntes = 0.0f;
    // A TEMPO o con notas no hace falta el bombo: la frase dice cómo está bombeando. Lo de sumar o restarse se mide cuando lo dispara el bombo.
    // Con FASE AUTO el bombo hace falta siempre: la frase dice si suman o se restan aunque el bombeo vaya a TEMPO.
    const bool conAuto = proc.e.faseAuto;
    if (! conAuto && proc.e.dispara == skzb::DISPARA_TEMPO) estado = 5;
    else if (! conAuto && proc.e.dispara == skzb::DISPARA_MIDI) estado = 6;
    else if (! hayBombo || ultimos.empty()) estado = 3;
    else if (nv == 0) estado = 4;
    else
    {
        objAhora = sAhora / (float) nv;
        objAntes = sAntes / (float) nv;
        estado = estadoDe ((double) objAhora);
    }
    if (estado <= 2)
    {
        const float c = 1.0f - std::exp (-dt * 10.0f);
        animAhora += (objAhora - animAhora) * c;
        animAntes += (objAntes - animAntes) * c;
    }

    {   // con qué giro sumarían más: el promedio (en círculo) de lo que pidió cada golpe; si cada uno pide otra cosa, no es firme
        int validos = 0, piden = 0, vistos = 0;
        double sx = 0.0, sy = 0.0, gana = 0.0;
        for (int i = (int) ultimos.size() - 1; i >= 0 && vistos < 8; --i, ++vistos)
        {
            const auto& g = ultimos[(size_t) i];
            if (! g.vale) continue;
            ++validos;
            if (g.mejor - g.ahora >= skzb::MIN_GANA)
            {
                ++piden;
                const double a = (double) g.conviene * PI_D / 180.0;
                sx += std::cos (a);
                sy += std::sin (a);
                gana += (double) (g.mejor - g.ahora);
            }
        }
        haySugerencia = hayBombo && piden >= 2 && piden * 2 >= validos;
        sugerenciaFirme = haySugerencia && std::hypot (sx, sy) / (double) piden >= 0.6;
        if (haySugerencia)
        {
            sugGiro = (float) (std::atan2 (sy, sx) * 180.0 / PI_D);
            sugGana = (float) (gana / (double) piden);
        }
    }

    static const char* const palabras[7][2] { { "SUMAN", "ADD UP" }, { "SE RESTAN", "CANCEL" }, { "NEUTRO", "NEUTRAL" }, { "SIN BOMBO", "NO KICK" }, { "SIN BAJO", "NO BASS" },
                                              { "BOMBEA SOLO", "PUMPS BY ITSELF" }, { "BOMBEA CON NOTAS", "PUMPS WITH NOTES" } };
    palabra = U (palabras[juce::jlimit (0, 6, estado)][en ? 1 : 0]);
    dbTxt = estado <= 2 ? fdb ((double) objAhora) : juce::String();

    const bool toca = proc.demoTocando.load(), suena = proc.hostSonando.load(), lateral = proc.lateralConAudio.load();
    auto* canal = proc.canalActual();
    const bool emisorVivo = canal != nullptr && canal->vivo();
    const int emisores = canal != nullptr ? canal->emisores.load() : 0;
    const bool porEmisor = ! app && proc.e.llega == Procesador::LLEGA_EMISOR;
    const juce::String nCanal (proc.e.canal);
    const juce::String donde = avanzado ? juce::String (".") : T (" (en Avanzado).", " (in Advanced).");
    const juce::String umbral = T ("bajá el UMBRAL DEL BOMBO", "lower the KICK THRESHOLD") + donde;

    // la frase chica: qué quiere decir la palabra o, si no hay bombo, por qué
    fraseViva = true;
    if (estado == 5)
    {
        fraseViva = ! app || toca;
        // (en SENCILLO, corto: el resto de la explicación está en AVANZADO)
        const juce::String cada = T ("), una vez cada ", "), once every ") + nombreRitmo() + ".";
        chicoTxt = app ? (toca ? T ("con el tempo del tema de muestra (", "at the demo loop tempo (") + juce::String (juce::roundToInt (proc.bpmVisto.load())) + " BPM" + cada
                                     + (avanzado ? T (" No necesita el bombo.", " It needs no kick.") : juce::String())
                               : T ("Tocá TOCAR (o la barra espaciadora) para escuchar el tema de muestra.", "Press PLAY (or the space bar) to hear the demo loop."))
                       : T ("con el tempo del proyecto (", "at the project tempo (") + juce::String (juce::roundToInt (proc.bpmVisto.load())) + " BPM" + cada
                             + (avanzado ? T (" No necesita el bombo ni le agrega demora a la pista.", " It needs no kick and adds no delay to the track.") : juce::String());
    }
    else if (estado == 6)
    {
        fraseViva = ahora - proc.msUltimaNota.load() < 4000.0;
        chicoTxt = fraseViva ? T ("Cada nota MIDI que le llega a este plugin dispara el bombeo.", "Each MIDI note that reaches this plugin triggers the pump.")
                             : T ("Mandale notas MIDI a este plugin: cada nota dispara el bombeo.", "Send MIDI notes to this plugin: each note triggers the pump.");
    }
    else if (estado <= 2 && conAuto)   // qué hizo FASE AUTO en el último golpe que se pudo medir
    {
        const skzb::Golpe* u = nullptr;
        for (int i = (int) ultimos.size() - 1; i >= 0 && u == nullptr; --i)
            if (ultimos[(size_t) i].vale) u = &ultimos[(size_t) i];
        chicoTxt = T ("en los graves. ", "in the lows. ") + (u != nullptr ? queHizoAuto (*u) : juce::String());
    }
    else if (estado == 0) chicoTxt = T ("en los graves. Así está bien.", "in the lows. That is fine.");
    else if (estado == 1)
        chicoTxt = haySugerencia && sugerenciaFirme
                       ? T ("en los graves: el golpe pierde peso. Prendé FASE AUTO, o poné el GIRO en ", "in the lows: the hit loses weight. Turn on AUTO PHASE, or set ROTATE to ") + fgr ((double) sugGiro) + donde
                       : T ("en los graves: el golpe pierde peso. Prendé FASE AUTO y el plugin lo acomoda solo.", "in the lows: the hit loses weight. Turn on AUTO PHASE and the plugin fixes it by itself.");
    else if (estado == 2) chicoTxt = T ("en los graves: ni se ayudan ni se molestan.", "in the lows: they neither help nor hurt each other.");
    else if (estado == 4)
        chicoTxt = hayBajo ? T ("Hay bombo, pero debajo del corte no hay graves del bajo para comparar.", "There is a kick, but below the crossover there are no bass lows to compare.")
                           : T ("Hay bombo, pero en esta pista no entra audio: SKZ BINARY va en la pista del bajo.", "There is a kick, but no audio comes into this track: SKZ BINARY goes on the bass track.");
    else if (app)
        chicoTxt = toca ? T ("Esperando el primer golpe…", "Waiting for the first hit…")
                        : T ("Tocá TOCAR (o la barra espaciadora) para escuchar el tema de muestra.", "Press PLAY (or the space bar) to hear the demo loop.");
    else if (porEmisor)
    {
        if (emisores > 1) chicoTxt = T ("Hay ", "There are ") + juce::String (emisores) + T (" emisores en el canal ", " senders on channel ") + nCanal + T (": dejá uno solo.", ": keep only one.");
        else if (! emisorVivo)
            chicoTxt = lateral ? T ("No hay emisor en el canal ", "There is no sender on channel ") + nCanal + T (", pero entra audio por la entrada lateral: elegí ENTRADA LATERAL.", ", but audio comes in through the sidechain: choose SIDECHAIN INPUT.")
                               : T ("Falta el bombo: en su pista poné otro SKZ BINARY, prendé ahí FASE AUTO y tocá ESTE ES EL BOMBO, canal ",
                                    "No kick yet: on its track add another SKZ BINARY, turn AUTO PHASE on there and press THIS IS THE KICK, channel ") + nCanal
                                     + (proc.e.dispara == skzb::DISPARA_BOMBO ? T (". O volvé a TEMPO, que no lo necesita.", ". Or go back to TEMPO, which needs none.") : juce::String ("."));
        else if (! suena) chicoTxt = T ("El emisor está listo: manda cuando el tema está sonando.", "The sender is ready: it sends while the song is playing.");
        else if (llegaAudio) chicoTxt = T ("Llega el bombo, pero ningún golpe pasa el umbral: ", "The kick arrives, but no hit gets past the threshold: ") + umbral;
        else chicoTxt = T ("El emisor está, pero por su pista no pasa audio.", "The sender is there, but no audio goes through its track.");
    }
    else
        chicoTxt = lateral ? T ("Entra audio por la entrada lateral, pero ningún golpe pasa el umbral: ", "Audio comes in through the sidechain, but no hit gets past the threshold: ") + umbral
                           : T ("No entra nada por la entrada lateral: mandá el bombo al sidechain de este plugin desde el DAW.", "Nothing comes in through the sidechain: route the kick to this plugin's sidechain in the DAW.");

    // el bombeo a TEMPO o con notas sigue andando sin el bombo: el que lo espera es FASE AUTO
    if (estado == 3 && conAuto && ! app && proc.e.dispara != skzb::DISPARA_BOMBO)
        chicoTxt = T ("FASE AUTO espera el bombo (el bombeo sigue igual). ", "AUTO PHASE is waiting for the kick (the pump goes on the same). ") + chicoTxt;

    // por dónde llega el bombo: la luz y los dos renglones del panel
    if (app)
    {
        llegaColor = toca ? cSuma : cGris;
        llegaTxt = toca ? T ("Suena el tema de muestra.", "The demo loop is playing.") : T ("El tema de muestra está parado.", "The demo loop is stopped.");
        llegaTxt2 = {};
    }
    else
    {
        if (porEmisor)
        {
            if (emisores > 1) { llegaColor = cResta; llegaTxt = T ("Hay ", "There are ") + juce::String (emisores) + T (" emisores en el canal ", " senders on channel ") + nCanal + "."; }
            else if (! emisorVivo) { llegaColor = cDorado; llegaTxt = T ("Sin emisor en el canal ", "No sender on channel ") + nCanal + "."; }
            else if (ahora - proc.msUltimaTarde.load() < 4000.0) { llegaColor = cDorado; llegaTxt = T ("El bombo llegó tarde: usá ENTRADA LATERAL.", "The kick arrived late: use SIDECHAIN INPUT."); }
            else if (! suena) { llegaColor = cGris; llegaTxt = T ("Emisor listo. Manda cuando el tema suena.", "Sender ready. It sends while the song plays."); }
            else if (hayBombo) { llegaColor = cSuma; llegaTxt = T ("Llega el bombo del canal ", "The kick arrives from channel ") + nCanal + "."; }
            else { llegaColor = cDorado; llegaTxt = T ("Emisor mandando, sin golpes.", "Sender sending, no hits."); }
        }
        else
        {
            if (! lateral) { llegaColor = cGris; llegaTxt = T ("No entra nada por la entrada lateral.", "Nothing comes in through the sidechain."); }
            else if (hayBombo) { llegaColor = cSuma; llegaTxt = T ("Llega el bombo por la entrada lateral.", "The kick arrives through the sidechain."); }
            else { llegaColor = cDorado; llegaTxt = T ("Entra audio, sin golpes.", "Audio comes in, no hits."); }
        }
        const double fs = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 48000.0;
        llegaTxt2 = T ("El DAW compensa ", "The DAW compensates ") + juce::String (juce::roundToInt (1000.0 * (double) proc.getLatencySamples() / fs)) + " ms.";
    }
}

void Editor::timerCallback()
{
    const double ahora = ms();
    const float dt = (float) juce::jlimit (0.0, 0.25, (ahora - tAntes) / 1000.0);
    tAntes = ahora;
    if (const int c = proc.cambio.load(); c != cambioVisto) { cambioVisto = c; sincronizar(); }
    leer (dt);
    if (chico && proc.notaBombo.mirar()) salteo = 1000;   // entró un bombo: la nota se muestra ya
    if (! busquedaPedida && ahora - tAbierto > 3000.0) { busquedaPedida = true; buscarSola(); }   // una vez, sola, sin carteles
    if (escalaSucia && ahora - tEscala > 1500.0) { escalaSucia = false; proc.guardarGlobal(); }   // el tamaño nuevo se guarda cuando dejó de estirar
   #if JucePlugin_Build_Standalone
    if (app && ! entradaAbierta && isShowing())   // la app no usa la entrada de la placa: se saca el cartel amarillo de «entrada silenciada»
        if (auto* h = juce::StandalonePluginHolder::getInstance())
        {
            h->getMuteInputValue().setValue (false);
            entradaAbierta = true;
            grabKeyboardFocus();
        }
   #endif
    pruebas();
    if (static const juce::String motor = entorno ("SKZ_MOTOR_DIBUJO"); motor.isNotEmpty() && ! motorPuesto)   // para medir: 0 dibuja por programa, 1 con la placa
        if (auto* p = getPeer()) { motorPuesto = true; p->setCurrentRenderingEngine (motor.getIntValue()); }
    // El visor y la luz de LO DISPARA se dibujan aparte, en cada cuadro de la pantalla (cuadro(), en Editor.cpp). El resto de la
    // ventana cambia despacio y dibujarla entera es lo caro: 30 veces por segundo solo mientras hay algo agarrado; 10 con algo
    // sonando o con el mouse encima; 6 con todo quieto (el cielo va tan despacio que alcanza).
    // Cada clic, arrastre o cambio del proyecto la dibuja en el acto por su cuenta.
    const bool mueve = hayMovimiento();
    const int cada = agarre != Z_NADA ? 1 : (mueve || isMouseOver (true)) ? 3 : 5;
    if (++salteo >= cada) { salteo = 0; repaint(); }
    else if (mueve && ! chico && avanzado && proc.e.dispara == skzb::DISPARA_BOMBO)   // los últimos golpes del bombo sí laten: ese renglón va a 30 (está en AVANZADO)
        repaint (pixeles ({ 10.0f, 368.0f, baseW - 20.0f - 270.0f, 62.0f }));
}

// ───────────── el logo y sus redes ─────────────
void Editor::menuRedes()
{
    juce::PopupMenu m;
    m.addSectionHeader (T ("BE SKILLZ · seguime: es gratis y me ayuda un montón", "BE SKILLZ · follow me: it is free and helps a lot"));
    for (int i = 0; i < N_REDES; ++i) m.addItem (1 + i, REDES[i].nombre);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (bRedes), [] (int r)
    {
        if (r >= 1 && r <= N_REDES) juce::URL (REDES[r - 1].url).launchInDefaultBrowser();
    });
}

// ───────────── el instructivo ─────────────
// El PDF lo deja el instalador en una carpeta común (Windows: C:\ProgramData\SKZ BINARY; Mac: /Library/Application Support/SKZ BINARY),
// igual que SKZ COSMOS. Si no está (se borró, o es un plugin copiado a mano), se abre el que está publicado.
void Editor::abrirInstructivo()
{
    const juce::String nombre = en ? "SKZ-BINARY-manual-en.pdf" : "SKZ-BINARY-instructivo.pdf";
   #if JUCE_MAC
    const auto carpeta = juce::File ("/Library/Application Support/SKZ BINARY");
   #else
    const auto carpeta = juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory).getChildFile ("SKZ BINARY");
   #endif
    const auto archivo = carpeta.getChildFile (nombre);
    const bool esta = archivo.existsAsFile();
    const juce::String afuera = "https://gitlab.com/Beskillz/actualizaciones/-/raw/main/skzbinary/" + nombre;
    if (const auto prueba = entorno ("SKZ_INSTRUCTIVO"); prueba.isNotEmpty())   // en las pruebas: anota qué abriría y no abre nada
    {
        juce::File (prueba).replaceWithText ((esta ? archivo.getFullPathName() : afuera) + "\n");
        return;
    }
    if (! (esta && archivo.startAsProcess())) juce::URL (afuera).launchInDefaultBrowser();
}

// ───────────── FIX y Actualizar (los mismos de toda la familia) ─────────────
void Editor::botonFix()
{
    const auto captura = createComponentSnapshot (getLocalBounds(), true, 1.0f);   // antes del cartel, para que salga lo que estaba viendo
    const bool buzon = skz::soporte::hayBuzon();
    auto* w = new juce::AlertWindow (T ("FIX · contale a BE SKILLZ qué pasó", "FIX · tell BE SKILLZ what happened"),
                                     buzon ? T ("Escribí qué estabas haciendo y qué salió mal, o qué te gustaría que tenga. Con MANDAR le llega a BE SKILLZ lo que escribas, "
                                                "la versión, tu sistema y una foto de esta ventana; nada más, y solo cuando tocás el botón.",
                                                "Write what you were doing and what went wrong, or what you would like it to have. SEND delivers to BE SKILLZ what you write, "
                                                "the version, your system and a picture of this window; nothing else, and only when you press the button.")
                                           : T ("Escribí qué estabas haciendo y qué salió mal, o qué te gustaría que tenga. Se guarda con una foto de esta ventana.",
                                                "Write what you were doing and what went wrong, or what you would like it to have. It is saved with a picture of this window."),
                                     juce::MessageBoxIconType::NoIcon, this);
    auto caja = std::make_shared<juce::TextEditor>();
    caja->setMultiLine (true, true);
    caja->setReturnKeyStartsNewLine (true);
    caja->setSize (460, 130);
    w->addCustomComponent (caja.get());
    w->addComboBox ("gravedad", { T ("Me frena: no puedo seguir", "It blocks me"), T ("Molesta, pero sigo", "Annoying, but I can go on"), T ("Es una idea", "It is an idea") },
                    T ("¿Qué tan grave es?", "How bad is it?"));
    if (auto* cg = w->getComboBoxComponent ("gravedad")) cg->setSelectedItemIndex (1, juce::dontSendNotification);
    w->addTextEditor ("quien", {}, T ("Tu nombre o un contacto (si querés que te contesten)", "Your name or a contact (if you want an answer)"));
    if (buzon)
    {
        w->addButton (T ("MANDAR", "SEND"), 1);
        w->addButton (T ("Solo guardar", "Only save"), 2);
    }
    else
        w->addButton (T ("Guardar el FIX", "Save the FIX"), 2);
    w->addButton (T ("Cancelar", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<Editor> yo (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([yo, w, caja, captura] (int r)
    {
        if (r == 0 || yo == nullptr) return;
        const int cual = w->getComboBoxComponent ("gravedad") != nullptr ? w->getComboBoxComponent ("gravedad")->getSelectedItemIndex() : 1;
        yo->anotarFix (caja->getText(), cual, w->getTextEditorContents ("quien"), captura, r == 1);
    }), true);
}

// Guarda el FIX (siempre) y, si la persona tocó MANDAR, lo manda al buzón en un hilo aparte y cuenta cómo le fue.
void Editor::anotarFix (const juce::String& escrito, int gravedad, const juce::String& quien, const juce::Image& captura, bool mandar)
{
    const auto textoFix = escrito.trim();
    if (textoFix.isEmpty()) return;
    static const char* const gravedades[] { "frena", "molesto", "idea" };
    static const char* const disparos[] { "bombo", "tempo", "midi" };
    static const char* const ritmos[] { "1/16", "1/8", "1/4", "1 c", "2 c", "4 c", "1/2", "1/32" };
    static const char* const tipos[] { "", " tresillo", " puntillo" };
    const auto& e = proc.e;
    const juce::String forma = e.manual && e.propia ? juce::String ("dibujada a mano") : juce::String (skzb::formasDeFabrica()[(size_t) juce::jlimit (0, skzb::N_FORMAS - 1, e.forma)].en);
    const juce::String detalle = "SKZ BINARY " + juce::String (SKZ_VERSION) + (proc.esApp() ? juce::String (" (app)") : juce::String (" (plugin en ") + juce::PluginHostType().getHostDescription() + ")")
                               + (esInstalada ? " instalada" : " copia de prueba")
                               + "\n" + juce::SystemStats::getOperatingSystemName() + U (" \xc2\xb7 ") + juce::SystemStats::getCpuModel()
                               + "\nventana " + juce::String (getWidth()) + " x " + juce::String (getHeight())
                               + U (" \xc2\xb7 visor ") + juce::String (cuadrosSeg, 0) + " cuadros/s (peor " + juce::String (cuadroPeorVisto, 0) + " ms; tarde " + juce::String (cuadrosTarde) + " de " + juce::String (cuadrosVistos) + ") " + U ("\xc2\xb7 dibujar ")
                               + juce::String (msPintar, 1) + " ms entera, " + juce::String (msPedazo, 1) + U (" ms el visor \xc2\xb7 audio cada ") + juce::String (proc.motor.visor.periodoMs.load(), 1) + " ms"
                               + "\npapel " + (e.rol == Procesador::ROL_BOMBO ? "EL BOMBO (emisor)" : "EL BAJO") + U (" \xc2\xb7 canal ") + juce::String (e.canal)
                               + U (" \xc2\xb7 el bombo llega por ") + (e.llega == Procesador::LLEGA_LATERAL ? "la entrada lateral" : "el emisor")
                               + "\ndispara " + disparos[juce::jlimit (0, 2, e.dispara)] + U (" \xc2\xb7 ritmo ") + ritmos[juce::jlimit (0, 7, e.ritmo)] + tipos[juce::jlimit (0, 2, e.ritmoTipo)] + U (" \xc2\xb7 forma ") + forma
                               + "\nlfo fase " + juce::String (e.fase, 2) + U (" \xc2\xb7 swing ") + juce::String (e.swing, 2) + U (" \xc2\xb7 largo ") + juce::String (e.pwm, 2) + U (" \xc2\xb7 suave ") + juce::String (e.suave, 2)
                               + "\nbaja " + juce::String (proc.pBaja->get(), 1) + U (" dB \xc2\xb7 giro ") + juce::String (proc.pGiro->get(), 0) + U (" \xc2\xb7 correr ") + juce::String (proc.pCorrer->get(), 1)
                               + U (" ms \xc2\xb7 corte ") + juce::String (juce::roundToInt (e.corte)) + U (" Hz \xc2\xb7 umbral ") + juce::String (juce::roundToInt (e.umbral * 100.0f)) + " %"
                               + (e.todo ? U (" \xc2\xb7 baja todo") : U (" \xc2\xb7 solo graves"))
                               + "\nmuestras por segundo " + juce::String (juce::roundToInt (proc.getSampleRate())) + U (" \xc2\xb7 latencia ") + juce::String (proc.getLatencySamples())
                               + U (" \xc2\xb7 golpes ") + juce::String (proc.motor.golpesVistos.load()) + U (" \xc2\xb7 tardes ") + juce::String (proc.tardes.load())
                               + "\n" + palabra + " " + dbTxt
                               + (e.manual ? "\npuntos " + skzb::aTexto (e.puntos) : juce::String());
    const juce::String pantalla = chico ? juce::String ("emisor") : juce::String (avanzado ? "avanzado" : "sencillo");
    mandar = mandar && skz::soporte::hayBuzon();
    const auto id = skz::soporte::guardarFix (textoFix, gravedades[juce::jlimit (0, 2, gravedad)], quien, pantalla, detalle, captura, SKZ_VERSION, proc.esApp() ? "app" : "plugin", mandar);
    const bool callado = fixPrueba != 0;   // en las pruebas no se abren carteles
    if (id.isEmpty())
    {
        fixPruebaDice = "no se guardó";
        if (fixPrueba == 1) fixPrueba = 2;
        if (! callado) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FIX", T ("No pude guardarlo en Documentos › SKZ BINARY › fix.", "Could not save it to Documents › SKZ BINARY › fix."), {}, this);
        return;
    }
    if (! mandar)
    {
        fixPruebaDice = "guardado " + id;
        if (fixPrueba == 1) fixPrueba = 2;
        if (! callado)
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::InfoIcon, juce::String ("FIX ") + id,
                                                T ("Quedó guardado con su foto en Documentos › SKZ BINARY › fix. Mandale esa carpeta a BE SKILLZ.",
                                                   "It was saved with its picture in Documents › SKZ BINARY › fix. Send that folder to BE SKILLZ."),
                                                T ("Abrir la carpeta", "Open the folder"), T ("Listo", "Done"), this,
                                                juce::ModalCallbackFunction::create ([] (int abrir) { if (abrir == 1) skz::soporte::carpetaFix().revealToUser(); }));
        return;
    }
    mandarFix (id);
}

void Editor::mandarFix (const juce::String& id)
{
    fixMandando = true;
    juce::Component::SafePointer<Editor> yo (this);
    std::thread ([yo, id]
    {
        const auto r = skz::soporte::mandarPendientes();
        juce::MessageManager::callAsync ([yo, id, r]
        {
            if (yo == nullptr) return;
            yo->fixMandando = false;
            const bool callado = yo->fixPrueba != 0;
            yo->fixPruebaDice = id + " llegaron " + juce::String (r.llegaron) + " quedan " + juce::String (r.quedan) + " estado " + juce::String (r.estado);
            if (yo->fixPrueba == 1) yo->fixPrueba = 2;
            if (callado) return;
            const bool ingles = yo->en;
            if (r.quedan == 0)
            {
                juce::String dice = ingles ? juce::String ("BE SKILLZ got it.") : U ("Le llegó a BE SKILLZ.");
                if (r.llegaron > 1)
                    dice = ingles ? "BE SKILLZ got it, together with " + juce::String (r.llegaron - 1) + " that had not been sent before."
                                  : U ("Le llegó a BE SKILLZ, junto con ") + juce::String (r.llegaron - 1) + U (" que habían quedado sin mandar.");
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, juce::String ("FIX ") + id, dice + (ingles ? " Thanks." : " Gracias."), {}, yo.getComponent());
                return;
            }
            const juce::String porque = r.estado == 0 ? (ingles ? juce::String ("there is no connection or the mailbox does not answer") : U ("no hay conexión o el buzón no contesta"))
                                                      : (ingles ? juce::String ("the mailbox answered ") : U ("el buzón contestó ")) + juce::String (r.estado);
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, juce::String ("FIX ") + id,
                                                ingles ? "Could not send it: " + porque + U (". It was saved with its picture in Documents › SKZ BINARY › fix and will travel with the next FIX you send.")
                                                       : U ("No pude mandarlo: ") + porque + U (". Quedó guardado con su foto en Documentos › SKZ BINARY › fix y viaja con el próximo FIX que mandes."),
                                                yo->T ("Probar de nuevo", "Try again"), yo->T ("Listo", "Done"), yo.getComponent(),
                                                juce::ModalCallbackFunction::create ([yo, id] (int otra) { if (otra == 1 && yo != nullptr) yo->mandarFix (id); }));
        });
    }).detach();
}

// Clic derecho en ACTUALIZAR: buscar ya, o que busque sola al abrir (o no).
void Editor::menuActualizar()
{
    const bool sola = (bool) proc.ajustes.getProperty ("buscarSola", true);
    juce::PopupMenu m;
    m.addItem (1, T ("Buscar ahora", "Check now"), ! buscandoActualizacion);
    m.addItem (2, T ("Buscar sola al abrir (no manda nada tuyo)", "Check by itself on opening (it sends nothing of yours)"), true, sola);
    juce::Component::SafePointer<Editor> yo (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [yo, sola] (int r)
    {
        if (yo == nullptr) return;
        if (r == 1) yo->botonActualizar();
        if (r == 2)
        {
            yo->proc.ajustes.setProperty ("buscarSola", ! sola, nullptr);
            yo->proc.guardarGlobal();
        }
    });
}

void Editor::botonActualizar()
{
    if (buscandoActualizacion) return;
    buscandoActualizacion = true;
    textoActualizar = T ("BUSCANDO…", "CHECKING…");
    repaint();
    juce::Component::SafePointer<Editor> yo (this);
    std::thread ([yo]
    {
        const auto n = skz::soporte::buscar (SKZ_VERSION);
        juce::MessageManager::callAsync ([yo, n]
        {
            auto& b = busquedaSola();   // lo que encontró queda anotado: la versión de la barra se pone dorada
            b.n = n;
            b.estado = 2;
            b.cuando = ms();
            if (yo != nullptr) yo->mostrarActualizacion (n);
        });
    }).detach();
}

void Editor::mostrarActualizacion (const skz::soporte::Novedad& n)
{
    buscandoActualizacion = false;
    textoActualizar = {};
    repaint();
    const auto titulo = T ("Actualizar SKZ BINARY", "Update SKZ BINARY");
    juce::String aviso;
    if (! n.conexion) aviso = n.estado == 404 ? T ("Todavía no hay ninguna versión publicada para actualizar desde acá. Tenés la ", "No version has been published for updating from here yet. You have ") + SKZ_VERSION + "."
                                              : T ("No pude llegar al sitio de las actualizaciones. Revisá internet y probá de nuevo.", "Could not reach the update site. Check your connection and try again.");
    else if (! n.firmada) aviso = T ("Encontré una actualización, pero NO está firmada por BE SKILLZ: no se instala.", "An update was found, but it is NOT signed by BE SKILLZ: it will not be installed.");
    else if (! n.hay) aviso = T ("Ya tenés la última versión (", "You already have the latest version (") + SKZ_VERSION + ").";
    else if (n.archivo.isEmpty()) aviso = T ("Hay una versión nueva (", "There is a new version (") + n.version + T ("), pero todavía no está su instalador para este sistema.", "), but its installer for this system is not out yet.");
    if (aviso.isNotEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, titulo, aviso, {}, this);
        return;
    }
    juce::String txt = T ("Hay una versión nueva: ", "There is a new version: ") + n.version + T (" (tenés la ", " (you have ") + SKZ_VERSION + ").";
    for (int i = 0; i < juce::jmin (8, n.notas.size()); ++i) txt << "\n" << U ("\xc2\xb7 ") << n.notas[i];
    juce::Component::SafePointer<Editor> yo (this);
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, titulo, txt, T ("Bajar e instalar", "Download and install"), T ("Después", "Later"), this,
                                        juce::ModalCallbackFunction::create ([yo, n] (int r) { if (r == 1 && yo != nullptr) yo->instalarActualizacion (n); }));
}

void Editor::instalarActualizacion (const skz::soporte::Novedad& n)
{
    textoActualizar = T ("BAJANDO…", "DOWNLOADING…");
    buscandoActualizacion = true;
    repaint();
    juce::Component::SafePointer<Editor> yo (this);
    std::thread ([yo, n]
    {
        juce::String error;
        const auto instalador = skz::soporte::bajarInstalador (n, error);
        juce::MessageManager::callAsync ([yo, instalador, error]
        {
            if (yo == nullptr) return;
            yo->buscandoActualizacion = false;
            yo->textoActualizar = {};
            yo->repaint();
            const auto titulo = yo->T ("Actualizar SKZ BINARY", "Update SKZ BINARY");
            if (! instalador.existsAsFile())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, titulo,
                                                        error == "huella" ? yo->T ("Lo que bajé no es lo que firmó BE SKILLZ: no se instala.", "The download does not match what BE SKILLZ signed: it will not be installed.")
                                                                          : yo->T ("No pude bajar el instalador. Probá de nuevo en un rato.", "Could not download the installer. Try again later."), {}, yo.getComponent());
                return;
            }
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::InfoIcon, titulo,
                                                yo->proc.esApp() ? yo->T ("El instalador ya está bajado y comprobado. Al abrirlo, cerrá SKZ BINARY para que pueda cambiar los archivos.",
                                                                          "The installer is downloaded and verified. When it opens, close SKZ BINARY so it can replace the files.")
                                                                 : yo->T ("El instalador ya está bajado y comprobado. Guardá tu proyecto y cerrá el DAW antes de seguir: con el DAW abierto no puede cambiar el plugin.",
                                                                          "The installer is downloaded and verified. Save your project and close the DAW before going on: it cannot replace the plugin while the DAW is open."),
                                                yo->T ("Abrir el instalador", "Open the installer"), yo->T ("Después", "Later"), yo.getComponent(),
                                                juce::ModalCallbackFunction::create ([instalador] (int r) { if (r == 1) instalador.startAsProcess(); }));
        });
    }).detach();
}

// Busca sola si hay una versión nueva: una vez por cada vez que se abre el programa, en un hilo aparte y sin carteles. Solo baja
// el archivito firmado que dice cuál es la última versión; no manda nada del usuario. Si no hay internet, no pasa nada.
void Editor::buscarSola()
{
    auto& b = busquedaSola();
    const auto simulada = entorno ("SKZ_NOVEDAD");
    if (simulada.isNotEmpty())   // prueba (SKZ_NOVEDAD=0.99.0): hace de cuenta que encontró esa versión, sin ir a internet
    {
        b.n = {};
        b.n.conexion = b.n.firmada = b.n.hay = true;
        b.n.version = simulada;
        b.n.archivo = "prueba.exe";
        b.n.notas.add ("Novedad de prueba.");
        b.estado = 2;
        b.cuando = ms();
        return;
    }
    // SKZ_BUSQUEDA=archivo: anota ahí lo que contestó el sitio (y busca aunque sea una prueba automática, que si no, no busca)
    const auto anotador = entorno ("SKZ_BUSQUEDA");
    if (! (bool) proc.ajustes.getProperty ("buscarSola", true) || (proc.sinGuardar && anotador.isEmpty())) return;
    const double ahora = ms();
    if (b.estado == 1 || (b.estado == 2 && ahora - b.cuando < 12.0 * 3600.0 * 1000.0)) return;
    b.estado = 1;
    std::thread ([anotador]
    {
        const auto n = skz::soporte::buscar (SKZ_VERSION);
        if (anotador.isNotEmpty())
            juce::File (anotador).appendText ("sola conexion=" + juce::String ((int) n.conexion) + " estado=" + juce::String (n.estado) + " firmada=" + juce::String ((int) n.firmada)
                                              + " hay=" + juce::String ((int) n.hay) + " version=" + n.version + " archivo=" + n.archivo + "\n");
        juce::MessageManager::callAsync ([n]
        {
            auto& bb = busquedaSola();
            bb.n = n;
            bb.estado = 2;
            bb.cuando = ms();
        });
    }).detach();
}

// ───────────── las pruebas automáticas (solo con SKZ_CAPTURA puesta) ─────────────
// SKZ_CAPTURA=foto.png  SKZ_ESPERA=segundos  SKZ_GESTOS=1|2  SKZ_FIX_PRUEBA=texto  SKZ_VOLCAR=datos.json
void Editor::refrescar() { createComponentSnapshot (getLocalBounds(), true, 1.0f); }   // dibuja ya, para que las zonas sean las de ahora

void Editor::pruebas()
{
    if (capturaHecha) return;
    static const juce::String ruta = entorno ("SKZ_CAPTURA");
    if (ruta.isEmpty()) return;
    static const double espera = entorno ("SKZ_ESPERA").isNotEmpty() ? entorno ("SKZ_ESPERA").getDoubleValue() : 4.0;
    if (ms() - tAbierto < espera * 1000.0) return;
    if (static const juce::String g = entorno ("SKZ_GESTOS"); g.isNotEmpty())   // antes de la foto, los gestos del mouse y las teclas
    {
        if (gestosPrueba == 0) { gestosPrueba = 1; gestosDicen = gestos(); gestosHasta = ms() + 1500.0; return; }
        if (ms() < gestosHasta) return;
    }
    if (static const juce::String fixDe = entorno ("SKZ_FIX_PRUEBA"); fixDe.isNotEmpty())   // antes de la foto, anota un FIX (y lo manda si hay buzón de prueba)
    {
        if (fixPrueba == 0) { fixPrueba = 1; anotarFix (fixDe, 1, "prueba", createComponentSnapshot (getLocalBounds(), true, 1.0f), entorno ("SKZ_FIX_MANDAR") != "0"); return; }
        if (fixPrueba == 1) return;
    }
    capturaHecha = true;
    const auto foto = createComponentSnapshot (getLocalBounds(), true, 1.0f);
    juce::File archivo (ruta);
    archivo.deleteFile();
    {
        juce::FileOutputStream salida (archivo);
        if (salida.openedOk()) juce::PNGImageFormat().writeImageToStream (foto, salida);
    }
    if (const auto volcar = entorno ("SKZ_VOLCAR"); volcar.isNotEmpty())
    {
        auto dos = [] (double v) { return std::round (v * 100.0) / 100.0; };
        auto* o = new juce::DynamicObject();
        o->setProperty ("version", SKZ_VERSION);
        o->setProperty ("app", app);
        o->setProperty ("chico", chico);
        o->setProperty ("ancho", getWidth());
        o->setProperty ("alto", getHeight());
        o->setProperty ("escala", dos ((double) k));
        o->setProperty ("zonas", (int) zonas.size());
        o->setProperty ("cuadros", cuadros);
        o->setProperty ("msPintar", dos (msPintar));
        o->setProperty ("pedazos", pedazos);                       // cuántas veces se dibujó solo el visor
        o->setProperty ("msPedazo", dos (msPedazo));
        o->setProperty ("cuadrosPorSegundo", dos (cuadrosSeg));     // los del visor, con algo sonando
        o->setProperty ("peorCuadroMs", dos (cuadroPeorVisto));
        o->setProperty ("periodoAudioMs", dos ((double) proc.motor.visor.periodoMs.load()));
        o->setProperty ("hzPantalla", dos (1000.0 / msVblank));
        o->setProperty ("cuadrosVistos", cuadrosVistos);
        o->setProperty ("cuadrosTarde", cuadrosTarde);
        if (auto* p = getPeer()) o->setProperty ("motorDibujo", p->getAvailableRenderingEngines()[p->getCurrentRenderingEngine()]);
        o->setProperty ("partes", "barra " + juce::String (msParte[0], 2) + " · frase " + juce::String (msParte[1], 2) + " · visor " + juce::String (msParte[2], 2) + " · tira "
                                      + juce::String (msParte[3], 2) + " · avanzado " + juce::String (msParte[4], 2) + " · mandos " + juce::String (msParte[5], 2)
                                      + " (perilla " + juce::String (msDock[0], 2) + ", formas " + juce::String (msDock[1], 2) + ", ritmo y dispara " + juce::String (msDock[2], 2)
                                      + ", llega y aguja " + juce::String (msDock[3], 2) + ")");
        o->setProperty ("movimiento", dos ((double) movimiento));
        o->setProperty ("estado", estado);
        o->setProperty ("palabra", palabra);
        o->setProperty ("db", dbTxt);
        o->setProperty ("frase", chicoTxt);
        o->setProperty ("llega", llegaTxt);
        o->setProperty ("llega2", llegaTxt2);
        o->setProperty ("golpes", nGolpes);
        o->setProperty ("golpesVistos", proc.motor.golpesVistos.load());
        o->setProperty ("mediaAhora", dos ((double) mediaAhora));
        o->setProperty ("haySugerencia", haySugerencia);
        o->setProperty ("sugerenciaFirme", sugerenciaFirme);
        o->setProperty ("sugGiro", dos ((double) sugGiro));
        o->setProperty ("sugGana", dos ((double) sugGana));
        o->setProperty ("baja", dos ((double) proc.pBaja->get()));
        o->setProperty ("giro", dos ((double) proc.pGiro->get()));
        o->setProperty ("correr", dos ((double) proc.pCorrer->get()));
        o->setProperty ("rol", proc.e.rol);
        o->setProperty ("canal", proc.e.canal);
        o->setProperty ("llegaPor", proc.e.llega);
        o->setProperty ("ritmo", proc.e.ritmo);
        o->setProperty ("ritmoTipo", proc.e.ritmoTipo);
        o->setProperty ("lfo", "fase " + juce::String (proc.e.fase, 2) + " · swing " + juce::String (proc.e.swing, 2) + " · largo " + juce::String (proc.e.pwm, 2) + " · suave " + juce::String (proc.e.suave, 2));
        o->setProperty ("regla", regla.dice);                      // los números que muestra la regla del visor y dónde (de 0 a 1)
        o->setProperty ("grillaVale", textoGrilla (true));
        o->setProperty ("dispara", proc.e.dispara);
        o->setProperty ("faseAuto", proc.e.faseAuto);
        o->setProperty ("faseModo", proc.e.faseModo);
        o->setProperty ("faseCuanto", dos ((double) proc.e.faseCuanto));
        o->setProperty ("autoAhora", proc.motor.autoModo.load());
        o->setProperty ("autoMezcla", dos ((double) proc.motor.autoMezcla.load()));
        o->setProperty ("forma", proc.e.forma);
        o->setProperty ("manual", proc.e.manual);
        o->setProperty ("propia", proc.e.propia);
        o->setProperty ("puntos", skzb::aTexto (proc.e.puntos));
        o->setProperty ("latencia", proc.getLatencySamples());
        o->setProperty ("tardes", proc.tardes.load());
        if (const auto& nb = proc.notaBombo.nota(); chico)
        {
            o->setProperty ("notaBombo", notaTxt);
            o->setProperty ("notaHz", dos ((double) nb.hz));
            o->setProperty ("notaCents", dos ((double) nb.cents));
            o->setProperty ("notaFirme", dos ((double) nb.firme));
            o->setProperty ("notaClara", dos ((double) nb.clara));
            o->setProperty ("notaGolpes", nb.golpes);
            o->setProperty ("notaFrase", notaFrase);
        }
        o->setProperty ("muestrasPorSegundo", proc.getSampleRate());
        juce::Array<juce::var> lista;
        for (const auto& g : ultimos)
        {
            auto* q = new juce::DynamicObject();
            q->setProperty ("antes", dos ((double) g.antes));
            q->setProperty ("ahora", dos ((double) g.ahora));
            q->setProperty ("mejor", dos ((double) g.mejor));
            q->setProperty ("conviene", dos ((double) g.conviene));
            q->setProperty ("vale", g.vale);
            q->setProperty ("autoModo", g.autoModo);
            q->setProperty ("autoParte", dos ((double) g.autoParte));
            q->setProperty ("autoGrados", dos ((double) g.autoGrados));
            lista.add (juce::var (q));
        }
        o->setProperty ("ultimos", lista);
        o->setProperty ("gestos", gestosDicen);
        o->setProperty ("fix", fixPruebaDice);
        juce::File (volcar).replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone) juce::JUCEApplicationBase::quit();
}

// Hace con el mouse y las teclas lo que haría una persona (llamando a las mismas funciones que llama el mouse de verdad) y
// anota qué anduvo. Con SKZ_GESTOS=2 deja al final una forma dibujada en MANUAL, para la foto.
juce::String Editor::gestos()
{
    juce::StringArray dice;
    auto anota = [&dice] (const char* nombre, bool bien) { dice.add (juce::String::fromUTF8 (nombre) + (bien ? " ok" : " MAL")); };
    auto clic = [this] (int id, int dato = 0) -> bool
    {
        refrescar();
        const auto* z = zonaDe (id, dato);
        if (z == nullptr || ! z->vale) return false;
        const auto c = z->r.getCentre();
        abajo (c, SIN_TECLAS);
        arriba (c);
        return true;
    };
    auto casi = [] (float a, float b, float margen = 1.0e-3f) { return std::abs (a - b) <= margen; };
    // un clic (o un doble clic) en un lugar de una barrita: 0 es la punta izquierda, 1 la derecha
    auto barrita = [this] (int cual, float donde, bool dos) -> bool
    {
        refrescar();
        const auto* z = zonaDe (Z_RANGO, cual);
        if (z == nullptr || ! z->vale) return false;
        const auto r = z->r.reduced (6.0f, 0.0f);
        const juce::Point<float> a (r.getX() + r.getWidth() * donde, r.getCentreY());
        abajo (a, SIN_TECLAS);
        if (dos) doble (a, SIN_TECLAS);
        arriba (a);
        return true;
    };
    const auto inicial = proc.e;
    const float baja0 = proc.pBaja->get(), giro0 = proc.pGiro->get();
    const bool avanzado0 = avanzado, en0 = en;
    const double escala0 = (double) proc.ajustes.getProperty ("escala", 1.0);
    const bool dejarDibujo = entorno ("SKZ_GESTOS") == "2";

    if (chico)   // la ventana chica del emisor
    {
        anota ("emisor: canal +", clic (Z_CANAL, 1) && proc.e.canal == inicial.canal + 1);
        anota ("emisor: canal −", clic (Z_CANAL, -1) && proc.e.canal == inicial.canal);
        anota ("emisor: la latencia es la de los que escuchan", proc.getLatencySamples() == proc.motor.margenLleno() + proc.retardoDelEmisor());
        anota ("emisor: pasa a EL BAJO y la ventana se agranda", clic (Z_ROL, Procesador::ROL_BAJO) && ! chico && baseW > 1000.0f && getWidth() > 600);
        anota ("emisor: vuelve a EL BOMBO y la ventana se achica", clic (Z_ROL, Procesador::ROL_BOMBO) && chico && baseW < 600.0f);
        if (entorno ("SKZ_BOMBO_HZ").isNotEmpty()) anota ("emisor: cada bombo suelta una onda (dos por segundo en la prueba)", ondasEmisor.size() >= 2 && ondasEmisor.size() <= 4);
        anota ("emisor: EN", clic (Z_EN) && en);
        anota ("emisor: ES", clic (Z_ES) && ! en);
        ponerIdioma (en0);
        return dice.joinIntoString ("; ");
    }

    // SENCILLO: lo que se ve al abrir. Lo justo, y lo demás no está.
    ponerAvanzado (false);
    {
        refrescar();
        int formas = 0, ritmos = 0;
        for (int i = 0; i < skzb::N_FORMAS; ++i)
            if (const auto* z = zonaDe (Z_FORMA, i); z != nullptr && z->vale) ++formas;
        for (int i = 0; i < skzb::N_RITMOS; ++i)
            if (const auto* z = zonaDe (Z_RITMO, i); z != nullptr && z->vale) ++ritmos;
        anota ("SENCILLO: están las 16 formas y seis ritmos (sin 1/32 ni 4 compases)", formas == 16 && ritmos == 6 && zonaDe (Z_RITMO, 7) == nullptr && zonaDe (Z_RITMO, 5) == nullptr);
        bool nada = zonaDe (Z_TODO, 0) == nullptr && zonaDe (Z_TODO, 1) == nullptr && zonaDe (Z_TIPO_RITMO, 1) == nullptr && zonaDe (Z_TIPO_RITMO, 2) == nullptr
                 && zonaDe (Z_IMAN) == nullptr && zonaDe (Z_LIMPIAR) == nullptr && zonaDe (Z_DESHACER) == nullptr && zonaDe (Z_USAR) == nullptr;
        for (int i = R_GIRO; i <= R_MOVER; ++i) nada = nada && zonaDe (Z_RANGO, i) == nullptr;
        for (int d : { (int) skzb::DISPARA_TEMPO, (int) skzb::DISPARA_MIDI, (int) skzb::DISPARA_BOMBO }) nada = nada && zonaDe (Z_DISPARA, d) == nullptr;
        for (int gr : { 4, 8, 16, 32 }) nada = nada && zonaDe (Z_GRILLA, gr) == nullptr;
        anota ("SENCILLO: no están las herramientas de dibujar, los mandos del LFO, LO DISPARA, BAJA ni A MANO", nada);
        const auto* v = zonaDe (Z_VISOR);
        const bool quieto = v != nullptr && ! v->vale;
        const auto antes = proc.e.puntos;
        const auto c = rectVisor().getCentre();
        abajo (c, SIN_TECLAS);
        doble (c, SIN_TECLAS);
        arriba (c);
        anota ("SENCILLO: la forma se ve pero no se dibuja ahí", quieto && proc.e.puntos == antes && proc.e.propia == inicial.propia
                                                                    && ! keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)));
    }
    anota ("SENCILLO: un clic en una forma la pone", clic (Z_FORMA, 5) && proc.e.forma == 5 && ! proc.e.propia && (! proc.e.manual || proc.e.puntos == skzb::formasDeFabrica()[5].p));
    anota ("SENCILLO: ritmo 1/8 y 2 compases", clic (Z_RITMO, 1) && proc.e.ritmo == 1 && proc.motor.aj.ritmo.load() == 1 && clic (Z_RITMO, 4) && proc.e.ritmo == 4 && proc.motor.aj.ritmo.load() == 4);
    proc.e.ritmoTipo = 1;   // un tresillo que quedó puesto desde AVANZADO
    cambio();
    anota ("SENCILLO: elegir un ritmo saca el tresillo", clic (Z_RITMO, 2) && proc.e.ritmo == 2 && proc.e.ritmoTipo == 0 && proc.motor.aj.ritmoTipo.load() == 0);
    {
        refrescar();
        bool bien = false;
        if (const auto* z = zonaDe (Z_PERILLA); z != nullptr && z->vale && z->r.getWidth() > 180.0f)
        {
            const auto c = z->r.getCentre();
            ponerParam (*proc.pBaja, 20.0f);
            abajo (c, SIN_TECLAS);
            arrastre (c.translated (0.0f, -50.0f), SIN_TECLAS);   // 50 de 200 píxeles: 9 dB más
            arriba (c.translated (0.0f, -50.0f));
            const float v1 = proc.pBaja->get();
            rueda (c, -1.0f, SIN_TECLAS);
            bien = casi (v1, 29.0f, 0.15f) && casi (proc.pBaja->get(), 28.0f, 0.15f) && gesto == nullptr;
        }
        anota ("SENCILLO: la perilla grande (arrastre y rueda)", bien);
        ponerParam (*proc.pBaja, baja0);
    }
    {   // FASE AUTO: un botón. La caja del bombo aparece recién cuando hace falta.
        if (proc.e.faseAuto) clic (Z_AUTO);
        refrescar();
        const bool sinCaja = app || proc.e.dispara == skzb::DISPARA_BOMBO || zonaDe (Z_ROL, Procesador::ROL_BOMBO) == nullptr;
        const bool prende = clic (Z_AUTO) && proc.e.faseAuto && proc.motor.aj.autoFase.load();
        refrescar();
        const bool conCaja = app || (zonaDe (Z_ROL, Procesador::ROL_BOMBO) != nullptr && zonaDe (Z_LLEGA, Procesador::LLEGA_LATERAL) != nullptr);
        anota ("SENCILLO: FASE AUTO se prende con un clic y recién ahí aparece la caja del bombo", sinCaja && prende && conCaja && clic (Z_AUTO) && ! proc.e.faseAuto);
        clic (Z_AUTO);
        const bool buscan = std::abs (ms() - buscaDesde) < 1000.0;
        clic (Z_AUTO);
        anota ("SENCILLO: al prender FASE AUTO salen las dos ondas, y al apagarla se van", buscan && buscaDesde < 0.0);
    }
    proc.e = inicial;
    ponerParam (*proc.pBaja, baja0);
    cambio();

    if (const auto donde = entorno ("SKZ_INSTRUCTIVO"); donde.isNotEmpty())
    {
        juce::File (donde).deleteFile();
        const bool es = clic (Z_MANUAL) && juce::File (donde).loadFileAsString().trim().endsWith ("SKZ-BINARY-instructivo.pdf");
        ponerIdioma (true);
        const bool ingles = clic (Z_MANUAL) && juce::File (donde).loadFileAsString().trim().endsWith ("SKZ-BINARY-manual-en.pdf");
        ponerIdioma (en0);
        anota ("«?» abre el instructivo, cada idioma el suyo", (es || en0) && ingles);
    }
    anota ("AVANZADO", clic (Z_AVANZADO) && avanzado);
    {
        refrescar();
        int hay = 0;
        for (int i = 0; i < skzb::N_FORMAS; ++i)
            if (const auto* z = zonaDe (Z_FORMA, i); z != nullptr && z->vale) ++hay;
        anota ("las 16 formas están a la vista", hay == 16 && skzb::N_FORMAS == 16);
    }
    anota ("forma Recta", clic (Z_FORMA, 3) && proc.e.forma == 3);
    anota ("ritmo 1/8", clic (Z_RITMO, 1) && proc.e.ritmo == 1 && proc.motor.aj.ritmo.load() == 1);
    anota ("ritmo 1/2", clic (Z_RITMO, 6) && proc.e.ritmo == 6 && proc.motor.aj.ritmo.load() == 6);
    anota ("ritmo 1/32", clic (Z_RITMO, 7) && proc.e.ritmo == 7 && proc.motor.aj.ritmo.load() == 7);
    anota ("ritmo 1/4", clic (Z_RITMO, 2) && proc.e.ritmo == 2);
    anota ("TRESILLO se pone y se saca", clic (Z_TIPO_RITMO, 1) && proc.e.ritmoTipo == 1 && proc.motor.aj.ritmoTipo.load() == 1 && clic (Z_TIPO_RITMO, 1) && proc.e.ritmoTipo == 0);
    anota ("PUNTILLO se pone y se saca", clic (Z_TIPO_RITMO, 2) && proc.e.ritmoTipo == 2 && proc.motor.aj.ritmoTipo.load() == 2 && clic (Z_TIPO_RITMO, 2) && proc.e.ritmoTipo == 0);
    anota ("dispara MIDI: FASE DEL LFO y SWING quedan apagados", clic (Z_DISPARA, skzb::DISPARA_MIDI) && proc.motor.aj.dispara.load() == skzb::DISPARA_MIDI && ! barrita (R_FASE, 0.5f, false) && ! barrita (R_SWING, 0.5f, false));
    anota ("dispara TEMPO: no le agrega demora a la pista", clic (Z_DISPARA, skzb::DISPARA_TEMPO) && proc.motor.aj.dispara.load() == skzb::DISPARA_TEMPO && proc.getLatencySamples() == 0);
    anota ("FASE DEL LFO: clic y doble clic", barrita (R_FASE, 0.25f, false) && casi (proc.e.fase, 0.25f, 0.011f) && casi ((float) proc.motor.aj.fase.load(), proc.e.fase)
                                               && barrita (R_FASE, 0.25f, true) && proc.e.fase == 0.0f);
    anota ("SWING: clic y doble clic", barrita (R_SWING, 0.5f, false) && casi (proc.e.swing, 0.5f, 0.011f) && casi ((float) proc.motor.aj.swing.load(), proc.e.swing)
                                        && barrita (R_SWING, 0.5f, true) && proc.e.swing == 0.0f);
    anota ("LARGO: clic y doble clic", barrita (R_PWM, 0.75f, false) && casi (proc.e.pwm, 0.5f, 0.011f) && casi ((float) proc.motor.aj.pwm.load(), proc.e.pwm)
                                        && barrita (R_PWM, 0.75f, true) && proc.e.pwm == 0.0f);
    anota ("SUAVE: clic y doble clic", barrita (R_SUAVE, 0.5f, false) && casi (proc.e.suave, 0.5f, 0.011f) && casi ((float) proc.motor.aj.suave.load(), proc.e.suave)
                                        && barrita (R_SUAVE, 0.5f, true) && proc.e.suave == 0.0f);
    anota ("dispara BOMBO: vuelve el margen de 10 ms", clic (Z_DISPARA, skzb::DISPARA_BOMBO) && proc.motor.aj.dispara.load() == skzb::DISPARA_BOMBO
                                                         && proc.getLatencySamples() == proc.motor.margenLleno() + (! app && proc.e.llega == Procesador::LLEGA_EMISOR ? proc.retardoDelEmisor() : 0));
    {
        refrescar();
        bool bien = false;
        if (const auto* z = zonaDe (Z_PERILLA))
        {
            const auto c = z->r.getCentre();
            ponerParam (*proc.pBaja, 20.0f);
            abajo (c, SIN_TECLAS);
            arrastre (c.translated (0.0f, -50.0f), SIN_TECLAS);   // 50 de 200 píxeles: 9 dB más
            arriba (c.translated (0.0f, -50.0f));
            const float v1 = proc.pBaja->get();
            rueda (c, -1.0f, SIN_TECLAS);
            const float v2 = proc.pBaja->get();
            abajo (c, SIN_TECLAS);
            doble (c, SIN_TECLAS);
            arriba (c);
            bien = casi (v1, 29.0f, 0.15f) && casi (v2, 28.0f, 0.15f) && casi (proc.pBaja->get(), 30.0f, 0.01f) && gesto == nullptr;
        }
        anota ("perilla: arrastre, rueda y doble clic", bien);
    }
    {
        refrescar();
        bool bien = false;
        if (const auto* z = zonaDe (Z_RANGO, R_GIRO))
        {
            const auto r = z->r.reduced (6.0f, 0.0f);
            const juce::Point<float> a (r.getX() + r.getWidth() * 0.75f, r.getCentreY()), b (r.getX() + r.getWidth() * 0.875f, r.getCentreY());
            abajo (a, SIN_TECLAS);
            arriba (a);
            const float v1 = proc.pGiro->get();   // tres cuartos de −180 a 180: 90
            abajo (a, SIN_TECLAS);
            arrastre (b, SIN_TECLAS);
            arriba (b);
            const float v2 = proc.pGiro->get();   // 135
            rueda (b, 1.0f, SIN_TECLAS);
            const float v3 = proc.pGiro->get();   // 140
            abajo (b, SIN_TECLAS);
            doble (b, SIN_TECLAS);
            arriba (b);
            bien = casi (v1, 90.0f, 2.0f) && casi (v2, 135.0f, 2.0f) && casi (v3, v2 + 5.0f, 0.01f) && casi (proc.pGiro->get(), 0.0f, 0.01f) && gesto == nullptr;
        }
        anota ("GIRO: clic, arrastre, rueda y doble clic", bien);
    }
    {
        refrescar();
        bool bien = false;
        if (const auto* z = zonaDe (Z_RANGO, R_CORTE))
        {
            const auto r = z->r.reduced (6.0f, 0.0f);
            const juce::Point<float> a (r.getX() + r.getWidth() * 0.25f, r.getCentreY());
            abajo (a, SIN_TECLAS);
            arriba (a);
            const float v1 = proc.e.corte, v1m = proc.motor.aj.corte.load();   // un cuarto de 60 a 300: 120
            abajo (a, SIN_TECLAS);
            doble (a, SIN_TECLAS);
            arriba (a);
            bien = casi (v1, 120.0f, 0.01f) && casi (v1m, 120.0f, 0.01f) && casi (proc.e.corte, 150.0f, 0.01f);
        }
        anota ("CORTE: clic y doble clic", bien);
    }
    {   // es de la ventana: se guarda con el idioma y el tamaño, y no cambia nada del sonido
        const float mov0 = movimiento;
        const auto guardado = [this] { return (int) proc.ajustes.getProperty ("movimiento", -1); };
        const bool quieto = barrita (R_MOVER, 0.0f, false) && movimiento == 0.0f && guardado() == 0;
        const bool medio = barrita (R_MOVER, 0.5f, false) && casi (movimiento, 0.5f, 0.011f) && guardado() == juce::roundToInt (100.0f * movimiento);
        const bool lleno = barrita (R_MOVER, 1.0f, false) && movimiento == 1.0f && guardado() == 100;
        const bool fabrica = barrita (R_MOVER, 0.5f, true) && casi (movimiento, 0.7f) && guardado() == 70;
        anota ("MOVIMIENTO DEL DIBUJO: de 0 a 100, se guarda, y con doble clic vuelve a 70", quieto && medio && lleno && fabrica);
        ponerRango (R_MOVER, 100.0f * mov0);
    }
    anota ("baja GRAVES", clic (Z_TODO, 0) && ! proc.e.todo && ! proc.motor.aj.todo.load());
    anota ("baja TODO", clic (Z_TODO, 1) && proc.e.todo && proc.motor.aj.todo.load());
    {   // FASE AUTO: el botón, la llave y cuánto gira (acá LO DISPARA quedó en BOMBO)
        const int lat0 = proc.getLatencySamples(), retE = ! app && proc.e.llega == Procesador::LLEGA_EMISOR ? proc.retardoDelEmisor() : 0;
        anota ("FASE AUTO: se prende y la pista pasa a demorar 40 ms (PRECISIÓN, de fábrica)", clic (Z_AUTO) && proc.e.faseAuto && proc.motor.aj.autoFase.load() && proc.e.faseModo == 1
                                                                                                  && proc.getLatencySamples() == proc.motor.margenPrecision() + retE);
        anota ("FASE AUTO: el GIRO pasa a ser CUÁNTO GIRA (clic y doble clic)", ! barrita (R_GIRO, 0.5f, false) && barrita (R_CUANTO, 0.5f, false) && casi (proc.e.faseCuanto, 0.5f, 0.011f)
                                                                                  && casi ((float) proc.motor.aj.autoCuanto.load(), proc.e.faseCuanto, 0.011f)
                                                                                  && barrita (R_CUANTO, 0.5f, true) && proc.e.faseCuanto == 1.0f);
        anota ("FASE AUTO: CERO LATENCIA saca los 40 ms", clic (Z_AUTO_MODO, 0) && proc.e.faseModo == 0 && proc.getLatencySamples() == lat0);
        anota ("FASE AUTO: PRECISIÓN los vuelve a poner", clic (Z_AUTO_MODO, 1) && proc.e.faseModo == 1 && proc.getLatencySamples() == proc.motor.margenPrecision() + retE);
        if (! app)
        {
            const bool aTempo = clic (Z_DISPARA, skzb::DISPARA_TEMPO);
            refrescar();
            anota ("FASE AUTO: a TEMPO sigue a la vista por dónde llega el bombo, y sigue viendo venir el golpe", aTempo && zonaDe (Z_LLEGA, Procesador::LLEGA_LATERAL) != nullptr
                                                                                                                 && proc.getLatencySamples() == proc.motor.margenPrecision() + retE && clic (Z_DISPARA, skzb::DISPARA_BOMBO));
        }
        const bool apaga = clic (Z_AUTO);
        refrescar();
        anota ("FASE AUTO: se apaga y todo vuelve como estaba", apaga && ! proc.e.faseAuto && ! proc.motor.aj.autoFase.load() && proc.getLatencySamples() == lat0 && zonaDe (Z_RANGO, R_GIRO) != nullptr
                                                                  && zonaDe (Z_AUTO_MODO, 1) == nullptr);
    }
    if (app)
    {
        anota ("bajo AL REVÉS", clic (Z_DEMO, 2) && proc.demoBajo.load() == 2);
        anota ("bajo RODANTE", clic (Z_DEMO, 0) && proc.demoBajo.load() == 0);
        const bool tocaba = proc.demoTocando.load();
        anota ("TOCAR y PARAR", clic (Z_TOCAR) && proc.demoTocando.load() != tocaba && clic (Z_TOCAR) && proc.demoTocando.load() == tocaba);
        anota ("barra espaciadora", keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && proc.demoTocando.load() != tocaba
                                        && keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && proc.demoTocando.load() == tocaba);
    }
    else   // lo que solo existe en el DAW: por dónde llega el bombo, el canal y el papel
    {
        auto* canal = proc.canalActual();
        anota ("llega por ENTRADA LATERAL: latencia de 10 ms", clic (Z_LLEGA, Procesador::LLEGA_LATERAL) && proc.e.llega == Procesador::LLEGA_LATERAL
                                                                 && proc.getLatencySamples() == proc.motor.margenLleno() && (canal == nullptr || canal->oyentes.load() == 0));
        anota ("llega por EMISOR: latencia de 10 ms más el retardo", clic (Z_LLEGA, Procesador::LLEGA_EMISOR) && proc.getLatencySamples() == proc.motor.margenLleno() + proc.retardoDelEmisor()
                                                                       && canal != nullptr && canal->oyentes.load() == 1);
        anota ("canal +", clic (Z_CANAL, 1) && proc.e.canal == inicial.canal + 1 && proc.canalActual() != canal);
        anota ("canal −", clic (Z_CANAL, -1) && proc.e.canal == inicial.canal && proc.canalActual() == canal);
        anota ("pasa a EL BOMBO y la ventana se achica", clic (Z_ROL, Procesador::ROL_BOMBO) && chico && baseW < 600.0f && canal != nullptr && canal->emisores.load() == 1 && canal->oyentes.load() == 0);
        anota ("vuelve a EL BAJO y la ventana se agranda", clic (Z_ROL, Procesador::ROL_BAJO) && ! chico && baseW > 1000.0f && canal != nullptr && canal->emisores.load() == 0);
    }
    anota ("EN", clic (Z_EN) && en);
    anota ("ES", clic (Z_ES) && ! en);
    {
        const int w0 = getWidth();
        rueda ({ 500.0f, 300.0f }, 1.0f, juce::ModifierKeys (juce::ModifierKeys::ctrlModifier));
        const int w1 = getWidth();
        rueda ({ 500.0f, 300.0f }, -1.0f, juce::ModifierKeys (juce::ModifierKeys::ctrlModifier));
        anota ("Ctrl + rueda agranda y achica la ventana", w1 > w0 && std::abs (getWidth() - w0) <= 2);
    }

    // el dibujo de la forma: está siempre en el visor
    anota ("DIBUJO: la forma elegida queda en el visor, lista para retocar", proc.e.manual && proc.motor.aj.manual.load() && ! proc.e.propia && proc.e.forma == 3 && proc.e.puntos == skzb::formasDeFabrica()[3].p);
    {
        refrescar();
        const auto G = geoVisor();
        auto lugar = [&G] (float x, float y) { return juce::Point<float> (G.x0 + x * G.an, G.yB - y * G.alto); };
        auto& P = proc.e.puntos;   // la Recta: (0, 0) (0,6, 1) (1, 1)
        const auto n0 = P.size();
        abajo (lugar (0.25f, 0.75f), SIN_TECLAS);
        doble (lugar (0.25f, 0.75f), SIN_TECLAS);
        arriba (lugar (0.25f, 0.75f));
        anota ("DIBUJO: doble clic pone un punto, pegado a la grilla", P.size() == n0 + 1 && proc.e.propia && sel == 1 && casi (P[1].x, 0.25f) && casi (P[1].y, 0.75f));
        abajo (lugar (0.25f, 0.75f), SIN_TECLAS);
        arrastre (lugar (0.375f, 0.25f), SIN_TECLAS);
        arriba (lugar (0.375f, 0.25f));
        anota ("DIBUJO: arrastrar un punto", P.size() == n0 + 1 && casi (P[1].x, 0.375f) && casi (P[1].y, 0.25f));
        abajo (lugar (0.375f, 0.25f), SIN_TECLAS);
        arrastre (lugar (0.41f, 0.31f), juce::ModifierKeys (juce::ModifierKeys::altModifier));
        arriba (lugar (0.41f, 0.31f));
        anota ("DIBUJO: con Alt, sin imán", casi (P[1].x, 0.41f, 0.003f) && casi (P[1].y, 0.31f, 0.003f));
        abajo (lugar (0.41f, 0.31f), SIN_TECLAS);
        arrastre (lugar (0.9f, 0.5f), SIN_TECLAS);
        arriba (lugar (0.9f, 0.5f));
        anota ("DIBUJO: un punto no pasa al siguiente (queda un salto derecho)", P.size() == n0 + 1 && casi (P[1].x, P[2].x) && casi (P[1].y, 0.5f));
        {
            bool bien = false;
            const auto mj = manijas (geoVisor());
            for (const auto& m : mj)
                if (m.curva && m.i == 0)
                {
                    const juce::Point<float> a (m.x, m.y);
                    abajo (a, SIN_TECLAS);
                    arrastre (a.translated (0.0f, 30.0f), SIN_TECLAS);
                    arriba (a.translated (0.0f, 30.0f));
                    const float t1 = P[0].t;
                    bool derecho = false;
                    for (const auto& m2 : manijas (geoVisor()))
                        if (m2.curva && m2.i == 0)
                        {
                            const juce::Point<float> b (m2.x, m2.y);
                            abajo (b, SIN_TECLAS);
                            doble (b, SIN_TECLAS);
                            arriba (b);
                            derecho = P[0].t == 0.0f && P[0].tipo == 'c';
                            break;
                        }
                    bien = t1 > 0.05f && derecho;   // llevado para abajo, el tramo sale más lento
                    break;
                }
            anota ("DIBUJO: el punto chico dobla el tramo, y con doble clic vuelve derecho", bien);
        }
        abajo (lugar (0.15f, 0.9f), juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier));
        arriba (lugar (0.15f, 0.9f));
        anota ("DIBUJO: clic derecho pasa el tramo a ese", P[0].tipo == 's' && sel == 0 && casi (P[0].t, 1.0f / 3.0f));
        anota ("DIBUJO: ESCALÓN", clic (Z_TIPO, 'e') && P[0].tipo == 'e');
        anota ("DIBUJO: DESHACER", clic (Z_DESHACER) && P[0].tipo == 's');
        anota ("DIBUJO: Ctrl+Z", keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) && P[0].tipo == 'c');
        abajo (lugar (P[1].x, P[1].y), SIN_TECLAS);
        arriba (lugar (P[1].x, P[1].y));
        anota ("DIBUJO: Supr borra el punto elegido", sel == 1 && keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && P.size() == n0);
        abajo (lugar (0.5f, 0.25f), SIN_TECLAS);
        doble (lugar (0.5f, 0.25f), SIN_TECLAS);
        arriba (lugar (0.5f, 0.25f));
        const bool puesto = P.size() == n0 + 1;
        abajo (lugar (0.5f, 0.25f), SIN_TECLAS);
        doble (lugar (0.5f, 0.25f), SIN_TECLAS);
        arriba (lugar (0.5f, 0.25f));
        anota ("DIBUJO: doble clic en un punto lo borra", puesto && P.size() == n0);
        anota ("DIBUJO: GRILLA de 16", clic (Z_GRILLA, 16) && proc.e.grilla == 16);
        anota ("DIBUJO: IMÁN apagado y prendido", clic (Z_IMAN) && ! proc.e.iman && clic (Z_IMAN) && proc.e.iman);
        anota ("DIBUJO: LIMPIAR deja una recta", clic (Z_LIMPIAR) && P.size() == 2 && P[0].y == 0.0f && P[1].y == 1.0f);
        anota ("DIBUJO: una forma de fábrica se carga en el visor", clic (Z_FORMA, 0) && proc.e.forma == 0 && ! proc.e.propia && P == skzb::formasDeFabrica()[0].p);
        anota ("DIBUJO: la última de las 16 también", clic (Z_FORMA, 15) && proc.e.forma == 15 && ! proc.e.propia && P == skzb::formasDeFabrica()[15].p
                                                     && clic (Z_FORMA, 0) && P == skzb::formasDeFabrica()[0].p);
        skzb::Tabla t;
        skzb::aTabla (P, t);
        anota ("DIBUJO: lo dibujado es lo que suena", casi ((float) skzb::deTabla (t, 0.2), (float) skzb::valorForma (P, 0.2), 0.002f));
    }

    anota ("de AVANZADO se vuelve a SENCILLO con un clic", clic (Z_SIMPLE) && ! avanzado && clic (Z_AVANZADO) && avanzado);

    // todo como estaba (o, para la foto, una forma dibujada con un salto derecho)
    proc.e = inicial;
    if (dejarDibujo)
    {
        proc.e.manual = true;
        proc.e.propia = true;
        proc.e.grilla = 8;
        proc.e.puntos = { { 0.0f, 0.0f, skzb::tension (1.6), 'c' }, { 0.375f, 1.0f, 0.0f, 'c' }, { 0.5f, 1.0f, 0.0f, 'c' },
                          { 0.5f, 0.25f, 1.0f / 3.0f, 's' }, { 0.75f, 1.0f, 0.0f, 'c' }, { 1.0f, 1.0f, 0.0f, 'c' } };
        sel = 3;
    }
    else sel = -1;
    historia.clear();
    ponerParam (*proc.pBaja, baja0);
    ponerParam (*proc.pGiro, giro0);
    proc.ajustes.setProperty ("escala", escala0, nullptr);
    ponerAvanzado (avanzado0);
    ponerIdioma (en0);
    cambio();
    acomodarVentana();
    return dice.joinIntoString ("; ");
}
