#include "EditorComun.h"
#include "BinaryData.h"

using namespace bin;
using skz::pintar::texto;

namespace
{
    const auto IZQ = juce::Justification::left;
    const auto CEN = juce::Justification::horizontallyCentred;
    const auto DER = juce::Justification::right;

    struct Viene { const char* es; const char* in; const char* tipEs; const char* tipIn; };
    const Viene VIENE[] = {
        { "BANDAS", "BANDS", "Tres bandas: cada una con su bombeo. Viene más adelante.", "Three bands, each with its own pump. Coming later on." },
        { "ESPECTRAL", "SPECTRAL", "Baja solo lo que pisa el bombo. Viene más adelante.", "Ducks only what the kick masks. Coming later on." },
        { "FILTRO", "FILTER", "Un filtro que se mueve con la forma. Viene más adelante.", "A filter that moves with the shape. Coming later on." },
        { "PANEO", "PAN", "Paneo con el LFO. Viene más adelante.", "Panning with the LFO. Coming later on." },
        { "ANCHO", "WIDTH", "Ancho que respira. Viene más adelante.", "Breathing width. Coming later on." },
        { "PISTAS", "TRACKS", "Varias pistas con un mismo bombo. Viene más adelante.", "Several tracks with one kick. Coming later on." },
        { "NOTAS", "NOTES", "Avisa cuando chocan las notas. Viene más adelante.", "Warns when the notes clash. Coming later on." },
        { "COSMOS", "COSMOS", "SKZ COSMOS con el antes y el después. Viene más adelante.", "SKZ COSMOS with before and after. Coming later on." },
        { "ENVIAR", "SEND", "Manda la forma a otro plugin. Viene más adelante.", "Sends the shape to another plugin. Coming later on." } };
    const int N_VIENE = (int) (sizeof (VIENE) / sizeof (VIENE[0]));

    float lim01 (float v) { return juce::jlimit (0.0f, 1.0f, v); }
    void arco (juce::Path& p, float cx, float cy, float r, float desde, float hasta)   // ángulos como en el boceto: 0 a la derecha, crecen hacia abajo
    {
        p.addCentredArc (cx, cy, r, r, 0.0f, desde + PI * 0.5f, hasta + PI * 0.5f, true);
    }
}

Editor::Editor (Procesador& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&aspecto);
    ++skz::ventanasAbiertas();
    app = proc.esApp();
    en = proc.ajustes.getProperty ("idioma").toString() == "en";
    avanzado = (bool) proc.ajustes.getProperty ("avanzado");
    leerMovimiento();
    if (! proc.e.manual) { proc.ponerManual (true); proc.aplicar (false); }   // un proyecto de la 0.1 con una forma de fábrica: pasa al visor, lista para retocar
    {   // ¿es la que puso el instalador, o una copia suelta? (en Mac el instalador deja todo en /Library/Audio/Plug-Ins y /Applications)
        const auto yo = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
       #if JUCE_MAC
        const auto casa = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        esInstalada = yo.startsWith ("/Library/Audio/Plug-Ins/") || yo.startsWith ("/Applications/") || yo.startsWith (casa + "/Library/Audio/Plug-Ins/");
       #else
        esInstalada = yo.containsIgnoreCase ("Program Files");
       #endif
        if (proc.sinGuardar && entorno ("SKZ_COMO_INSTALADA") == "1") esInstalada = true;   // para las fotos del instructivo
    }
    {   // el logo de BE SKILLZ: un clic y salen sus redes (como en toda la familia)
        auto normal = juce::Drawable::createFromImageData (BinaryData::logobeskillz_svg, BinaryData::logobeskillz_svgSize);
        if (normal != nullptr)
        {
            auto encima = normal->createCopy();
            normal->replaceColour (juce::Colours::white, col::plata);
            encima->replaceColour (juce::Colours::white, col::dorado);
            bRedes.setImages (normal.get(), encima.get());
        }
        bRedes.setEdgeIndent (0);
        bRedes.setColour (juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
        bRedes.setColour (juce::DrawableButton::backgroundOnColourId, juce::Colours::transparentBlack);
        bRedes.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        bRedes.onClick = [this] { menuRedes(); };
        addAndMakeVisible (bRedes);
    }
    ponerIdioma (en);
    setWantsKeyboardFocus (true);
    setOpaque (true);
    tAbierto = tAntes = ms();
    cambioVisto = proc.cambio.load();
    setResizable (true, true);
    acomodarVentana();
    startTimerHz (30);
    // El visor (el cursor y las ondas) va al ritmo de la pantalla: 60 veces por segundo o las que dé el monitor, no las 30 del reloj.
    alRitmoDeLaPantalla = std::make_unique<juce::VBlankAttachment> (this, [this] (double) { cuadro(); });
}

Editor::~Editor()
{
    alRitmoDeLaPantalla.reset();
    stopTimer();
    cerrarGesto();
    if (escalaSucia) proc.guardarGlobal();
    setLookAndFeel (nullptr);
    // la última ventana que se cierra suelta las letras e imágenes guardadas (ver vaciarCaches en Estilo.h)
    if (--skz::ventanasAbiertas() <= 0) { skz::ventanasAbiertas() = 0; skz::vaciarCaches(); }
}

// El tamaño: la base (grande para EL BAJO, chica para el emisor) por la escala que eligió el usuario estirando la ventana.
void Editor::acomodarVentana()
{
    chico = ! app && proc.e.rol == Procesador::ROL_BOMBO;
    baseW = chico ? 560.0f : 1100.0f;
    baseH = chico ? 500.0f : 620.0f;
    float esc = juce::jlimit (0.6f, 2.4f, (float) (double) proc.ajustes.getProperty ("escala", 1.0));
    if (const auto t = entorno ("SKZ_TAMANO"); t.isNotEmpty()) esc = juce::jlimit (0.6f, 2.4f, t.getFloatValue());
    acomodando = true;
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setResizeLimits (juce::roundToInt (baseW * 0.6f), juce::roundToInt (baseH * 0.6f), juce::roundToInt (baseW * 2.4f), juce::roundToInt (baseH * 2.4f));
    setSize (juce::roundToInt (baseW * esc), juce::roundToInt (baseH * esc));
    acomodando = false;
    resized();
}

void Editor::resized()
{
    k = juce::jmax (0.2f, (float) getWidth() / baseW);
    const float w = 78.0f, h = 14.0f;
    bRedes.setBounds (juce::Rectangle<float> ((baseW - 10.0f - w) * k, (30.0f - h * 0.5f) * k, w * k, h * k).toNearestInt());
    if (! acomodando && std::abs (k - (float) (double) proc.ajustes.getProperty ("escala", 1.0)) > 0.005f)
    {
        proc.ajustes.setProperty ("escala", (double) k, nullptr);
        escalaSucia = true;
        tEscala = ms();
    }
}

juce::String Editor::textoVersion (bool largo) const
{
    juce::String t (SKZ_VERSION);
    if (hayNovedad()) return t + U (" \xe2\x86\x92 ") + busquedaSola().n.version;
    if (largo) t << U (" \xc2\xb7 ") << (esInstalada ? T ("instalada", "installed") : T ("copia de prueba", "test copy"));
    return t;
}

void Editor::caja (juce::Graphics& g, juce::Rectangle<float> r) { pintar::marco (g, r, cPanel, cLinea, 10.0f); }

void Editor::titulo3 (juce::Graphics& g, const juce::String& s, float x, float yBase) { texto (g, s, x, yBase, fD (10.5f, true, 0.14f), cGris); }

void Editor::chip (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t, bool puesto, int id, int dato, const char* es, const char* in, bool vale, float px)
{
    const bool encima = vale && r.contains (raton);
    const auto fondo = puesto ? juce::Colour (0xff372d1b) : cPanel2, borde = puesto ? cDorado : encima ? cSobre : cLinea, color = ! vale ? cApagado : puesto ? cChipOn : cPlata;
    // Entero como una imagen guardada (el fondo, el borde y el nombre): son más de veinte por cuadro, casi nunca cambian y, medido,
    // los mandos de abajo eran la mitad de lo que tardaba en dibujarse la ventana. Va en píxeles justos, para que no quede blando.
    const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    auto enPixel = [esc] (float v) { return std::round (v * esc) / esc; };
    const juce::Rectangle<float> rp (enPixel (r.getX()), enPixel (r.getY()), enPixel (r.getWidth()), enPixel (r.getHeight()));
    pintar::estampa (g, "chip" + t + (puesto ? "1" : "0") + (encima ? "1" : "0") + (vale ? "1" : "0") + juce::String (juce::roundToInt (px * 10.0f)), rp, 1.0f,
                     [&] (juce::Graphics& gi, juce::Rectangle<float> z)
                     {
                         pintar::marco (gi, z, fondo, borde, 7.0f);
                         texto (gi, t, z.getCentreX(), z.getCentreY() + px * 0.37f, fD (px, true, 0.06f), color, CEN, z.getWidth());
                     });
    zona (r, id, dato, es, in, vale);
}

float Editor::filaDeChips (juce::Graphics& g, float x, float y, float alto, const juce::StringArray& nombres, int puesto, int id, const int* datos,
                           const char* es, const char* in, bool vale, float px, float anchoFijo)
{
    const auto f = fD (px, true, 0.06f);
    for (int i = 0; i < nombres.size(); ++i)
    {
        const int d = datos != nullptr ? datos[i] : i;
        const float w = anchoFijo > 0.0f ? anchoFijo : ancho (f, nombres[i]) + 18.0f;
        chip (g, { x, y, w, alto }, nombres[i], d == puesto, id, d, es, in, vale, px);
        x += w + 4.0f;
    }
    return x;
}

void Editor::paint (juce::Graphics& g)
{
    const double t0 = ms();
    decimalConPunto = en;
    // Qué pedazo pidieron dibujar, en la base. Cuando lo único que cambió es el visor (el cursor y las ondas, en cada cuadro de la
    // pantalla) el resto de la ventana no se toca: ni se dibuja ni se le renuevan las zonas.
    const auto recorte = g.getClipBounds().toFloat();
    const juce::Rectangle<float> pedido (recorte.getX() / k, recorte.getY() / k, recorte.getWidth() / k, recorte.getHeight() / k);
    const bool entero = chico || (pedido.getX() <= 1.0f && pedido.getY() <= 1.0f && pedido.getRight() >= baseW - 1.0f && pedido.getBottom() >= baseH - 1.0f);
    // El cielo (Escena.h). En AVANZADO se mueve la mitad: ahí se trabaja. En SENCILLO las estrellas salen de atrás del sol; en la del
    // bombo, de la letra.
    escena.avanzar (t0, movimiento * (avanzado && ! chico ? 0.5f : 1.0f), proc.hostSonando.load (std::memory_order_relaxed) || proc.demoTocando.load (std::memory_order_relaxed),
                    proc.bpmVisto.load (std::memory_order_relaxed));
    g.addTransform (juce::AffineTransform::scale (k));
    if (entero) zonas.clear();
    if (chico) escena.cielo (g, baseW, baseH, 150.0f, 232.0f);
    else escena.cielo (g, baseW, baseH, rectVisor().getCentreX(), avanzado ? rectVisor().getCentreY() : rectVisor().getY() + 74.0f);
    double tp = ms();
    auto parte = [this, &tp] (int i) { const double a = ms(); msParte[i] += (a - tp - msParte[i]) * 0.1; tp = a; };
    auto toca = [&] (int i, juce::Rectangle<float> r)   // ¿hay que dibujar este pedazo? Si es así, sus zonas viejas se van
    {
        if (! entero)
        {
            if (! g.clipRegionIntersects (r.getSmallestIntegerContainer())) return false;   // contra lo pedido de verdad (pueden ser varios pedazos sueltos)
            zonas.erase (std::remove_if (zonas.begin(), zonas.end(), [i] (const Zona& z) { return z.parte == i; }), zonas.end());
        }
        parteAhora = i;
        tp = ms();
        return true;
    };
    if (toca (0, { 0.0f, 0.0f, baseW, 56.0f })) { pintarBarra (g); parte (0); }
    if (chico) pintarEmisor (g);
    else
    {
        const float x = 10.0f, w = baseW - 20.0f, wv = w - 270.0f;
        if (toca (1, { x, 58.0f, w, 46.0f })) { pintarFrase (g, { x, 58.0f, w, 46.0f }); parte (1); }
        if (! avanzado)
        {
            // SENCILLO: a la izquierda la perilla
            // grande y el ritmo; al lado la forma, grande, con la pista atrás; abajo las 16 formas. Lo demás está en Avanzado.
            const juce::Rectangle<float> col { x, 112.0f, 236.0f, 498.0f }, vis = rectVisor(), pie { vis.getX(), 420.0f, vis.getWidth(), 190.0f };
            rectLuz = {};   // acá no hay luz de LO DISPARA
            if (toca (2, vis)) { pintarTerreno (g, vis); parte (2); }
            if (toca (3, col)) { pintarColumna (g, col); parte (3); }
            if (toca (5, pie)) { pintarAbajo (g, pie); parte (5); }
        }
        else
        {
            if (toca (2, { x, 112.0f, wv, 248.0f })) { pintarVisor (g, { x, 112.0f, wv, 248.0f }); parte (2); }
            if (toca (3, { x, 368.0f, wv, 62.0f })) { pintarBanda (g, { x, 368.0f, wv, 62.0f }); parte (3); }
            if (toca (4, { x + wv + 8.0f, 112.0f, 262.0f, 318.0f })) { pintarAvanzado (g, { x + wv + 8.0f, 112.0f, 262.0f, 318.0f }); parte (4); }
            // Los mandos de abajo son lo más caro de dibujar y casi nunca cambian; lo único que late ahí es la luz de LO DISPARA.
            // Cuando de los mandos solo pidieron ese puntito, se dibuja el puntito y nada más.
            const juce::Rectangle<float> dock { x, 438.0f, w, 172.0f };
            bool soloLuz = ! entero && ! rectLuz.isEmpty();
            if (soloLuz)
            {
                juce::RectangleList<int> resto (dock.getSmallestIntegerContainer());
                resto.subtract (rectLuz.expanded (1.5f + 1.5f / k).getSmallestIntegerContainer());
                for (const auto& q : resto)
                    if (g.clipRegionIntersects (q)) { soloLuz = false; break; }
            }
            if (soloLuz) { if (g.clipRegionIntersects (rectLuz.getSmallestIntegerContainer())) pintarLuz (g); }
            else if (toca (5, dock)) { pintarDock (g, dock); parte (5); }
        }
    }
    parteAhora = -1;
    ++cuadros;
    if (entero) msPintar += (ms() - t0 - msPintar) * 0.1;
    else { ++pedazos; msPedazo += (ms() - t0 - msPedazo) * 0.1; }
}

// ───────────── la barra: la marca, la versión, el modo, el idioma, FIX, Actualizar y el logo ─────────────
void Editor::pintarBarra (juce::Graphics& g)
{
    const float cy = 30.0f;
    g.setColour (juce::Colours::white);
    g.drawEllipse (13.0f, cy - 8.0f, 16.0f, 16.0f, 2.0f);
    g.fillEllipse (21.0f - 2.4f, cy - 2.4f, 4.8f, 4.8f);
    g.setColour (cDorado);
    g.drawEllipse (25.0f, cy - 8.0f, 16.0f, 16.0f, 2.0f);
    g.fillEllipse (33.0f - 2.4f, cy - 2.4f, 4.8f, 4.8f);

    float x = 53.0f;
    const auto fNombre = fD (chico ? 16.0f : 17.0f, true, 0.2f);
    texto (g, "SKZ", x, cy + 6.0f, fNombre, cBrasa);
    texto (g, "BINARY", x + ancho (fNombre, "SKZ "), cy + 6.0f, fNombre, cTexto);
    x += ancho (fNombre, "SKZ BINARY") + 12.0f;
    const auto ver = textoVersion (! chico);
    const auto fVer = fM (11.0f);
    const float wVer = ancho (fVer, ver);
    texto (g, ver, x, cy + 4.0f, fVer, hayNovedad() ? cDorado : cGris, IZQ, wVer + 30.0f);
    zona ({ x - 4.0f, cy - 12.0f, wVer + 8.0f, 24.0f }, Z_VERSION, 0,
          "La versión que tenés. «instalada» es la que puso el instalador; «copia de prueba», una suelta. Si está dorada, hay una nueva: tocala.",
          "The version you have. \"installed\" is the one the installer put there; \"test copy\" is a loose one. If it is golden, there is a new one: click it.");
    x += wVer + 18.0f;

    if (app)   // la app: el tema de muestra
    {
        const bool toca = proc.demoTocando.load();
        const juce::Rectangle<float> r (x, cy - 14.0f, 96.0f, 28.0f);
        g.setColour (toca ? cPanel2 : cTexto);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (toca ? cSuma : cTexto);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (toca ? cTexto : cFondo);
        if (toca) g.fillRect (r.getX() + 14.0f, cy - 4.5f, 9.0f, 9.0f);
        else { juce::Path tri; tri.addTriangle (r.getX() + 14.0f, cy - 5.5f, r.getX() + 14.0f, cy + 5.5f, r.getX() + 24.0f, cy); g.fillPath (tri); }
        texto (g, toca ? T ("PARAR", "STOP") : T ("TOCAR", "PLAY"), r.getX() + 32.0f, cy + 4.5f, fD (12.0f, true, 0.06f), toca ? cTexto : cFondo);
        zona (r, Z_TOCAR, 0, "Toca o para el tema de muestra (también con la barra espaciadora).", "Plays or stops the demo loop (also with the space bar).");
    }   // (el bajo del tema de muestra se elige abajo a la derecha: acá arriba no entra al lado de SIMPLE y AVANZADO)

    // a la derecha, de afuera hacia adentro: el logo, ACTUALIZAR, FIX, el idioma y el modo
    float xr = baseW - 10.0f - 78.0f - 10.0f;
    auto boton = [&] (const juce::String& t, int id, juce::Colour c, const char* es, const char* in, bool vale)
    {
        const auto f = fD (11.0f, true, 0.08f);
        const float w = ancho (f, t) + 20.0f;
        const juce::Rectangle<float> r (xr - w, 16.0f, w, 28.0f);
        pintar::marco (g, r, cPanel2, vale && r.contains (raton) ? cSobre : cLinea, 7.0f);
        texto (g, t, r.getCentreX(), cy + 4.0f, f, vale ? c : cApagado, CEN, w);
        zona (r, id, 0, es, in, vale);
        xr -= w + 6.0f;
    };
    juce::String act = textoActualizar;
    if (act.isEmpty()) act = hayNovedad() ? T ("HAY ", "NEW ") + busquedaSola().n.version : chico ? T ("ACT", "UPD") : T ("ACTUALIZAR", "UPDATE");
    boton (act, Z_ACT, hayNovedad() ? cDorado : cGris,
           "Busca si hay una versión nueva, firmada por BE SKILLZ, y la instala. Clic derecho: que busque sola al abrir, o no.",
           "Checks for a new version, signed by BE SKILLZ, and installs it. Right click: check by itself on opening, or not.", ! buscandoActualizacion);
    boton ("FIX", Z_FIX, cGris, "¿Algo no anda o te gustaría que tenga otra cosa? Contalo acá: se guarda con una foto de esta ventana.",
           "Something is not working, or you would like something else? Tell it here: it is saved with a picture of this window.", ! fixMandando);
    if (! chico)
        boton ("?", Z_MANUAL, cGris, "Abre el instructivo en PDF: cómo se usa, con fotos.", "Opens the PDF manual: how to use it, with pictures.", true);
    xr -= 6.0f;
    auto chipD = [&] (const juce::String& t, bool on, int id, const char* es, const char* in)
    {
        const float w = ancho (fD (11.5f, true, 0.06f), t) + 18.0f;
        chip (g, { xr - w, 16.0f, w, 28.0f }, t, on, id, 0, es, in);
        xr -= w + 4.0f;
    };
    chipD ("EN", en, Z_EN, "English", "English");
    chipD ("ES", ! en, Z_ES, "Castellano", "Spanish");
    if (! chico)
    {
        xr -= 8.0f;
        chipD (T ("AVANZADO", "ADVANCED"), avanzado, Z_AVANZADO, "Todo lo demás: dibujar la forma, los mandos del LFO, qué lo dispara, qué baja y el panel A MANO (giro de fase, corrimiento, corte y umbral del bombo).",
               "Everything else: drawing the shape, the LFO controls, the trigger, what ducks and the BY HAND panel (phase rotation, shift, crossover and kick threshold).");
        chipD (T ("SENCILLO", "SIMPLE"), ! avanzado, Z_SIMPLE, "Lo justo: cuánto baja, la forma, el ritmo y FASE AUTO. Así arranca siempre.", "Just the essentials: how much, the shape, the rate and AUTO PHASE. It always starts like this.");
    }
}

// ───────────── la frase: dice en palabras si el bombo y el bajo suman o se restan ─────────────
void Editor::pintarFrase (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float yb = r.getY() + 37.0f;
    float x = r.getX() + 6.0f;
    const auto f1 = fT (14.0f);
    const auto s1 = T ("El bombo y el bajo", "Kick and bass");
    if (estado <= 2)   // «El bombo y el bajo SUMAN»; si falta alguno, la palabra va sola
    {
        texto (g, s1, x, yb, f1, cGris);
        x += ancho (f1, s1) + 14.0f;
    }
    const auto fP = fD (34.0f, true, 0.08f);
    const auto cPal = estado == 0 ? cSuma : estado == 1 ? cResta : estado == 2 ? cPlata : estado >= 5 && fraseViva ? cSuma : cGris;
    if (escena.mov > 0.01f && (estado <= 1 || (estado >= 5 && fraseViva)))   // la palabra, prendida: su luz va hecha imagen
    {
        const float wP = ancho (fP, palabra);
        pintar::estampa (g, "luz" + palabra + juce::String::toHexString ((int) cPal.getARGB()), { x - 12.0f, yb - 40.0f, wP + 24.0f, 54.0f }, lim01 (escena.mov * (0.8f + 0.5f * escena.pulso)),
                         [&] (juce::Graphics& gi, juce::Rectangle<float>)
                         {
                             juce::GlyphArrangement ga;
                             ga.addLineOfText (fP, palabra, 12.0f, 40.0f);
                             juce::Path p;
                             ga.createPath (p);
                             for (const auto& [grosor, alfa] : { std::pair (15.0f, 0.05f), std::pair (9.0f, 0.08f), std::pair (4.5f, 0.12f) })
                             {
                                 gi.setColour (cPal.withAlpha (alfa));
                                 gi.strokePath (p, juce::PathStrokeType (grosor, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                             }
                         });
    }
    texto (g, palabra, x, yb, fP, cPal);
    x += ancho (fP, palabra) + 14.0f;
    if (dbTxt.isNotEmpty())
    {
        const auto fDb = fM (21.0f, true);
        texto (g, dbTxt, x, yb, fDb, cTexto, IZQ, 220.0f);
        x += ancho (fDb, dbTxt) + 14.0f;
    }
    float limite = r.getRight() - 6.0f;
    if (avanzado)   // lo que viene: dibujado, todavía no hace nada
    {
        const auto f = fD (10.0f, true, 0.1f);
        const float alto = 19.0f, hueco = 4.0f;
        std::vector<std::vector<int>> filas (1);
        std::vector<float> anchos;
        float todos = 0.0f;
        for (int i = 0; i < N_VIENE; ++i)
        {
            anchos.push_back (ancho (f, U (en ? VIENE[i].in : VIENE[i].es)) + 15.0f);
            todos += anchos.back() + hueco;
        }
        const float maximo = todos * 0.5f + 24.0f;   // dos renglones parejos: tres no entran arriba del panel A MANO
        float lleva = 0.0f;
        for (int i = 0; i < N_VIENE; ++i)
        {
            const float w = anchos[(size_t) i];
            if (filas.size() < 2 && lleva > 0.0f && lleva + w > maximo) { filas.emplace_back(); lleva = 0.0f; }
            filas.back().push_back (i);
            lleva += w + hueco;
        }
        const float total = (float) filas.size() * alto + (float) (filas.size() - 1) * hueco;
        float y = r.getCentreY() - total * 0.5f + 2.0f, izquierda = r.getRight();
        for (const auto& fila : filas)
        {
            float w = -hueco;
            for (int i : fila) w += anchos[(size_t) i] + hueco;
            float xx = r.getRight() - w;
            izquierda = std::min (izquierda, xx);
            for (int i : fila)
            {
                const juce::String nombre = U (en ? VIENE[i].in : VIENE[i].es);
                const juce::Rectangle<float> c (xx, y, anchos[(size_t) i], alto);
                pintar::estampa (g, "viene" + nombre, c, 1.0f, [&] (juce::Graphics& gi, juce::Rectangle<float> z)
                {
                    gi.setColour (cPanel2.withAlpha (0.35f));
                    gi.fillRoundedRectangle (z.reduced (0.5f), 6.0f);
                    gi.setColour (cLinea.withMultipliedAlpha (0.7f));
                    gi.drawRoundedRectangle (z.reduced (0.5f), 6.0f, 1.0f);
                    gi.setFont (f);
                    gi.setColour (cApagado.withAlpha (0.85f));
                    gi.drawText (nombre, z, juce::Justification::centred, false);
                });
                zona (c, Z_NADA, 0, VIENE[i].tipEs, VIENE[i].tipIn, false);
                xx += anchos[(size_t) i] + hueco;
            }
            y += alto + hueco;
        }
        limite = izquierda - 12.0f;
    }
    {   // FASE AUTO: a la vista también en Simple, al lado de la frase que dice si suman o se restan
        static const char* const tipEs = "FASE AUTO: el plugin gira solo la fase de los graves del bajo, golpe por golpe, para que sume con el bombo. Si no está seguro, no toca. Necesita escuchar el bombo (por el EMISOR o la ENTRADA LATERAL), aunque el bombeo vaya a TEMPO. Lo fino está en Avanzado.";
        static const char* const tipIn = "AUTO PHASE: the plugin rotates the phase of the bass lows by itself, hit by hit, so it adds up with the kick. If it is not sure, it leaves it alone. It needs to hear the kick (through the SENDER or the SIDECHAIN INPUT), even with the pump on TEMPO. The fine controls are in Advanced.";
        const float px = 12.0f, wA = ancho (fD (px, true, 0.06f), T ("FASE AUTO", "AUTO PHASE")) + 40.0f;
        const juce::Rectangle<float> c (limite - wA, r.getY() + 9.0f, wA, 28.0f);
        chip (g, c, T ("FASE AUTO", "AUTO PHASE"), proc.e.faseAuto, Z_AUTO, 0, tipEs, tipIn, true, px);
        if (proc.e.faseAuto)   // la lucecita: verde si en el último golpe giró; gris si no lo tocó o todavía no hubo golpes
        {
            const bool giro = hayBombo && ! ultimos.empty() && ultimos.back().autoModo >= 0 && ultimos.back().autoParte > 0.15f;
            g.setColour (giro ? cSuma : cGris.withAlpha (0.7f));
            g.fillEllipse (c.getX() + 9.0f, c.getCentreY() - 3.0f, 6.0f, 6.0f);
        }
        limite = c.getX() - 12.0f;
    }
    if (chicoTxt.isNotEmpty() && limite - x > 60.0f)
    {
        // si no entra en dos renglones (en Avanzado, con FASE AUTO y lo que viene al lado, queda angosto), va en tres y más chica
        const bool largo = ancho (fT (13.0f), chicoTxt) > 1.9f * (limite - x);
        if (largo) textoCorto (g, chicoTxt, { x, r.getY() + 2.0f, limite - x, 46.0f }, fT (11.5f), cGris, juce::Justification::centredLeft, 3);
        else textoCorto (g, chicoTxt, { x, r.getY() + 7.0f, limite - x, 36.0f }, fT (13.0f), cGris);
    }
}

// ───────────── el visor ─────────────
juce::Rectangle<float> Editor::rectVisor() const
{
    if (! avanzado) return { 254.0f, 112.0f, baseW - 264.0f, 300.0f };   // SENCILLO: al lado de la perilla, sin las herramientas de dibujar
    juce::Rectangle<float> r (10.0f, 112.0f, baseW - 20.0f - 270.0f, 248.0f);
    if (proc.e.manual) r.removeFromTop (35.0f);
    return r;
}

Editor::Geo Editor::geoVisor() const
{
    const auto r = rectVisor();
    Geo G;
    G.ox = r.getX(); G.oy = r.getY(); G.w = r.getWidth(); G.h = r.getHeight();
    G.uno = proc.e.manual;
    G.yT = G.oy + 16.0f; G.yB = G.oy + G.h - 20.0f; G.alto = G.yB - G.yT;
    if (! avanzado) { G.yB = G.oy + G.h - 24.0f; G.alto = 158.0f; G.yT = G.yB - G.alto; }   // el corte de adelante del terreno; arriba van el sol y lo que ya pasó
    G.x0 = G.ox + (G.uno ? 11.0f : 0.0f); G.an = G.w - (G.uno ? 22.0f : 0.0f);
    return G;
}

// En MANUAL: los puntos de la forma y, en cada tramo que se puede doblar, su punto chico.
std::vector<Editor::Manija> Editor::manijas (const Geo& G) const
{
    const auto& P = proc.e.puntos;
    std::vector<Manija> m;
    auto X = [&G] (float v) { return G.x0 + v * G.an; };
    auto Y = [&G] (float v) { return G.yB - v * G.alto; };
    for (int i = 0; i < (int) P.size(); ++i) m.push_back ({ i, false, X (P[(size_t) i].x), Y (P[(size_t) i].y) });
    for (int i = 0; i + 1 < (int) P.size(); ++i)
    {
        const auto& a = P[(size_t) i];
        const auto& b = P[(size_t) i + 1];
        const float dx = b.x - a.x, u = a.tipo == 's' ? 0.25f : 0.5f;
        if (a.tipo != 'e' && dx * G.an > 14.0f && std::abs (b.y - a.y) > 1.0e-6f)
            m.push_back ({ i, true, X (a.x + dx * u), Y (a.y + (b.y - a.y) * (float) skzb::tramoForma (a.tipo, (double) a.t, (double) u)) });
    }
    return m;
}

juce::Rectangle<int> Editor::pixeles (juce::Rectangle<float> r) const
{
    return juce::Rectangle<float> (r.getX() * k, r.getY() * k, r.getWidth() * k, r.getHeight() * k).getSmallestIntegerContainer();
}

// La luz de LO DISPARA: con TEMPO late con el ciclo (va con el cursor del visor); con MIDI o BOMBO se prende en cada disparo.
float Editor::valorLuz() const
{
    if (proc.e.dispara == skzb::DISPARA_TEMPO)
        return proc.hostSonando.load() ? juce::jlimit (0.0f, 1.0f, 1.0f - cursorX * 3.0f) : 0.0f;
    return (float) juce::jlimit (0.0, 1.0, 1.0 - (ms() - proc.motor.msUltimoDisparo.load()) / 180.0);
}

void Editor::pintarLuz (juce::Graphics& g)
{
    g.setColour (cPanel);
    g.fillRect (rectLuz.expanded (4.0f + 2.0f / k));   // el fondo de la caja (lo que se dibuja de verdad lo limita el pedazo pedido)
    g.setColour (cDorado.withAlpha (0.18f + 0.82f * valorLuz()));
    g.fillEllipse (rectLuz);
}

juce::Rectangle<int> Editor::pixelesDelVisor() const
{
    const auto r = rectVisor();
    return juce::Rectangle<float> (r.getX() * k, r.getY() * k, r.getWidth() * k, r.getHeight() * k).getSmallestIntegerContainer().expanded (1);
}

bool Editor::hayMovimiento() const
{
    return proc.hostSonando.load (std::memory_order_relaxed) || proc.demoTocando.load (std::memory_order_relaxed)
           || proc.motor.nivelBajo.load (std::memory_order_relaxed) > 1.0e-4f || proc.motor.nivelBombo.load (std::memory_order_relaxed) > 1.0e-4f
           || (proc.e.dispara != skzb::DISPARA_TEMPO && ms() - proc.motor.msUltimoDisparo.load (std::memory_order_relaxed) < 400.0);   // una nota suelta con el tema parado
}

// En cada cuadro de la pantalla: mientras algo se mueve en el visor, se dibuja ese pedazo (nada más que ese).
void Editor::cuadro()
{
    const double ahora = ms();
    if (tVblank > 0.0)
    {
        const double d = ahora - tVblank;
        if (d > 1.0 && d < 100.0) msVblank += (d - msVblank) * 0.05;
    }
    tVblank = ahora;
    if (! isShowing()) return;
    // En un monitor de 120 Hz o más alcanza con un cuadro de cada dos (o de cada tres): se ve igual de parejo y gasta la mitad.
    // SKZ_VISOR_HZ es para medir: el tope de cuadros por segundo del visor (0 lo apaga).
    static const double tope = entorno ("SKZ_VISOR_HZ").isNotEmpty() ? entorno ("SKZ_VISOR_HZ").getDoubleValue() : 60.0;
    if (tope <= 0.0) return;
    const int cada = juce::jmax (1, (int) (1000.0 / msVblank / tope + 0.35));
    msNominal = msVblank * (double) cada;
    if (++nVblank % cada != 0) return;
    const bool mueve = hayMovimiento();
    if (chico)   // la ventana del bombo: la letra, las ondas y el cable (el resto, con el reloj)
    {
        if (mueve || escena.viva() || ! ondasEmisor.empty()) repaint (pixeles ({ 0.0f, 100.0f, baseW, 292.0f }));
        return;
    }
    if (mueve || cursorAlfa > 0.0f || escena.viva() || ahora - buscaDesde < 3500.0)
    {
        repaint (pixelesDelVisor());
        if (! rectLuz.isEmpty()) repaint (pixeles (rectLuz.expanded (1.0f)));
    }
}

// Una vez por dibujo del visor: por dónde va el cursor (parejo: Seguidor.h) y qué columnas de las ondas ya se pueden mostrar.
// Las ondas se copian del audio a medida que el cursor pasa: así aparecen con él, y no de a un bloque de audio por vez.
void Editor::seguirVisor()
{
    auto& V = proc.motor.visor;
    const double ahora = ms();
    const double paso = tVisor < 0.0 ? 0.0 : ahora - tVisor;
    dtVisor = (float) juce::jlimit (0.0, 0.1, paso / 1000.0);
    tVisor = ahora;

    double xo = 1.0, vel = 0.0, cuando = -1.0e12, per = 10.0;
    for (int i = 0; i < 4; ++i)   // lo que anotó el audio, sin mezclar lo de un bloque con lo del siguiente
    {
        const int s0 = V.serie.load (std::memory_order_acquire);
        xo = (double) V.x.load (std::memory_order_relaxed);
        vel = (double) V.vel.load (std::memory_order_relaxed);
        per = (double) V.periodoMs.load (std::memory_order_relaxed);
        cuando = V.msX.load (std::memory_order_relaxed);
        if ((s0 & 1) == 0 && s0 == V.serie.load (std::memory_order_acquire)) break;
    }
    xo = juce::jlimit (0.0, 1.0, xo);
    const bool gira = proc.e.dispara == skzb::DISPARA_TEMPO;
    cursorX = (float) seguidor.avanzar (ahora, xo, vel, cuando, per, gira);

    // El cursor se ve mientras algo suena. Con todo parado y en silencio se va, y la ventana deja de dibujar el visor en cada cuadro.
    const bool mueve = hayMovimiento();
    if (mueve) msMovio = ahora;
    const float quiere = ahora - msMovio < 600.0 ? 1.0f : 0.0f;
    cursorAlfa += (quiere - cursorAlfa) * (1.0f - std::exp (-dtVisor / (quiere > 0.5f ? 0.03f : 0.10f)));
    if (std::abs (quiere - cursorAlfa) < 0.02f) cursorAlfa = quiere;

    if (mueve && paso > 0.0 && paso < 500.0)   // cuántos cuadros por segundo salen de verdad, y el peor
    {
        ++cuadroCuenta;
        ++cuadrosVistos;
        if (paso > 1.6 * msNominal + 2.0) ++cuadrosTarde;   // se salteó un cuadro (o más): eso es lo que se ve como un tirón
        cuadroSuma += paso;
        cuadroPeor = std::max (cuadroPeor, paso);
        if (cuadroSuma >= 1000.0)
        {
            cuadrosSeg = 1000.0 * (double) cuadroCuenta / cuadroSuma;
            cuadroPeorVisto = cuadroPeor;
            cuadroCuenta = 0;
            cuadroSuma = cuadroPeor = 0.0;
        }
    }

    const int NC = skzb::NC;
    auto copiar = [&] (int c)
    {
        const auto q = (size_t) c;
        ondas.kMin[q] = V.kMin[q].load (std::memory_order_relaxed); ondas.kMax[q] = V.kMax[q].load (std::memory_order_relaxed);
        ondas.aMin[q] = V.aMin[q].load (std::memory_order_relaxed); ondas.aMax[q] = V.aMax[q].load (std::memory_order_relaxed);
        ondas.dMin[q] = V.dMin[q].load (std::memory_order_relaxed); ondas.dMax[q] = V.dMax[q].load (std::memory_order_relaxed);
    };
    // Hasta dónde se muestra: el cursor o, si el cursor se le adelantó al audio, la última columna que el audio terminó de anotar.
    int hasta = juce::jlimit (0, NC - 1, (int) (cursorX * (float) NC));
    const int cabeza = (int) (xo * (double) NC) - 1;
    if (gira) { if ((((cabeza - hasta) % NC) + NC) % NC > NC / 2) hasta = ((cabeza % NC) + NC) % NC; }
    else hasta = juce::jlimit (0, NC - 1, std::min (hasta, cabeza));
    const bool entera = ! ondas.hay || seguidor.salto || ! seguidor.vivo || ! proc.e.manual || vel * (double) dtVisor > 0.4;
    if (entera)
    {
        for (int c = 0; c < NC; ++c) copiar (c);
        ondas.hay = true;
        ondas.hasta = hasta;
    }
    else
    {
        int n = hasta - ondas.hasta;
        if (gira) n = ((n % NC) + NC) % NC;
        if (n > 0 && (! gira || n <= NC / 2))
        {
            for (int i = 1; i <= n; ++i) copiar ((ondas.hasta + i) % NC);
            ondas.hasta = hasta;
        }
    }
    latir();
}

// las ondas: el bombo, el bajo antes (contorno) y el bajo después (lleno), de lo que el motor fue anotando columna por columna
// (la copia que lleva la ventana: seguirVisor)
void Editor::pintarOndas (juce::Graphics& g, const Geo& G)
{
    const auto& V = ondas;
    const int nx = juce::jlimit (16, (int) skzb::NC, juce::roundToInt (G.an));
    const float ym = G.yT + G.alto * 0.5f, dx = G.an / (float) nx;
    struct Col { float kl = 0, kh = 0, al = 0, ah = 0, dl = 0, dh = 0; };
    std::vector<Col> cols ((size_t) nx);
    float pico = 0.0f;
    for (int i = 0; i < nx; ++i)
    {
        const int c0 = i * skzb::NC / nx, c1 = std::max (c0 + 1, (i + 1) * skzb::NC / nx);
        auto& c = cols[(size_t) i];
        for (int j = c0; j < c1 && j < skzb::NC; ++j)
        {
            const auto q = (size_t) j;
            c.kl = std::min (c.kl, V.kMin[q]); c.kh = std::max (c.kh, V.kMax[q]);
            c.al = std::min (c.al, V.aMin[q]); c.ah = std::max (c.ah, V.aMax[q]);
            c.dl = std::min (c.dl, V.dMin[q]); c.dh = std::max (c.dh, V.dMax[q]);
        }
        pico = std::max ({ pico, -c.kl, c.kh, -c.al, c.ah });
    }
    picoVisor = std::max ({ 0.02f, pico, picoVisor * std::pow (0.86f, dtVisor) });   // se achica 14 % por segundo, dibuje a 30 o a 144
    const float amp = G.alto * 0.42f / picoVisor;
    juce::RectangleList<float> rk, rd, ra;
    rk.ensureStorageAllocated (nx); rd.ensureStorageAllocated (nx); ra.ensureStorageAllocated (nx);
    for (int i = 0; i < nx; ++i)
    {
        const auto& c = cols[(size_t) i];
        const float x = G.x0 + (float) i * dx;
        if ((c.kh - c.kl) * amp > 0.3f) rk.addWithoutMerging ({ x, ym - c.kh * amp, dx, std::max (1.0f, (c.kh - c.kl) * amp) });
        if ((c.dh - c.dl) * amp > 0.3f) rd.addWithoutMerging ({ x, ym - c.dh * amp, dx, std::max (1.0f, (c.dh - c.dl) * amp) });
        if ((i / 3) % 2 == 0 && (c.ah - c.al) * amp > 0.3f)
        {
            ra.addWithoutMerging ({ x, ym - c.ah * amp - 0.5f, dx, 1.0f });
            ra.addWithoutMerging ({ x, ym - c.al * amp - 0.5f, dx, 1.0f });
        }
    }
    g.setColour (cPlata.withAlpha (0.24f)); g.fillRectList (rk);
    g.setColour (cHielo.withAlpha (0.46f)); g.fillRectList (rd);
    g.setColour (cHielo.withAlpha (0.55f)); g.fillRectList (ra);
}

// ───────────── la regla del visor ─────────────
// Cuánto vale cada columna de la grilla, dicho como figura: «cada línea = 1/32».
juce::String Editor::textoGrilla (bool largo) const
{
    const auto& V = proc.motor.visor;
    const int num = juce::jmax (1, V.num.load (std::memory_order_relaxed)), den = juce::jmax (1, V.den.load (std::memory_order_relaxed));
    if (std::abs (proc.e.pwm) > 0.001f || (proc.e.dispara == skzb::DISPARA_TEMPO && proc.e.swing > 0.001f))   // con LARGO o con SWING las columnas no duran todas lo mismo
        return largo ? T ("las líneas no valen todas lo mismo: mirá la regla", "lines are not all worth the same: see the ruler") : T ("= varía", "= varies");
    const double Lb = skzb::negrasDeRitmo (proc.e.ritmo, num, den, proc.e.ritmoTipo);
    const auto n = skzb::valorDeNota (Lb / (double) juce::jmax (1, proc.e.grilla), (double) num * 4.0 / (double) den);
    juce::String v;
    switch (n.clase)
    {
        case 0: v = juce::String (n.den) + (n.den == 1 ? T (" compás", " bar") : T (" compases", " bars")); break;
        case 1: v = "1/" + juce::String (n.den); break;
        case 2: v = "1/" + juce::String (n.den) + "T"; break;
        case 3: v = "1/" + juce::String (n.den) + T ("P", "D"); break;
        default: v = coma (n.negras, 2) + T (" negras", " beats"); break;
    }
    return (largo ? T ("cada línea = ", "each line = ") : juce::String ("= ")) + v;
}

// Qué lugar del compás cae en cada parte del ciclo, con los números del Ableton (1 · 1.1.3 · 1.2): Regla.h. Las líneas de la
// regla son las del tema (el tiempo, el contratiempo, las semicorcheas); las de la grilla, las de dibujar. Sin fase ni largo,
// coinciden. Se rehace solo cuando cambia algo de lo que depende.
// «abajo»: la de SENCILLO, con los números debajo del corte.
void Editor::pintarRegla (juce::Graphics& g, const Geo& G, bool abajo)
{
    const auto& V = proc.motor.visor;
    auto& R = regla;
    const int num = juce::jmax (1, V.num.load (std::memory_order_relaxed)), den = juce::jmax (1, V.den.load (std::memory_order_relaxed));
    const bool aTempo = proc.e.dispara == skzb::DISPARA_TEMPO;
    const auto f = fM (9.5f);
    if (R.ritmo != proc.e.ritmo || R.tipo != proc.e.ritmoTipo || R.num != num || R.den != den || R.fase != proc.e.fase || R.swing != proc.e.swing
        || R.pwm != proc.e.pwm || R.aTempo != aTempo || R.an != G.an)
    {
        R.ritmo = proc.e.ritmo; R.tipo = proc.e.ritmoTipo; R.num = num; R.den = den;
        R.fase = proc.e.fase; R.swing = proc.e.swing; R.pwm = proc.e.pwm; R.aTempo = aTempo; R.an = G.an;
        const double Lb = skzb::negrasDeRitmo (R.ritmo, num, den, R.tipo);
        R.marcas = skzb::marcasDeRegla (Lb, num, den, (double) R.fase, (double) R.swing, (double) R.pwm, aTempo);
        R.pasoFino = (float) ((double) G.an * 0.25 / Lb);
        R.nombres.clear();
        R.anchos.clear();
        for (const auto& a : R.marcas)
        {
            juce::String s (a.compas);
            if (a.tiempo > 1 || a.semi > 1) s << "." << a.tiempo;
            if (a.semi > 1) s << "." << a.semi;
            R.nombres.add (s);
            R.anchos.push_back (ancho (f, s));
        }
        R.hasta = 0;   // hasta qué nivel entran los números sin pisarse (3: hasta las semicorcheas · 0: solo los compases)
        for (int nivel = 3; nivel >= 1; --nivel)
        {
            float xa = -1.0e9f, wa = 0.0f;
            bool entra = true;
            for (size_t i = 0; i < R.marcas.size() && entra; ++i)
            {
                const auto& a = R.marcas[i];
                if (a.nivel > nivel || a.borde) continue;
                const float x = (float) a.x * G.an;
                if (x - xa < wa + 14.0f) entra = false;
                xa = x;
                wa = R.anchos[i];
            }
            if (entra) { R.hasta = nivel; break; }
        }
        juce::StringArray dice;
        for (size_t i = 0; i < R.marcas.size(); ++i)
            if (R.marcas[i].nivel <= R.hasta || R.marcas[i].borde) dice.add (R.nombres[(int) i] + "@" + juce::String (R.marcas[i].x, 3));
        R.dice = dice.joinIntoString (" ");
    }
    static const float alfa[] { 0.40f, 0.30f, 0.20f, 0.12f };
    for (const auto& a : R.marcas)
    {
        const float x = std::round (G.x0 + (float) a.x * G.an);
        if (abajo)
        {
            if (a.nivel > R.hasta) continue;
            g.setColour (cHielo.withAlpha (a.nivel <= 1 ? 0.22f : a.nivel == 2 ? 0.16f : 0.10f));
            g.fillRect (x, G.yT, 1.0f, G.alto + 5.0f);
        }
        else if (a.nivel <= R.hasta)
        {
            g.setColour (cHielo.withAlpha (alfa[a.nivel]));
            g.fillRect (x, G.yT - 13.0f, 1.0f, G.yB - G.yT + 13.0f);
        }
        else if (a.nivel == R.hasta + 1 && R.pasoFino * (a.nivel == 3 ? 1.0f : a.nivel == 2 ? 2.0f : 4.0f) >= 6.0f)   // un nivel más fino: una rayita, sin número
        {
            g.setColour (cPlata.withAlpha (0.34f));
            g.fillRect (x, G.yT - 4.0f, 1.0f, 4.0f);
        }
    }
    float derecha = -1.0e9f;   // hasta dónde llegó el último número escrito
    const float tope = G.ox + G.w - 3.0f, yNum = abajo ? G.yB + 16.0f : G.yT - 4.0f;
    // dónde empieza el número de cada marca (el final del ciclo, y lo que no entra a la derecha, va del otro lado de su línea)
    auto dondeVa = [&] (size_t i)
    {
        const float x = std::round (G.x0 + (float) R.marcas[i].x * G.an), w = R.anchos[i];
        return R.marcas[i].borde || x + 6.0f + w > tope ? x - 5.0f - w : x + 6.0f;
    };
    const juce::String medioTiempo = T ("contratiempo", "offbeat");
    const float wPalabra = ancho (f, medioTiempo);
    for (size_t i = 0; i < R.marcas.size(); ++i)
    {
        const auto& a = R.marcas[i];
        if (a.nivel > R.hasta && ! a.borde) continue;
        const float w = R.anchos[i], xi = dondeVa (i);
        if (xi < derecha + 5.0f) continue;
        // (por «rotulo»: cada número queda hecho como imagen y estamparlo no cuesta nada; escritos en cada cuadro, el visor tardaba el doble)
        pintar::rotulo (g, R.nombres[(int) i], xi, yNum, f, a.nivel <= 1 ? cPlata : a.nivel == 2 ? cPlata.withAlpha (0.85f) : cGris, IZQ);
        derecha = xi + w;
        if (a.nivel == 2 && ! a.borde)   // el medio tiempo se dice con su nombre cuando hay lugar hasta el número que sigue
        {
            float sigue = tope;
            for (size_t j = i + 1; j < R.marcas.size(); ++j)
                if (R.marcas[j].nivel <= R.hasta || R.marcas[j].borde) { sigue = dondeVa (j); break; }
            if (derecha + 7.0f + wPalabra + 10.0f <= sigue)
            {
                pintar::rotulo (g, medioTiempo, derecha + 7.0f, yNum, f, cGris, IZQ);
                derecha += 7.0f + wPalabra;
            }
        }
    }
}

// El de AVANZADO, para dibujar la forma (el de SENCILLO es pintarTerreno, en EditorEscena.cpp).
void Editor::pintarVisor (juce::Graphics& g, juce::Rectangle<float> r)
{
    // Desde el 18/12 con el fondo de SENCILLO (oscuro y transparente: atrás se ve el cielo); antes era una caja más
    if (proc.e.manual) pintar::marco (g, r, juce::Colour (0x73050507), cLinea, 10.0f);
    else caja (g, r);
    seguirVisor();
    auto& V = proc.motor.visor;
    const auto& P = proc.e.puntos;
    const bool manual = proc.e.manual;
    if (manual)   // las herramientas del modo MANUAL
    {
        const float y = r.getY() + 5.0f, h = 24.0f;
        float x = r.getX() + 8.0f;
        const float wI = ancho (fD (11.0f, true, 0.06f), T ("IMÁN", "SNAP")) + 18.0f;
        chip (g, { x, y, wI, h }, T ("IMÁN", "SNAP"), proc.e.iman, Z_IMAN, 0, "Con el imán puesto, los puntos se pegan a la grilla. Con Alt apretado, no.",
              "With snap on, points stick to the grid. Hold Alt to move freely.", true, 11.0f);
        x += wI + 14.0f;
        titulo3 (g, T ("GRILLA", "GRID"), x, y + 16.0f);
        x += ancho (fD (10.5f, true, 0.14f), T ("GRILLA", "GRID")) + 8.0f;
        static const int gr[] { 4, 8, 16, 32 };
        x = filaDeChips (g, x, y, h, { "4", "8", "16", "32" }, proc.e.grilla, Z_GRILLA, gr,
                         "Cuántas columnas tiene la grilla. Al lado dice cuánto vale cada columna (T: tresillo, P: con puntillo). Los números de arriba del dibujo son el lugar del compás, como en el Ableton: 1 es el tiempo y 1.1.3 el contratiempo.",
                         "How many columns the grid has. Next to it, what each column is worth (T: triplet, D: dotted). The numbers above the drawing are the position in the bar, as in Ableton: 1 is the beat and 1.1.3 the offbeat.", true, 11.0f) + 8.0f;
        {   // cuánto vale cada columna
            const auto vale = textoGrilla (r.getWidth() > 900.0f);
            const auto fv = fM (10.5f);
            texto (g, vale, x, y + 16.0f, fv, cPlata, IZQ, 320.0f);
            x += ancho (fv, vale) + 14.0f;
        }
        titulo3 (g, T ("TRAMO", "SEGMENT"), x, y + 16.0f);
        x += ancho (fD (10.5f, true, 0.14f), T ("TRAMO", "SEGMENT")) + 8.0f;
        const bool hay = sel >= 0 && sel < (int) P.size() - 1;
        static const int tipos[] { 'c', 's', 'e' };
        filaDeChips (g, x, y, h, { T ("CURVA", "CURVE"), T ("ESE", "S"), T ("ESCALÓN", "STEP") }, hay ? (int) P[(size_t) sel].tipo : 0, Z_TIPO, tipos,
                     "Cómo es el tramo que sale del punto elegido. CURVA: el punto chico lo dobla. ESE: sale y llega suave. ESCALÓN: se queda quieto y salta al llegar al punto siguiente.",
                     "How the segment leaving the selected point behaves. CURVE: the small dot bends it. S: eases out and in. STEP: holds and jumps at the next point.", hay, 11.0f);
        float xr = r.getRight() - 8.0f;
        const float wL = ancho (fD (11.0f, true, 0.06f), T ("LIMPIAR", "CLEAR")) + 18.0f;
        chip (g, { xr - wL, y, wL, h }, T ("LIMPIAR", "CLEAR"), false, Z_LIMPIAR, 0, "Borra el dibujo y deja una recta.", "Clears the drawing and leaves a straight line.", true, 11.0f);
        xr -= wL + 6.0f;
        const float wD = ancho (fD (11.0f, true, 0.06f), T ("DESHACER", "UNDO")) + 18.0f;
        chip (g, { xr - wD, y, wD, h }, T ("DESHACER", "UNDO"), false, Z_DESHACER, 0, "Vuelve un paso atrás en el dibujo (Ctrl+Z).", "Steps back in the drawing (Ctrl+Z).", ! historia.empty(), 11.0f);
        g.setColour (cLinea);
        g.fillRect (r.getX() + 1.0f, r.getY() + 34.0f, r.getWidth() - 2.0f, 1.0f);
    }

    const auto G = geoVisor();
    const juce::Rectangle<float> lienzo (G.ox, G.oy, G.w, G.h);
    zona (lienzo, Z_VISOR, 0, manual ? "Doble clic: punto nuevo o borrarlo. El punto chico dobla el tramo. Clic derecho: curva, ese o escalón. Alt: sin imán." : nullptr,
          manual ? "Double click: new point or delete it. The small dot bends the segment. Right click: curve, S or step. Alt: no snap." : nullptr, manual);
    g.saveState();
    g.reduceClipRegion (lienzo.reduced (1.0f).toNearestInt());
    auto X = [&G] (float v) { return G.x0 + v * G.an; };
    auto Y = [&G] (float v) { return G.yB - v * G.alto; };
    auto triangulo = [&] (float x)
    {
        juce::Path t;
        t.addTriangle (x - 4.0f, G.yT - 8.0f, x + 4.0f, G.yT - 8.0f, x, G.yT - 1.0f);
        g.setColour (cPlata);
        g.fillPath (t);
    };
    const float pos = juce::jlimit (0.0f, 1.0f, V.pos.load()), gan = juce::jlimit (0.0f, 1.0f, V.gan.load());
    float xc = 0.0f, yc = 0.0f;

    if (! manual)
    {
        // la grilla del tiempo: compases, negras y semicorcheas
        const float negras = std::max (0.25f, V.negras.load()), compas = std::max (1.0f, V.compas.load());
        const double inicio = (double) V.pagina.load() * (double) negras;
        const float pasoN = negras > compas * 1.01f ? 1.0f : 0.25f;
        for (float t = 0.0f; t < negras - 1.0e-4f; t += pasoN)
        {
            const double abs = inicio + (double) t;
            double enCompas = std::fmod (abs, (double) compas);
            if (enCompas < 0.0) enCompas += (double) compas;
            const bool esCompas = enCompas < 1.0e-3 || (double) compas - enCompas < 1.0e-3;
            const bool esNegra = std::abs (abs - std::round (abs)) < 1.0e-3;
            const float x = std::round (G.x0 + t / negras * G.an);
            g.setColour (cPlata.withAlpha (esCompas ? 0.30f : esNegra ? 0.15f : 0.055f));
            g.fillRect (x, G.yT - 6.0f, 1.0f, G.yB - G.yT + 6.0f);
            if (esNegra)
                texto (g, juce::String ((int) std::floor (abs / (double) compas + 1.0e-6) + 1) + "." + juce::String ((int) std::floor (enCompas + 1.0e-3) % juce::jmax (1, juce::roundToInt (compas)) + 1),
                       x + 4.0f, G.oy + G.h - 6.0f, fM (10.0f), cGris, IZQ, 60.0f);
        }
        static const int dbs[] { 0, -6, -12, -24 };
        for (int d : dbs)
        {
            const float y = std::round (G.yB - std::pow (10.0f, (float) d / 20.0f) * G.alto);
            g.setColour (cPlata.withAlpha (0.07f));
            g.fillRect (G.ox, y, G.w, 1.0f);
            texto (g, d != 0 ? U ("\xe2\x88\x92") + juce::String (-d) + " dB" : juce::String ("0 dB"), G.ox + G.w - 6.0f, y + (d != 0 ? -3.0f : 11.0f), fM (9.5f), cGris.withAlpha (0.8f), DER, 80.0f);
        }
        pintarOndas (g, G);
        // La forma, como va saliendo (con cuánto baja). La línea es un trazo (probado con rectángulos: más barato no era, y quedaba
        // serruchada); el relleno de abajo sí va con rectángulos, que ahí no se nota.
        const int nx = juce::jlimit (16, (int) skzb::NC, juce::roundToInt (G.an));
        const float dxc = G.an / (float) nx;
        juce::RectangleList<float> relleno;
        relleno.ensureStorageAllocated (nx);
        juce::Path p;
        float ya = 0.0f;
        for (int i = 0; i <= nx; ++i)
        {
            const auto c = (size_t) std::min (skzb::NC - 1, i * skzb::NC / nx);
            const float x = G.x0 + (float) i * dxc, y = Y (juce::jlimit (0.0f, 1.0f, V.g[c].load (std::memory_order_relaxed)));
            if (i == 0) p.startNewSubPath (x, y);
            else
            {
                p.lineTo (x, y);
                relleno.addWithoutMerging ({ x - dxc, std::min (ya, y), dxc, G.yB - std::min (ya, y) });
            }
            ya = y;
        }
        g.setColour (cDorado.withAlpha (0.07f)); g.fillRectList (relleno);
        g.setColour (cDorado);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));
        // los golpes
        for (int c = 0; c < skzb::NC; ++c)
            if (V.golpe[(size_t) c].load (std::memory_order_relaxed)) triangulo (X ((float) c / (float) skzb::NC));
        {   // qué es cada cosa
            float x = G.ox + 12.0f;
            const float y = G.yT + 8.0f;
            const auto f = fD (11.0f, false);
            struct L { juce::Colour c; juce::String t; bool hueco; };
            const L leyenda[] { { cPlata.withAlpha (0.6f), T ("bombo", "kick"), false }, { cHielo.withAlpha (0.8f), T ("bajo después", "bass after"), false },
                                { cHielo.withAlpha (0.8f), T ("bajo antes", "bass before"), true }, { cDorado, T ("forma", "shape"), false } };
            float largo = 0.0f;   // un fondo oscuro, para que la forma y las ondas que pasan por atrás no tapen las letras
            for (const auto& l : leyenda) largo += 26.0f + ancho (f, l.t);
            g.setColour (cOscuro.withAlpha (0.78f));
            g.fillRoundedRectangle (x - 7.0f, y - 14.0f, largo + 2.0f, 22.0f, 6.0f);
            for (const auto& l : leyenda)
            {
                g.setColour (l.c);
                if (l.hueco) g.drawRect (x, y - 8.0f, 10.0f, 10.0f, 1.0f); else g.fillRect (x, y - 8.0f, 10.0f, 10.0f);
                texto (g, l.t, x + 15.0f, y + 1.0f, f, cPlata);
                x += 26.0f + ancho (f, l.t);
            }
        }
        xc = X (pos);
        yc = Y (gan);
    }
    else
    {
        // Un ciclo de la forma a lo ancho. Desde el 18/12, como SENCILLO: abajo de la línea dorada el suelo con las barras de lo que
        // suena (rojo donde baja, dorado y hielo donde pasa), arriba el cielo, y la línea con su luz. Encima, la grilla para dibujar
        // y la regla (qué lugar del compás es cada línea).
        const float luz = lim01 (escena.mov);
        skzb::Escena::mancha (g, cBrasa, G.x0 + G.an * 0.5f, G.yB + 40.0f, G.an * 0.45f, (0.10f + 0.28f * escena.pulso) * luz);   // el horizonte, que late con el bombo
        if (P.size() >= 2) pintarFrente (g, lienzo, G, 1.0f, false);
        pintarBarras (g, G, profundidad(), true);
        g.setColour (cHielo.withAlpha (0.22f));
        g.fillRect (G.x0, G.yB, G.an, 1.0f);
        const int N = proc.e.grilla;
        for (int i = 0; i <= N; ++i)
        {
            g.setColour (cHielo.withAlpha (i % (N / 4) == 0 ? 0.20f : proc.e.iman ? 0.11f : 0.06f));
            g.fillRect (std::round (X ((float) i / (float) N)), G.yT, 1.0f, G.alto);
        }
        pintarRegla (g, G);
        for (int j = 0; j <= skzb::FILAS; ++j)
        {
            g.setColour (cHielo.withAlpha (j % 4 == 0 ? 0.14f : proc.e.iman ? 0.07f : 0.035f));
            g.fillRect (G.x0, std::round (Y ((float) j / (float) skzb::FILAS)), G.an, 1.0f);
        }
        // si el golpe siguiente entra antes de que termine el ciclo, lo que queda no llega a sonar
        const float fin = proc.e.dispara == skzb::DISPARA_TEMPO ? 1.0f : juce::jlimit (0.0f, 1.0f, V.cicloFin.load());
        if (fin < 1.0f - 1.0e-4f)
        {
            g.setColour (juce::Colour (0x9e050609));
            g.fillRect (X (fin), G.yT - 8.0f, G.ox + G.w - X (fin), G.yB - G.yT + 9.0f);
            if ((1.0f - fin) * G.an > 320.0f)
                texto (g, T ("acá ya entró el golpe siguiente", "the next hit is already in here"), X (fin) + 8.0f, G.yT + 12.0f, fD (10.5f, false), cGris);
        }
        const auto oro = juce::Colour (0xffffc044);
        if (P.size() >= 2)
        {
            pintarFrente (g, lienzo, G, 1.0f, true);
            if (sel >= 0 && sel < (int) P.size() - 1)
            {
                juce::Path s;
                caminoForma (s, G, sel, sel + 1, 1.0f);
                skzb::Escena::neon (g, s, juce::Colour (0xffffe2a6), 3.4f, 1.2f * luz);
            }
        }
        triangulo (X (0.0f));
        for (const auto& m : manijas (G))
        {
            const bool el = m.i == sel;
            if (m.curva)
            {
                g.setColour (el ? juce::Colours::white : oro);
                g.fillEllipse (m.x - 3.8f, m.y - 3.8f, 7.6f, 7.6f);
                g.setColour (cOscuro);
                g.drawEllipse (m.x - 3.8f, m.y - 3.8f, 7.6f, 7.6f, 1.5f);
            }
            else   // como la marca de la perilla: con su luz; la elegida, blanca y con más luz
            {
                skzb::Escena::mancha (g, oro, m.x, m.y, el ? 26.0f : 16.0f, (el ? 0.55f : 0.28f) * (0.4f + 0.6f * luz));
                g.setColour (el ? oro : cOscuro);
                g.fillEllipse (m.x - 6.5f, m.y - 6.5f, 13.0f, 13.0f);
                g.setColour (el ? juce::Colours::white : oro);
                g.drawEllipse (m.x - 6.0f, m.y - 6.0f, 12.0f, 12.0f, 2.0f);
            }
        }
        {   // qué es cada cosa: la pista como sale (las barras, con su color), como entra (la rayita) y el bombo
            float xl = G.x0 + 10.0f;
            const float yl = G.yT + 13.0f;
            const auto fl = fD (10.5f, false);
            const juce::String t1 = T ("la pista, como sale", "the track, as it comes out"), t2 = T ("como entra", "as it comes in"), t3 = T ("bombo", "kick");
            // el bombo se nombra cuando se ve (las barras rojas): con el tema de muestra, o si le llega por el emisor o la entrada lateral
            const bool conBombo = proc.e.dispara == skzb::DISPARA_BOMBO || *std::max_element (ondas.kMax.begin(), ondas.kMax.end()) > 1.0e-3f;
            const float largo = 3.0f * 26.0f + ancho (fl, t1) + ancho (fl, t2) + (conBombo ? 26.0f + ancho (fl, t3) : 0.0f) - 26.0f + 18.0f;
            g.setColour (cOscuro.withAlpha (0.72f));
            g.fillRoundedRectangle (xl - 7.0f, yl - 14.0f, largo + 2.0f, 22.0f, 6.0f);
            const juce::Colour tres[] { cBrasa, cDorado, cHielo };
            for (int i = 0; i < 3; ++i) { g.setColour (tres[i].withAlpha (0.85f)); g.fillRect (xl + (float) i * 4.0f, yl - 8.0f + (float) (2 - i) * 2.0f, 3.0f, 10.0f - (float) (2 - i) * 2.0f); }
            texto (g, t1, xl + 17.0f, yl + 1.0f, fl, cPlata);
            xl += 30.0f + ancho (fl, t1);
            g.setColour (cHielo.withAlpha (0.8f));
            g.fillRect (xl, yl - 4.0f, 4.0f, 1.2f);
            g.fillRect (xl + 7.0f, yl - 4.0f, 4.0f, 1.2f);
            texto (g, t2, xl + 15.0f, yl + 1.0f, fl, cPlata);
            xl += 26.0f + ancho (fl, t2);
            if (conBombo)
            {
                g.setColour (cBrasa.withAlpha (0.6f));
                g.fillRect (xl, yl - 8.0f, 10.0f, 10.0f);
                texto (g, t3, xl + 15.0f, yl + 1.0f, fl, cPlata);
            }
        }
        {
            const int baja = juce::roundToInt (proc.pBaja->get());
            const juce::String arriba = T ("arriba: no baja", "top: no ducking"), abajo = T ("abajo: ", "bottom: ") + (baja > 0 ? U ("\xe2\x88\x92") + juce::String (baja) : juce::String ("0")) + " dB";
            const auto fr = fM (10.0f);
            g.setColour (cOscuro.withAlpha (0.72f));   // con fondo: las barras pasan por atrás
            g.fillRoundedRectangle (G.x0 + G.an - 12.0f - ancho (fr, arriba), G.yT + 1.0f, ancho (fr, arriba) + 10.0f, 16.0f, 5.0f);
            g.fillRoundedRectangle (G.x0 + G.an - 12.0f - ancho (fr, abajo), G.yB - 17.0f, ancho (fr, abajo) + 10.0f, 16.0f, 5.0f);
            texto (g, arriba, G.x0 + G.an - 6.0f, G.yT + 12.0f, fr, cGris, DER);
            texto (g, abajo, G.x0 + G.an - 6.0f, G.yB - 6.0f, fr, cGris, DER, 200.0f);
            const auto fa = fD (10.5f, false);
            const auto largo = T ("doble clic: punto nuevo o borrarlo · el punto chico dobla el tramo · clic derecho: curva, ese o escalón · Alt: sin imán",
                                  "double click: new point or delete it · the small dot bends the segment · right click: curve, S or step · Alt: no snap");
            const auto corto = T ("doble clic: punto nuevo o borrarlo · clic derecho: curva, ese o escalón · Alt: sin imán",
                                  "double click: new point or delete it · right click: curve, S or step · Alt: no snap");
            texto (g, ancho (fa, largo) < G.w - 24.0f ? largo : corto, G.ox + G.w * 0.5f, G.oy + G.h - 6.0f, fa, cGris, CEN, G.w - 12.0f);
        }
        const float u = juce::jlimit (0.0f, 1.0f, cursorX);
        xc = X (u);
        yc = Y ((float) juce::jlimit (0.0, 1.0, skzb::valorForma (P, (double) u)));
    }
    // el cursor: sin redondear al píxel (así avanza parejo) y solo mientras algo suena
    const float ac = manual ? cursorAlfa : 1.0f;
    if (ac > 0.01f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.6f * ac));
        g.fillRect (xc - 0.6f, yc, 1.2f, G.yB - yc);
        skzb::Escena::mancha (g, juce::Colour (0xfffff1d0), xc, yc, 22.0f, (0.45f + 0.35f * escena.mov) * ac);
        g.setColour (juce::Colours::white.withAlpha (ac));
        g.fillEllipse (xc - 5.0f, yc - 5.0f, 10.0f, 10.0f);
    }
    escena.volando (g);
    pintarBusca (g, lienzo);
    g.restoreState();
}

// ───────────── la banda de abajo del visor: los mandos del LFO (y, si lo dispara el bombo, los últimos golpes) ─────────────
void Editor::pintarBanda (juce::Graphics& g, juce::Rectangle<float> r)
{
    caja (g, r);
    const bool tempo = proc.e.dispara == skzb::DISPARA_TEMPO, bombo = proc.e.dispara == skzb::DISPARA_BOMBO;
    const float hueco = 22.0f, x0 = r.getX() + 14.0f, an = (r.getWidth() - 28.0f - 3.0f * hueco) / 4.0f, y = r.getY() + 13.0f;
    // FASE DEL LFO y SWING son del reloj del DAW: cuando lo dispara el bombo no existen, y en su lugar van los últimos golpes
    if (bombo) pintarTira (g, { x0 - 6.0f, r.getY() + 5.0f, 2.0f * an + hueco + 2.0f, r.getHeight() - 10.0f });
    else
    {
        pintarRango (g, { x0, y, an, 36.0f }, R_FASE, tempo);
        pintarRango (g, { x0 + an + hueco, y, an, 36.0f }, R_SWING, tempo);
    }
    pintarRango (g, { x0 + 2.0f * (an + hueco), y, an, 36.0f }, R_PWM);
    pintarRango (g, { x0 + 3.0f * (an + hueco), y, an, 36.0f }, R_SUAVE);
}

// ───────────── la tira: los últimos golpes (los que entren cómodos, de 4 a 12) ─────────────
void Editor::pintarTira (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto f = fD (9.0f, true, 0.1f);
    const int n = juce::jlimit (4, 12, (int) ((r.getWidth() - 68.0f) / 44.0f));   // cada casilla, de 44 para arriba: entra «−1,4» entero
    const float x0 = r.getX() + 68.0f, an = (r.getWidth() - 68.0f) / (float) n, hA = 8.0f, yD = r.getY() + hA + 3.0f, hD = r.getHeight() - hA - 3.0f - 15.0f;
    texto (g, T ("ANTES", "BEFORE"), r.getX() + 2.0f, r.getY() + 9.0f, f, cGris);
    texto (g, T ("AHORA", "NOW"), r.getX() + 2.0f, yD + hD * 0.5f + 4.0f, f, cGris);
    const bool au = proc.e.faseAuto;   // con FASE AUTO, abajo va lo que giró en cada golpe (en vez de lo que convendría girar a mano)
    texto (g, au ? T ("GIRÓ", "TURNED") : T ("CONVIENE", "BEST"), r.getX() + 2.0f, r.getBottom() - 2.0f, f, cGris);
    if (au)
        zona ({ x0, r.getY(), r.getWidth() - 68.0f, r.getHeight() }, Z_NADA, 0,
              "Los últimos golpes. Arriba, cómo sumaban el bombo y el bajo como entran; en el medio, cómo suman ahora (verde suman, rojo se restan), en dB. Abajo, cuánto giró FASE AUTO en ese golpe (un punto: no lo tocó).",
              "The last hits. Top: how kick and bass added up as they come in; middle: how they add up now (green adds, red cancels), in dB. Bottom: how much AUTO PHASE rotated on that hit (a dot: it left it alone).", false);
    else
        zona ({ x0, r.getY(), r.getWidth() - 68.0f, r.getHeight() }, Z_NADA, 0,
              "Los últimos golpes. Arriba, cómo sumaban el bombo y el bajo como entran; en el medio, cómo suman ahora (verde suman, rojo se restan), en dB. Abajo, con qué giro sumarían más (un punto: así ya está bien).",
              "The last hits. Top: how kick and bass added up as they come in; middle: how they add up now (green adds, red cancels), in dB. Bottom: the rotation that would add most (a dot: fine as it is).", false);
    const int hay = (int) ultimos.size();
    for (int i = 0; i < n; ++i)
    {
        const int j = hay - n + i;
        const float x = x0 + (float) i * an + 2.0f, a = an - 4.0f;
        const juce::Rectangle<float> celda (x, yD, a, hD);
        if (j < 0 || ! ultimos[(size_t) j].vale)
        {
            g.setColour (cPanel2.withAlpha (0.7f));
            g.fillRoundedRectangle (x, r.getY(), a, hA, 3.0f);
            g.fillRoundedRectangle (celda, 5.0f);
            if (j >= 0) texto (g, U ("\xe2\x80\x94"), x + a * 0.5f, yD + hD * 0.5f + 4.0f, fM (11.0f), cApagado, CEN, a);
            continue;
        }
        const auto& q = ultimos[(size_t) j];
        const auto d = tinte ((double) q.ahora);
        g.setColour (tinte ((double) q.antes).c);
        g.fillRoundedRectangle (x, r.getY(), a, hA, 3.0f);
        g.setColour (d.c);
        g.fillRoundedRectangle (celda, 5.0f);
        const bool ultimo = j == hay - 1;
        if (ultimo)
        {
            g.setColour (juce::Colours::white.withAlpha (0.55f + 0.45f * pulso));
            g.drawRoundedRectangle (celda.expanded (0.5f), 5.0f, 1.5f);
        }
        texto (g, (q.ahora >= 0.0f ? juce::String ("+") : U ("\xe2\x88\x92")) + coma ((double) q.ahora, 1), x + a * 0.5f, yD + hD * 0.5f + 4.0f, fM (11.0f, true),
               d.claro ? juce::Colour (0xff06080c) : cTexto, CEN, a);
        const juce::String renglon = au ? (q.autoModo >= 0 && q.autoParte > 0.15f ? fgr ((double) q.autoGrados) : U ("\xc2\xb7"))
                                       : (q.mejor - q.ahora >= skzb::MIN_GANA ? fgr ((double) q.conviene) : U ("\xc2\xb7"));
        texto (g, renglon, x + a * 0.5f, r.getBottom() - 2.0f, fM (10.0f), ultimo ? cTexto : cGris, CEN, a);
    }
}

// ───────────── la perilla y la aguja ─────────────
void Editor::pintarPerilla (juce::Graphics& g, juce::Rectangle<float> r)
{
    // «e»: cuánto más grande que la de Avanzado (132 de lado). En SENCILLO va bien grande y todo crece parejo: el arco, el número, el nombre.
    const float e = std::min (r.getWidth(), r.getHeight()) / 132.0f;
    const float cx = r.getCentreX(), cy = r.getCentreY(), R = std::min (r.getWidth(), r.getHeight()) * 0.5f - 7.0f * e, gr = 5.0f * e;
    const float baja = juce::jlimit (0.0f, 1.0f, proc.pBaja->get() / skzb::PISO_DB);
    const float a0 = 0.75f * PI, a1 = a0 + 1.5f * PI * baja;
    const float luzArco = movimiento > 0.01f ? 1.0f : 0.0f;
    auto arcos = [&] (juce::Graphics& gi, float x, float y)
    {
        juce::Path fondo;
        arco (fondo, x, y, R, a0, a0 + 1.5f * PI);
        gi.setColour (cPlata.withAlpha (0.12f));
        gi.strokePath (fondo, juce::PathStrokeType (gr, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (baja > 0.004f)
        {
            juce::Path p;
            arco (p, x, y, R, a0, a1);
            for (const auto& [mas, alfa] : { std::pair (13.0f, 0.10f), std::pair (6.0f, 0.18f) })   // su luz
            {
                gi.setColour (cDorado.withAlpha (alfa * luzArco));
                gi.strokePath (p, juce::PathStrokeType (gr + mas * e, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            gi.setColour (cDorado);
            gi.strokePath (p, juce::PathStrokeType (gr, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };
    // los dos arcos gruesos se calculan en el procesador: mientras la perilla está quieta van de una imagen guardada
    const int clave = juce::roundToInt (baja * 3600.0f);
    if (clave == perillaAntes)
        pintar::estampa (g, "arcos" + juce::String (clave) + (luzArco > 0.0f ? "l" : ""), r.expanded (4.0f), 1.0f, [&] (juce::Graphics& gi, juce::Rectangle<float> z) { arcos (gi, z.getCentreX(), z.getCentreY()); });
    else arcos (g, cx, cy);
    perillaAntes = clave;
    const float rc = R - gr - 5.0f * e;
    pintar::estampa (g, "perilla", { cx - rc - 1.0f, cy - rc - 1.0f, 2.0f * rc + 2.0f, 2.0f * rc + 2.0f }, 1.0f, [rc] (juce::Graphics& gi, juce::Rectangle<float> z)
    {
        const float x = z.getCentreX(), y = z.getCentreY();
        gi.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1f2a), x, y - rc * 0.4f, cOscuro, x, y + rc, true));
        gi.fillEllipse (x - rc, y - rc, 2.0f * rc, 2.0f * rc);
        gi.setColour (cLinea);
        gi.drawEllipse (x - rc, y - rc, 2.0f * rc, 2.0f * rc, 1.0f);
    });
    {   // la marca va sobre el arco, en las dos (adentro quedaba pegada al «dB» y parecía un signo menos; en la chica, hasta el 18/12)
        const float px = cx + std::cos (a1) * R, py = cy + std::sin (a1) * R, rp = gr * 0.95f;
        g.setColour (cOscuro);
        g.fillEllipse (px - rp - 2.5f, py - rp - 2.5f, 2.0f * rp + 5.0f, 2.0f * rp + 5.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (px - rp, py - rp, 2.0f * rp, 2.0f * rp);
    }
    const int d = juce::roundToInt (proc.pBaja->get());
    const juce::String num = d > 0 ? U ("\xe2\x88\x92") + juce::String (d) : juce::String ("0");
    const auto fN = fM (25.0f * e, true), fU = fM (11.0f * e);
    const float wN = ancho (fN, num), wU = ancho (fU, " dB");
    texto (g, num, cx - (wN + wU) * 0.5f, cy + 5.0f * e, fN, cTexto, IZQ, wN + 10.0f * e);
    texto (g, " dB", cx - (wN + wU) * 0.5f + wN, cy + 5.0f * e, fU, cGris);
    texto (g, T ("CUÁNTO BAJA", "HOW MUCH"), cx, cy + 22.0f * e, fD (9.5f * e, true, 0.12f), cGris, CEN);
    zona (r, Z_PERILLA, 0, "Cuánto baja el sonido con cada golpe. Arrastrá para arriba o para abajo (con Mayús, fino), o usá la rueda. Doble clic: −30 dB.",
          "How much the sound ducks on each hit. Drag up or down (Shift for fine), or use the wheel. Double click: −30 dB.");
}

void Editor::pintarAguja (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float cx = r.getCentreX(), cy = r.getBottom() - 6.0f, R = std::min (r.getWidth() * 0.5f - 24.0f, r.getHeight() - 24.0f);   // con lugar para los números de las puntas
    auto ang = [] (float v) { return PI * (1.0f + (v >= 0.0f ? 0.5f + 0.5f * std::min (1.0f, v / 3.0f) : 0.5f - 0.5f * std::min (1.0f, -v / 9.0f))); };
    pintar::estampa (g, "aguja", r, 1.0f, [&] (juce::Graphics& gi, juce::Rectangle<float> z)
    {
        const float x = z.getCentreX(), y = z.getBottom() - 6.0f;
        juce::Path rojo, verde;
        arco (rojo, x, y, R, PI, 1.49f * PI);
        arco (verde, x, y, R, 1.51f * PI, 2.0f * PI);
        gi.setColour (cResta.withAlpha (0.5f)); gi.strokePath (rojo, juce::PathStrokeType (5.0f));
        gi.setColour (cSuma.withAlpha (0.5f)); gi.strokePath (verde, juce::PathStrokeType (5.0f));
        static const int marcas[] { -9, -6, -3, 0, 1, 2, 3 };
        for (int v : marcas)
        {
            const float a = ang ((float) v), c = std::cos (a), s = std::sin (a);
            gi.setColour (cGris);
            gi.drawLine (x + c * (R - 7.0f), y + s * (R - 7.0f), x + c * (R + 4.0f), y + s * (R + 4.0f), 1.0f);
            gi.setFont (fM (9.5f));
            gi.drawText ((v > 0 ? juce::String ("+") : v < 0 ? U ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (v)),
                         juce::Rectangle<float> (x + c * (R + 11.0f) - 12.0f, y + s * (R + 11.0f) - 8.0f, 24.0f, 14.0f), juce::Justification::centred, false);
        }
    });
    const bool hay = estado <= 2;
    auto aguja = [&] (float v, juce::Colour c, float grosor, bool rayada)
    {
        const float a = ang (v);
        const juce::Line<float> l (cx, cy, cx + std::cos (a) * (R - 10.0f), cy + std::sin (a) * (R - 10.0f));
        g.setColour (c);
        if (rayada) { const float raya[] { 3.0f, 3.0f }; g.drawDashedLine (l, raya, 2, grosor); }
        else g.drawLine (l, grosor);
    };
    if (hay) aguja (animAntes, cPlata.withAlpha (0.55f), 1.5f, true);
    aguja (hay ? animAhora : 0.0f, hay ? colorEstado ((double) animAhora) : cApagado, 3.0f, false);
    g.setColour (cPlata);
    g.fillEllipse (cx - 4.0f, cy - 4.0f, 8.0f, 8.0f);
    zona (r, Z_NADA, 0, "La aguja: a la derecha (verde) el bombo y el bajo suman en los graves; a la izquierda (rojo) se restan. La rayita gris es cómo venían antes de girar o correr.",
          "The needle: right (green) kick and bass add up in the lows; left (red) they cancel. The grey dashed one is how they were before rotating or shifting.", false);
}

// ───────────── los rangos del panel A MANO ─────────────
void Editor::limitesRango (int cual, float& mn, float& mx, float& paso, float& fabrica)
{
    switch (cual)
    {
        case R_GIRO: mn = -180.0f; mx = 180.0f; paso = 1.0f; fabrica = 0.0f; break;
        case R_CORRER: mn = -skzb::CORRER_MAX; mx = skzb::CORRER_MAX; paso = 0.1f; fabrica = 0.0f; break;
        case R_CORTE: mn = 60.0f; mx = 300.0f; paso = 5.0f; fabrica = 150.0f; break;
        case R_UMBRAL: mn = 5.0f; mx = 90.0f; paso = 1.0f; fabrica = 25.0f; break;
        case R_PWM: mn = -100.0f; mx = 100.0f; paso = 1.0f; fabrica = 0.0f; break;
        case R_CUANTO: mn = 0.0f; mx = 100.0f; paso = 1.0f; fabrica = 100.0f; break;
        case R_MOVER: mn = 0.0f; mx = 100.0f; paso = 1.0f; fabrica = 70.0f; break;
        default: mn = 0.0f; mx = 100.0f; paso = 1.0f; fabrica = 0.0f; break;   // FASE DEL LFO, SWING y SUAVE: de 0 a 100 %
    }
}

float Editor::valorRango (int cual) const
{
    switch (cual)
    {
        case R_GIRO: return proc.pGiro->get();
        case R_CORRER: return proc.pCorrer->get();
        case R_CORTE: return proc.e.corte;
        case R_UMBRAL: return proc.e.umbral * 100.0f;
        case R_FASE: return proc.e.fase * 100.0f;
        case R_SWING: return proc.e.swing * 100.0f;
        case R_PWM: return proc.e.pwm * 100.0f;
        case R_CUANTO: return proc.e.faseCuanto * 100.0f;
        case R_MOVER: return movimiento * 100.0f;
        default: return proc.e.suave * 100.0f;
    }
}

juce::String Editor::textoRango (int cual) const
{
    const float v = valorRango (cual);
    switch (cual)
    {
        case R_GIRO: return fgr ((double) v);
        case R_CORRER: return (std::abs (v) < 0.05f ? juce::String() : signo ((double) v)) + coma ((double) v, 1) + " ms";
        case R_CORTE: return juce::String (juce::roundToInt (v)) + " Hz";
        case R_PWM: return (std::abs (v) < 0.5f ? juce::String() : signo ((double) v)) + juce::String (juce::roundToInt (std::abs (v))) + " %";
        case R_SUAVE: return juce::String (juce::roundToInt (2000.0 * (skzb::SUAVE_MIN + (double) v / 100.0 * (skzb::SUAVE_MAX - skzb::SUAVE_MIN)))) + " ms";   // la ventana entera
        case R_MOVER: return v < 0.5f ? T ("quieto", "still") : juce::String (juce::roundToInt (v)) + " %";
        default: return juce::String (juce::roundToInt (v)) + " %";
    }
}

void Editor::pintarRango (juce::Graphics& g, juce::Rectangle<float> r, int cual, bool vale)
{
    static const char* const nombres[N_RANGOS][2] { { "GIRO", "ROTATE" }, { "CORRER EL BAJO", "SHIFT THE BASS" }, { "CORTE", "CROSSOVER" }, { "UMBRAL DEL BOMBO", "KICK THRESHOLD" },
                                                    { "FASE DEL LFO", "LFO PHASE" }, { "SWING", "SWING" }, { "LARGO", "LENGTH" }, { "SUAVE", "SMOOTH" },
                                                    { "CUÁNTO GIRA", "HOW MUCH" }, { "MOVIMIENTO DEL DIBUJO", "DRAWING MOTION" } };
    static const char* const tips[N_RANGOS][2] {
        { "Gira la fase de los graves del bajo. Si el bombo y el bajo se restan, movelo hasta que la aguja pase al verde. Con Mayús, fino. Doble clic: 0°.",
          "Rotates the phase of the bass lows. If kick and bass cancel, move it until the needle goes green. Shift for fine. Double click: 0°." },
        { "Corre el bajo unos milisegundos: negativo lo adelanta, positivo lo atrasa. Con LO DISPARA en TEMPO solo se puede atrasar (ahí el plugin no demora nada). Doble clic: 0.",
          "Shifts the bass a few milliseconds: negative moves it earlier, positive later. With TRIGGER set to TEMPO it can only go later (the plugin adds no delay there). Double click: 0." },
        { "Hasta dónde son «graves»: debajo de esta frecuencia gira la fase y, con BAJA en GRAVES, baja el bombeo. Doble clic: 150 Hz.",
          "Where the lows end: below this frequency the phase rotates and, with DUCK set to LOWS, the pump ducks. Double click: 150 Hz." },
        { "Qué tan fuerte tiene que ser un golpe para contarlo como bombo, contra el más fuerte que vio. Si se le escapan golpes, bajalo; si cuenta de más, subilo.",
          "How loud a hit must be to count as a kick, against the loudest it has seen. If it misses hits, lower it; if it counts too many, raise it." },
        { "Dónde arranca la forma dentro del ciclo: en 50 % arranca a mitad de camino (un bombeo a contratiempo). Solo con LO DISPARA en TEMPO. Doble clic: 0.",
          "Where the shape starts within the cycle: at 50 % it starts halfway (an offbeat pump). Only with TRIGGER set to TEMPO. Double click: 0." },
        { "Atrasa un ciclo de cada dos, para que el bombeo tenga swing (se nota con el RITMO en 1/8 o 1/16). Solo con LO DISPARA en TEMPO. Doble clic: 0.",
          "Delays every other cycle so the pump swings (you hear it with RATE at 1/8 or 1/16). Only with TRIGGER set to TEMPO. Double click: 0." },
        { "Estira o aprieta la primera mitad de la forma sin redibujarla: para la derecha la bajada dura más; para la izquierda, menos. Es el PWM de un LFO. Doble clic: 0.",
          "Stretches or squeezes the first half of the shape without redrawing it: to the right the duck lasts longer; to the left, shorter. It is an LFO's PWM. Double click: 0." },
        { "Redondea la forma: los saltos y las esquinas pasan a ser rampas, de 3 a 60 ms. Doble clic: lo mínimo.",
          "Rounds the shape: jumps and corners become ramps, from 3 to 60 ms. Double click: the minimum." },
        { "Cuánto del giro que eligió FASE AUTO se aplica: 100 % es todo; 0 % deja el bajo como entra. Doble clic: 100 %.",
          "How much of the rotation AUTO PHASE chose is applied: 100 % is all of it; 0 % leaves the bass as it comes in. Double click: 100 %." },
        { "Cuánto se mueven el cielo, el terreno y las chispas. No cambia el sonido. En 0 queda todo quieto y gasta menos. En SENCILLO también está en el clic derecho sobre el dibujo. Doble clic: 70 %.",
          "How much the sky, the terrain and the sparks move. It does not change the sound. At 0 everything stays still and it uses less power. In SIMPLE it is also on right click over the drawing. Double click: 70 %." } };
    float mn, mx, paso, fabrica;
    limitesRango (cual, mn, mx, paso, fabrica);
    const float v = juce::jlimit (mn, mx, valorRango (cual));
    texto (g, U (nombres[cual][en ? 1 : 0]), r.getX(), r.getY() + 11.0f, fD (10.5f, true, 0.1f), vale ? cGris : cApagado.withAlpha (0.7f));
    texto (g, textoRango (cual), r.getRight(), r.getY() + 11.0f, fM (11.5f), vale ? cTexto : cApagado, DER, 110.0f);
    const juce::Rectangle<float> pista (r.getX() + 6.0f, r.getY() + 16.0f, r.getWidth() - 12.0f, 20.0f);
    const float ym = pista.getCentreY(), u = (v - mn) / (mx - mn), xv = pista.getX() + u * pista.getWidth();
    // Desde el 18/12 como el arco de la perilla: la pista gruesa, lo lleno en dorado con su luz y la marca blanca con borde oscuro
    g.setColour (cPlata.withAlpha (vale ? 0.12f : 0.06f));
    g.fillRoundedRectangle (pista.getX(), ym - 2.5f, pista.getWidth(), 5.0f, 2.5f);
    const float xz = mn < 0.0f ? pista.getCentreX() : pista.getX();   // los que van para los dos lados se llenan desde el medio
    if (std::abs (xv - xz) > 0.5f)
    {
        const juce::Rectangle<float> lleno (std::min (xz, xv), ym - 2.5f, std::abs (xv - xz), 5.0f);
        if (vale && movimiento > 0.01f) { g.setColour (cDorado.withAlpha (0.16f)); g.fillRoundedRectangle (lleno.expanded (3.0f), 5.5f); }
        g.setColour (vale ? cDorado : cApagado.withAlpha (0.45f));
        g.fillRoundedRectangle (lleno, 2.5f);
    }
    if (mn < 0.0f) { g.setColour (cGris.withAlpha (0.6f)); g.fillRect (pista.getCentreX() - 0.5f, ym - 6.0f, 1.0f, 12.0f); }
    const bool vivo = vale && ((agarre == Z_RANGO && agarreDato == cual) || pista.expanded (6.0f, 0.0f).contains (raton));
    if (vivo) skzb::Escena::mancha (g, cDorado, xv, ym, 20.0f, 0.55f);
    g.setColour (cOscuro);
    g.fillEllipse (xv - 8.0f, ym - 8.0f, 16.0f, 16.0f);
    g.setColour (! vale ? cApagado : vivo ? juce::Colours::white : cTexto);
    g.fillEllipse (xv - 5.5f, ym - 5.5f, 11.0f, 11.0f);
    zona (pista.expanded (6.0f, 0.0f), Z_RANGO, cual, tips[cual][0], tips[cual][1], vale);
}

void Editor::pintarAvanzado (juce::Graphics& g, juce::Rectangle<float> r)
{
    caja (g, r);
    const float x = r.getX() + 10.0f, w = r.getWidth() - 20.0f;
    float y = r.getY() + 10.0f;
    texto (g, T ("A MANO", "BY HAND"), x, y + 11.0f, fD (12.0f, true, 0.2f), cTexto);
    y += 22.0f;
    // con FASE AUTO el giro lo elige el plugin: en su lugar va cuánto de ese giro se aplica
    const bool au = proc.e.faseAuto;
    for (int i = 0; i < N_A_MANO; ++i) { pintarRango (g, { x, y, w, 36.0f }, i == R_GIRO && au ? (int) R_CUANTO : i); y += 45.0f; }
    y += 2.0f;
    g.setColour (cLinea);
    g.fillRect (x, r.getY() + 271.0f, w, 1.0f);
    pintarRango (g, { x, r.getY() + 277.0f, w, 36.0f }, R_MOVER);
    if (au)
    {
        // la llave: ver venir el golpe (40 ms que el DAW compensa) o no demorar nada
        static const char* const tipPEs = "PRECISIÓN (de fábrica): la pista se demora 40 ms para ver venir cada golpe y girar justo antes. El DAW lo compensa solo: no se corre nada.";
        static const char* const tipPIn = "PRECISION (factory): the track is delayed 40 ms so it sees each hit coming and rotates right before it. The DAW compensates it: nothing shifts.";
        static const char* const tipCEs = "CERO LATENCIA: FASE AUTO no agrega demora y gira apenas oye el golpe (el primer instante sale sin girar). Cero de verdad solo con el bombo por la ENTRADA LATERAL y LO DISPARA en TEMPO; con el EMISOR queda su retardo.";
        static const char* const tipCIn = "ZERO LATENCY: AUTO PHASE adds no delay and rotates as soon as it hears the hit (the very first instant goes out unrotated). True zero only with the kick on the SIDECHAIN INPUT and TRIGGER on TEMPO; with the SENDER its own delay remains.";
        const float wc = (w - 4.0f) * 0.5f;
        chip (g, { x, y, wc, 24.0f }, T ("PRECISIÓN", "PRECISION"), proc.e.faseModo == 1, Z_AUTO_MODO, 1, tipPEs, tipPIn, true, 10.5f);
        chip (g, { x + wc + 4.0f, y, wc, 24.0f }, T ("CERO LATENCIA", "ZERO LATENCY"), proc.e.faseModo == 0, Z_AUTO_MODO, 0, tipCEs, tipCIn, true, 10.5f);
        const double fs = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 48000.0;
        const int msLat = juce::roundToInt (1000.0 * (double) proc.getLatencySamples() / fs);
        juce::String dice = proc.e.faseModo == 1 ? T ("Ve venir cada golpe y gira justo antes.", "It sees each hit coming and rotates right before it.")
                                                 : T ("Gira apenas oye el golpe: el primer instante se le escapa.", "It rotates as soon as it hears the hit: it misses the first instant.");
        if (! app) dice << " " << (msLat > 0 ? T ("El DAW compensa ", "The DAW compensates ") + juce::String (msLat) + " ms." : T ("No le agrega demora a la pista.", "It adds no delay to the track."));
        textoCorto (g, dice, { x, y + 25.0f, w, 30.0f }, fT (11.0f), cGris);
        return;
    }
    // con qué giro sumarían más (se mide en cada golpe; el plugin no lo mueve solo: para eso está FASE AUTO)
    if (haySugerencia && sugerenciaFirme)
    {
        const float wU = ancho (fD (11.0f, true, 0.06f), T ("USAR", "USE")) + 18.0f;
        textoCorto (g, T ("Con el giro en ", "With rotation at ") + fgr ((double) sugGiro) + T (" sumarían ", " they would add ") + fdb ((double) sugGana).replace ("+", "") + T (" más.", " more."),
                    { x, y, w - wU - 6.0f, 34.0f }, fT (11.5f), cPlata);
        chip (g, { x + w - wU, y + 5.0f, wU, 24.0f }, T ("USAR", "USE"), false, Z_USAR, 0, "Pone el GIRO en ese valor. Es a mano: si el bajo cambia de nota, puede dejar de servir.",
              "Sets ROTATE to that value. It is by hand: if the bass changes note, it may stop helping.", true, 11.0f);
    }
    else
        textoCorto (g, haySugerencia ? T ("Cada golpe pide un giro distinto: prendé FASE AUTO, que gira golpe por golpe.", "Each hit wants a different rotation: turn on AUTO PHASE, which rotates hit by hit.")
                                     : estado <= 2 ? T ("Así como está, girar no suma más.", "As it is, rotating adds nothing more.")
                                                   : T ("Cuando haya golpes, acá dice con qué giro sumarían más.", "Once there are hits, this says which rotation would add most."),
                    { x, y, w, 34.0f }, fT (11.5f), cGris);
}

// ───────────── los mandos de abajo ─────────────
void Editor::pintarDock (juce::Graphics& g, juce::Rectangle<float> r)
{
    // Tres cajas (la perilla, las formas y el ritmo con qué lo dispara) y una cuarta solo cuando hace falta: la del bombo, si lo
    // dispara el bombo, o en la app la del bajo de muestra. Sin la cuarta, las formas se quedan con el lugar.
    const float y = r.getY(), h = r.getHeight();
    const bool conBombo = ! app && (proc.e.dispara == skzb::DISPARA_BOMBO || proc.e.faseAuto);   // FASE AUTO necesita el bombo aunque el bombeo vaya a TEMPO
    const float w4 = app ? 176.0f : conBombo ? 222.0f : 0.0f, w3 = w4 > 0.0f ? 250.0f : 300.0f;
    const float w2 = r.getWidth() - 154.0f - 8.0f - w3 - 8.0f - (w4 > 0.0f ? w4 + 8.0f : 0.0f);
    const juce::Rectangle<float> c1 (r.getX(), y, 154.0f, h), c2 (c1.getRight() + 8.0f, y, w2, h), c3 (c2.getRight() + 8.0f, y, w3, h), c4 (c3.getRight() + 8.0f, y, w4, h);

    double tq = ms();
    auto pedazo = [this, &tq] (int i) { const double a = ms(); msDock[i] += (a - tq - msDock[i]) * 0.1; tq = a; };
    caja (g, c1);
    pintarPerilla (g, juce::Rectangle<float> (132.0f, 132.0f).withCentre (c1.getCentre()));
    pedazo (0);

    pintarFormas (g, c2, 55.0f, true);
    pedazo (1);

    caja (g, c3);
    {
        const float x = c3.getX() + 10.0f, w = c3.getWidth() - 20.0f, y0 = c3.getY() + 9.0f;
        titulo3 (g, T ("RITMO", "RATE"), x, y0 + 16.0f);
        {   // tresillo y puntillo: valen para cualquier ritmo
            static const char* const tipEs = "TRESILLO: el ciclo dura dos tercios (tres donde entraban dos). PUNTILLO: dura una vez y media. Otro clic lo saca.";
            static const char* const tipIn = "TRIPLET: the cycle lasts two thirds (three where two fitted). DOTTED: it lasts one and a half. Click again to turn it off.";
            const auto fB = fD (10.0f, true, 0.06f);
            const float wP = ancho (fB, T ("PUNTILLO", "DOTTED")) + 12.0f, wT = ancho (fB, T ("TRESILLO", "TRIPLET")) + 12.0f, xP = x + w - wP, xT = xP - 4.0f - wT;
            chip (g, { xT, y0 + 1.0f, wT, 22.0f }, T ("TRESILLO", "TRIPLET"), proc.e.ritmoTipo == 1, Z_TIPO_RITMO, 1, tipEs, tipIn, true, 10.0f);
            chip (g, { xP, y0 + 1.0f, wP, 22.0f }, T ("PUNTILLO", "DOTTED"), proc.e.ritmoTipo == 2, Z_TIPO_RITMO, 2, tipEs, tipIn, true, 10.0f);
        }
        static const int orden[] { 7, 0, 1, 2, 6, 3, 4, 5 };   // de más corto a más largo (los números son los de siempre: van en los proyectos)
        static const char* const tipREs = "Cuánto dura la forma: de una fusa (1/32) a cuatro compases. Con el bombo en negras va 1/4.";
        static const char* const tipRIn = "How long the shape lasts: from a thirty-second note to four bars. With a four-on-the-floor kick use 1/4.";
        const float cw = (w - 12.0f) / 4.0f;
        filaDeChips (g, x, y0 + 28.0f, 26.0f, { "1/32", "1/16", "1/8", "1/4" }, proc.e.ritmo, Z_RITMO, orden, tipREs, tipRIn, true, 11.5f, cw);
        filaDeChips (g, x, y0 + 58.0f, 26.0f, { "1/2", T ("1 c", "1 bar"), T ("2 c", "2 bars"), T ("4 c", "4 bars") }, proc.e.ritmo, Z_RITMO, orden + 4, tipREs, tipRIn, true, 11.5f, cw);
        titulo3 (g, T ("LO DISPARA", "TRIGGER"), x, y0 + 106.0f);
        static const int quien[] { skzb::DISPARA_TEMPO, skzb::DISPARA_MIDI, skzb::DISPARA_BOMBO };
        const float xf = filaDeChips (g, x, y0 + 113.0f, 28.0f, { "TEMPO", "MIDI", T ("BOMBO", "KICK") }, proc.e.dispara, Z_DISPARA, quien,
                                      "TEMPO (de fábrica): bombea solo, al tempo del DAW, sin bombo y sin demora. MIDI: cada nota que le mandes a este plugin. BOMBO: cada golpe de tu bombo (aparece el panel para decirle por dónde llega).",
                                      "TEMPO (factory): pumps by itself at the DAW tempo, no kick and no delay. MIDI: each note you send to this plugin. KICK: each hit of your kick (a panel appears to tell it where the kick comes from).",
                                      true, 11.5f, (w - 8.0f - 20.0f) / 3.0f);
        // la luz: se prende cada vez que algo lo dispara (se vuelve a dibujar sola, en cada cuadro de la pantalla: pintarLuz)
        rectLuz = { xf + 4.0f, y0 + 113.0f + 9.0f, 10.0f, 10.0f };
        g.setColour (cDorado.withAlpha (0.18f + 0.82f * valorLuz()));
        g.fillEllipse (rectLuz);
    }
    pedazo (2);
    if (w4 <= 0.0f) return;

    pintarCuarta (g, c4);
    pedazo (3);
}

// ───────────── las 16 formas (en Sencillo y en Avanzado) ─────────────
// Dos filas de ocho: un clic y queda puesta. «hf» es el alto de cada botón (en Sencillo son más grandes). En Avanzado, arriba a la
// derecha va BAJA (TODO / GRAVES).
void Editor::pintarFormas (juce::Graphics& g, juce::Rectangle<float> c2, float hf, bool conBaja)
{
    caja (g, c2);
    const float x = c2.getX() + 10.0f, w = c2.getWidth() - 20.0f, y0 = c2.getY() + 9.0f;
    const auto& F = skzb::formasDeFabrica();
    titulo3 (g, T ("FORMA", "SHAPE"), x, y0 + 16.0f);
    // cuál está puesta: una de las 16 o, si la retocaron en el visor, la propia
    texto (g, proc.e.propia ? T ("dibujada por vos", "drawn by you") : U (en ? F[(size_t) proc.e.forma].en : F[(size_t) proc.e.forma].es),
           x + ancho (fD (10.5f, true, 0.14f), T ("FORMA", "SHAPE")) + 12.0f, y0 + 16.0f, fT (11.5f), cChipOn, IZQ, 160.0f);
    if (conBaja)
    {   // qué baja el bombeo: el sonido entero (un sidechain común, de fábrica) o solo sus graves. En la 0.1.0 venía en SOLO GRAVES
        // y un bajo con armónicos casi no bombeaba.
        static const char* const tipEs = "Qué baja el bombeo. TODO: el sonido entero, como un sidechain común. GRAVES: solo lo que está debajo del CORTE (150 Hz; se mueve en el panel A MANO) y lo de arriba sigue sonando.";
        static const char* const tipIn = "What the pump ducks. ALL: the whole sound, like a regular sidechain. LOWS: only what is below the CROSSOVER (150 Hz; change it in the BY HAND panel) and the rest keeps sounding.";
        const auto fB = fD (11.0f, true, 0.06f);
        const float wT = ancho (fB, T ("TODO", "ALL")) + 10.0f, wG = ancho (fB, T ("GRAVES", "LOWS")) + 10.0f, xG = x + w - wG, xT = xG - 4.0f - wT;
        texto (g, T ("BAJA", "DUCK"), xT - 6.0f, y0 + 16.0f, fD (10.5f, true, 0.14f), cGris, DER, 70.0f);
        chip (g, { xT, y0, wT, 24.0f }, T ("TODO", "ALL"), proc.e.todo, Z_TODO, 1, tipEs, tipIn, true, 11.0f);
        chip (g, { xG, y0, wG, 24.0f }, T ("GRAVES", "LOWS"), ! proc.e.todo, Z_TODO, 0, tipEs, tipIn, true, 11.0f);
    }
    const bool grande = hf > 60.0f;
    const float bw = (w - 28.0f) / 8.0f, yf = y0 + 31.0f, wi = std::min (grande ? 78.0f : 56.0f, bw - 8.0f), hc = hf - 27.0f;
    for (int i = 0; i < skzb::N_FORMAS; ++i)
    {
        const juce::Rectangle<float> b (x + (float) (i % 8) * (bw + 4.0f), yf + (float) (i / 8) * (hf + 4.0f), bw, hf);
        const bool puesta = proc.e.forma == i && ! proc.e.propia, encima = b.contains (raton);
        const juce::String nombre = U (en ? F[(size_t) i].en : F[(size_t) i].es);
        // El botón entero (el marco, la curva y el nombre) va como UNA imagen guardada, igual que los chips: son 16, casi nunca
        // cambian y, medido, eran un tercio de lo que tardaba en dibujarse la ventana. En píxeles justos, para que no quede blando.
        const float esc = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
        auto enPixel = [esc] (float v) { return std::round (v * esc) / esc; };
        const juce::Rectangle<float> bp (enPixel (b.getX()), enPixel (b.getY()), enPixel (b.getWidth()), enPixel (b.getHeight()));
        pintar::estampa (g, "forma" + juce::String (i) + (puesta ? "1" : "0") + (encima ? "1" : "0") + nombre, bp, 1.0f,
                         [&F, i, puesta, encima, wi, bw, hc, grande, &nombre] (juce::Graphics& gi, juce::Rectangle<float> z)
                         {
                             pintar::marco (gi, z, puesta ? juce::Colour (0xff2e271c) : cPanel2, puesta ? cDorado : encima ? cSobre : cLinea, 7.0f);
                             const juce::Rectangle<float> c (z.getCentreX() - wi * 0.5f, z.getY() + 6.0f, wi, hc);
                             juce::Path p;
                             const int pasos = juce::jmax (16, juce::roundToInt (c.getWidth()));
                             for (int xx = 0; xx <= pasos; ++xx)
                             {
                                 const float px = c.getX() + 2.0f + (float) xx * (c.getWidth() - 4.0f) / (float) pasos;
                                 const float py = c.getBottom() - 2.5f - (c.getHeight() - 5.0f) * (float) skzb::valorForma (F[(size_t) i].p, (double) xx / (double) pasos);
                                 if (xx == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
                             }
                             gi.setColour (cDorado);
                             gi.strokePath (p, juce::PathStrokeType (grande ? 2.0f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                             const auto f = fD (grande ? 10.5f : 9.5f, false, 0.03f);
                             gi.setFont (f);
                             gi.setColour (puesta ? cChipOn : cGris);
                             gi.drawText (nombre, juce::Rectangle<float> (z.getCentreX() - (bw - 2.0f) * 0.5f, z.getBottom() - 6.0f - f.getAscent(), bw - 2.0f, f.getHeight()),
                                          juce::Justification::centredTop, false);
                         });
        if (conBaja)
            zona (b, Z_FORMA, i, "La forma del bombeo: cómo vuelve el sonido después de cada golpe. Un clic la carga en el visor y ahí la podés retocar.",
                  "The pump shape: how the sound comes back after each hit. One click loads it into the display, where you can tweak it.");
        else
            zona (b, Z_FORMA, i, "La forma del bombeo: cómo vuelve el sonido después de cada golpe. Un clic y queda puesta. Para dibujar la tuya: AVANZADO.",
                  "The pump shape: how the sound comes back after each hit. One click and it is set. To draw your own: ADVANCED.");
    }
}

// ───────────── la cuarta caja: el bombo (o, en la app, el bajo de muestra) ─────────────
void Editor::pintarCuarta (juce::Graphics& g, juce::Rectangle<float> c4)
{
    caja (g, c4);
    const float x = c4.getX() + 10.0f, w = c4.getWidth() - 20.0f, y0 = c4.getY() + 9.0f;
    if (app)   // la app: acá se elige el bajo del tema de muestra
    {
        titulo3 (g, T ("EL BAJO DE MUESTRA", "THE DEMO BASS"), x, y0 + 10.0f);
        static const char* const nombresEs[] { "RODANTE", "NOTAS LARGAS", "AL REVÉS" };
        static const char* const nombresIn[] { "ROLLING", "LONG NOTES", "FLIPPED" };
        const int puesto = proc.demoBajo.load();
        for (int i = 0; i < 3; ++i)
            chip (g, { x, y0 + 17.0f + (float) i * 30.0f, w, 26.0f }, U (en ? nombresIn[i] : nombresEs[i]), puesto == i, Z_DEMO, i,
                  "El bajo del tema de muestra. RODANTE: tres notas después de cada bombo. NOTAS LARGAS: una por compás. AL REVÉS: arranca con el bombo y dado vuelta, para ver cómo se restan.",
                  "The demo bass. ROLLING: three notes after each kick. LONG NOTES: one per bar. FLIPPED: starts with the kick, inverted, to see them cancel.", true, 11.0f);
        textoCorto (g, T ("En el DAW se pone en la pista que tiene que bombear y listo: va con el tempo del proyecto.", "In the DAW, put it on the track that must pump and that is it: it follows the project tempo."),
                    { x, y0 + 110.0f, w, 44.0f }, fT (10.5f), cGris, juce::Justification::topLeft, 3);
        return;
    }
    // el bombo: por dónde llega, el canal del emisor y el pase a emisor (para la copia que va en la pista del bombo)
    titulo3 (g, T ("EL BOMBO LLEGA POR", "THE KICK ARRIVES BY"), x, y0 + 10.0f);
    chip (g, { x, y0 + 16.0f, w, 24.0f }, T ("EMISOR", "SENDER"), proc.e.llega == Procesador::LLEGA_EMISOR, Z_LLEGA, Procesador::LLEGA_EMISOR,
          "Sin rutear nada: poné otro SKZ BINARY en la pista del bombo, prendé ahí FASE AUTO, tocá ESTE ES EL BOMBO (emisor) y dejá el mismo canal que acá.",
          "No routing: put another SKZ BINARY on the kick track, turn AUTO PHASE on there, press THIS IS THE KICK (sender) and keep the same channel as here.", true, 11.0f);
    chip (g, { x, y0 + 43.0f, w, 24.0f }, T ("ENTRADA LATERAL", "SIDECHAIN INPUT"), proc.e.llega == Procesador::LLEGA_LATERAL, Z_LLEGA, Procesador::LLEGA_LATERAL,
          "El bombo entra por la entrada lateral (sidechain) de este plugin, ruteada desde el DAW. Es el camino más seguro para exportar y congelar pistas.",
          "The kick comes in through this plugin's sidechain input, routed in the DAW. It is the safest path for exporting and freezing tracks.", true, 11.0f);
    g.setColour (llegaColor);
    g.fillEllipse (x + 1.0f, y0 + 77.0f, 7.0f, 7.0f);
    textoCorto (g, llegaTxt + (llegaTxt2.isNotEmpty() ? " " + llegaTxt2 : juce::String()), { x + 13.0f, y0 + 70.0f, w - 13.0f, 30.0f }, fT (10.5f), cPlata, juce::Justification::topLeft);
    {
        const bool usa = proc.e.llega == Procesador::LLEGA_EMISOR;
        titulo3 (g, T ("CANAL", "CHANNEL"), x, y0 + 120.0f);
        const float xs = x + w - 84.0f;
        chip (g, { xs, y0 + 104.0f, 24.0f, 24.0f }, U ("\xe2\x88\x92"), false, Z_CANAL, -1, "El canal del emisor: del 1 al 8. Acá se escucha al bombo que tenga el mismo número.",
              "The sender channel: 1 to 8. This one listens to the kick with the same number.", usa && proc.e.canal > 1);
        texto (g, juce::String (proc.e.canal), xs + 42.0f, y0 + 104.0f + 17.0f, fM (15.0f, true), usa ? cTexto : cApagado, CEN, 30.0f);
        chip (g, { xs + 60.0f, y0 + 104.0f, 24.0f, 24.0f }, "+", false, Z_CANAL, 1, "El canal del emisor: del 1 al 8. Acá se escucha al bombo que tenga el mismo número.",
              "The sender channel: 1 to 8. This one listens to the kick with the same number.", usa && proc.e.canal < skzb::CANALES);
    }
    chip (g, { x, y0 + 133.0f, w, 24.0f }, T ("ESTE ES EL BOMBO (emisor)", "THIS IS THE KICK (sender)"), false, Z_ROL, Procesador::ROL_BOMBO,
          "Tocá esto en el SKZ BINARY que pongas en la pista del bombo: pasa a ser el emisor, que le manda el bombo a los demás sin rutear nada y no cambia el sonido. La ventana se achica.",
          "Press this on the SKZ BINARY you put on the kick track: it becomes the sender, which sends the kick to the others with no routing and does not change the sound. The window gets smaller.", true, 10.5f);
}

// ───────────── SENCILLO: la columna de la izquierda. La perilla grande y el ritmo, y nada más ─────────────
void Editor::pintarColumna (juce::Graphics& g, juce::Rectangle<float> r)
{
    const juce::Rectangle<float> c1 (r.getX(), r.getY(), r.getWidth(), 300.0f), c3 (r.getX(), r.getY() + 308.0f, r.getWidth(), r.getHeight() - 308.0f);
    caja (g, c1);
    pintarPerilla (g, juce::Rectangle<float> (210.0f, 210.0f).withCentre ({ c1.getCentreX(), c1.getCentreY() - (proc.e.todo ? 0.0f : 9.0f) }));
    if (! proc.e.todo)   // BAJA: GRAVES se elige en Avanzado; acá se avisa, para que no parezca que bombea poco
        texto (g, T ("solo los graves (se cambia en Avanzado)", "lows only (change it in Advanced)"), c1.getCentreX(), c1.getBottom() - 11.0f, fT (11.0f), cGris, CEN, c1.getWidth() - 12.0f);

    caja (g, c3);
    const float x = c3.getX() + 10.0f, w = c3.getWidth() - 20.0f, y0 = c3.getY() + 9.0f;
    titulo3 (g, T ("RITMO", "RATE"), x, y0 + 16.0f);
    static const char* const tipEs = "Cuánto dura cada bombeo. Con el bombo en negras va 1/4. Los demás ritmos (1/32, 4 compases), el tresillo y el puntillo están en Avanzado.";
    static const char* const tipIn = "How long each pump lasts. With a four-on-the-floor kick use 1/4. The other rates (1/32, 4 bars), triplet and dotted are in Advanced.";
    static const int arriba_[] { 0, 1, 2 }, abajo_[] { 6, 3, 4 };   // 1/16 · 1/8 · 1/4 y 1/2 · 1 compás · 2 compases (los números son los de siempre)
    const bool otro = proc.e.ritmoTipo != 0 || proc.e.ritmo == 7 || proc.e.ritmo == 5;   // un ritmo que solo se elige en Avanzado
    const int puesto = otro ? -1 : proc.e.ritmo;
    // botones bien grandes; si hay que avisar de un ritmo de Avanzado, se achican para que entre el renglón
    const float cw = (w - 8.0f) / 3.0f, hc = otro ? 46.0f : 60.0f, y1 = y0 + (otro ? 28.0f : 32.0f), tam = otro ? 14.0f : 16.0f;
    filaDeChips (g, x, y1, hc, { "1/16", "1/8", "1/4" }, puesto, Z_RITMO, arriba_, tipEs, tipIn, true, tam, cw);
    filaDeChips (g, x, y1 + hc + 6.0f, hc, { "1/2", T ("1 c", "1 bar"), T ("2 c", "2 bars") }, puesto, Z_RITMO, abajo_, tipEs, tipIn, true, tam, cw);
    if (otro)
        textoCorto (g, T ("Ahora va cada ", "Now it goes every ") + nombreRitmo() + T (" (se eligió en Avanzado).", " (chosen in Advanced)."), { x, y0 + 132.0f, w, 34.0f }, fT (11.0f), cPlata, juce::Justification::topLeft);
}

// ───────────── SENCILLO: abajo, las 16 formas (y la caja del bombo solo cuando FASE AUTO lo necesita) ─────────────
void Editor::pintarAbajo (juce::Graphics& g, juce::Rectangle<float> r)
{
    const bool conBombo = ! app && (proc.e.dispara == skzb::DISPARA_BOMBO || proc.e.faseAuto);
    const float w4 = app ? 176.0f : conBombo ? 222.0f : 0.0f;
    const juce::Rectangle<float> c2 (r.getX(), r.getY(), r.getWidth() - (w4 > 0.0f ? w4 + 8.0f : 0.0f), r.getHeight());
    pintarFormas (g, c2, 66.0f, false);
    if (w4 > 0.0f) pintarCuarta (g, { c2.getRight() + 8.0f, r.getY(), w4, r.getHeight() });
}
