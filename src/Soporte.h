#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_cryptography/juce_cryptography.h>
#include <cstring>
#include <thread>

// Los botones FIX y Actualizar (los mismos de SKZ COSMOS).
//   FIX: lo que escribe la persona se guarda en Documentos › SKZ BINARY › fix, en el formato común de los programas de
//        BE SKILLZ (liveit-fix/1), con una foto de la ventana. No se manda nada solo: si hay buzón, viaja únicamente cuando
//        la persona toca MANDAR (y con ese FIX, los que antes pidió mandar y no llegaron).
//   Actualizar: mira si hay una versión nueva publicada. El manifiesto viene firmado (RSA de 3072 bits con SHA-256, el mismo
//        esquema de ROGER/_comun/actualizador/firma.py) y solo se acepta lo que firmó la clave del autor. Se busca cuando la
//        persona toca el botón y, una vez por cada vez que se abre la ventana, sola a los tres segundos (sin carteles: solo
//        baja el archivito firmado que dice cuál es la última versión; se apaga con clic derecho en ACTUALIZAR).
namespace skz::soporte
{
// ───────────── FIX ─────────────
inline juce::File carpetaFix()
{
    const auto prueba = juce::SystemStats::getEnvironmentVariable ("SKZ_FIX_CARPETA", {});   // para probar sin tocar Documentos
    if (prueba.isNotEmpty()) return juce::File (prueba);
    const auto todo = juce::SystemStats::getEnvironmentVariable ("SKZ_BINARY_CARPETA", {});
    if (todo.isNotEmpty()) return juce::File (todo).getChildFile ("fix");
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("SKZ BINARY").getChildFile ("fix");
}

// El buzón: la dirección adonde viaja el FIX cuando la persona toca MANDAR. Vacía = todavía no hay buzón publicado: el botón
// MANDAR no aparece y el FIX solo se guarda. Se fija al armar (SKZ_FIX_BUZON en CMakeLists.txt).
// Para probar contra esta misma PC: SKZ_FIX_URL=http://127.0.0.1:puerto/api/fix
#ifndef SKZ_FIX_BUZON
 #define SKZ_FIX_BUZON ""
#endif
inline juce::String urlFix()
{
    const auto prueba = juce::SystemStats::getEnvironmentVariable ("SKZ_FIX_URL", {});
    return prueba.startsWith ("http://127.0.0.1") ? prueba : juce::String (SKZ_FIX_BUZON);
}
inline bool hayBuzon() { return urlFix().isNotEmpty(); }
inline juce::CriticalSection& llaveFix() { static juce::CriticalSection llave; return llave; }   // fix.json lo tocan la ventana y el hilo que manda

// gravedad: "frena" (no puedo seguir), "molesto" (molesta, pero sigo) o "idea". mandar: la persona pidió que viaje al buzón.
// Devuelve el id del FIX, o vacío si no se pudo guardar.
inline juce::String guardarFix (const juce::String& texto, const juce::String& gravedad, const juce::String& quien, const juce::String& pantalla,
                                const juce::String& detalle, const juce::Image& captura, const juce::String& version, const juce::String& edicion,
                                bool mandar = false)
{
    const juce::ScopedLock candado (llaveFix());
    const auto carpeta = carpetaFix();
    if (! carpeta.createDirectory().wasOk()) return {};
    const auto ahora = juce::Time::getCurrentTime();
    juce::Random azar;
    const juce::String id = "skz-" + ahora.formatted ("%y%m%d") + "-" + juce::String::toHexString (azar.nextInt (0xffffff)).paddedLeft ('0', 6);
    juce::Array<juce::var> capturas;
    if (captura.isValid())
    {
        const auto archivo = carpeta.getChildFile ("capturas").getChildFile (id + ".png");
        archivo.getParentDirectory().createDirectory();
        archivo.deleteFile();
        juce::FileOutputStream salida (archivo);
        if (salida.openedOk() && juce::PNGImageFormat().writeImageToStream (captura, salida)) capturas.add ("capturas/" + id + ".png");
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("formato", "liveit-fix/1");
    o->setProperty ("id", id);
    o->setProperty ("programa", "skzbinary");
    o->setProperty ("version", version);
    o->setProperty ("edicion", edicion);
    o->setProperty ("cliente", "");
    auto* q = new juce::DynamicObject();
    q->setProperty ("nombre", quien.trim().substring (0, 80));
    o->setProperty ("quien", juce::var (q));
    o->setProperty ("cuando", ahora.toISO8601 (true));
    o->setProperty ("tipo", gravedad == "idea" ? "idea" : "fix");
    o->setProperty ("gravedad", gravedad);
    o->setProperty ("pantalla", pantalla.substring (0, 80));
    o->setProperty ("texto", texto.substring (0, 4000));
    o->setProperty ("detalle", detalle.substring (0, 6000));
    o->setProperty ("capturas", capturas);
    if (mandar) o->setProperty ("mandar", true);
    const auto archivo = carpeta.getChildFile ("fix.json");
    juce::var lista = archivo.existsAsFile() ? juce::JSON::parse (archivo) : juce::var();
    if (! lista.isArray()) lista = juce::Array<juce::var>();
    lista.getArray()->add (juce::var (o));
    return archivo.replaceWithText (juce::JSON::toString (lista)) ? id : juce::String();
}

// Lo que viaja de una foto. Si pesa más de unos 400 KB se achica (de a un cuarto menos de ancho, hasta que entre) y va de nuevo
// en PNG, que es lo único que acepta el buzón: corre en el plan gratis de Cloudflare (10 ms de procesador por pedido) y, medido
// el 07/12, arriba de unos 400 KB se pasa del límite. La foto guardada en la PC queda como estaba. false: no se puede mandar.
constexpr size_t FOTO_LIVIANA = 400 * 1024, FOTO_TOPE = 2 * 1024 * 1024;
inline bool fotoParaMandar (const juce::File& archivo, juce::MemoryBlock& bytes)
{
    if (archivo.getSize() > 40 * 1024 * 1024 || ! archivo.loadFileAsData (bytes)) return false;
    if (bytes.getSize() <= FOTO_LIVIANA) return true;
    auto img = juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());
    if (! img.isValid()) return bytes.getSize() <= FOTO_TOPE;
    for (int vuelta = 0; vuelta < 6 && bytes.getSize() > FOTO_LIVIANA && img.getWidth() > 320; ++vuelta)
    {
        const float esc = vuelta == 0 ? juce::jmin (0.75f, 1400.0f / (float) img.getWidth()) : 0.75f;
        img = img.rescaled (juce::jmax (320, juce::roundToInt ((float) img.getWidth() * esc)), juce::jmax (180, juce::roundToInt ((float) img.getHeight() * esc)),
                            juce::Graphics::highResamplingQuality);
        juce::MemoryOutputStream salida;
        if (! juce::PNGImageFormat().writeImageToStream (img, salida)) return false;
        bytes = salida.getMemoryBlock();
    }
    return bytes.getSize() <= FOTO_TOPE;
}

// Manda UN FIX al buzón: el FIX tal cual quedó guardado y su foto (PNG en base64). Nada más viaja.
// El buzón contesta 200 con {"ok":true}. La foto pesada se achica (fotoParaMandar); si ni así baja de 2 MB, no viaja (queda
// anotado en el sobre).
inline bool mandarUno (const juce::var& fix, int& estado)
{
    estado = 0;
    const auto url = urlFix();
    if (url.isEmpty() || ! fix.isObject()) return false;
    const auto carpeta = carpetaFix();
    juce::Array<juce::var> fotos;
    bool omitida = false;
    if (const auto* lista = fix["capturas"].getArray())
        for (const auto& c : *lista)
        {
            const auto archivo = carpeta.getChildFile (c.toString());
            if (! archivo.existsAsFile()) continue;
            juce::MemoryBlock bytes;
            if (! fotoParaMandar (archivo, bytes)) { omitida = true; continue; }
            auto* f = new juce::DynamicObject();
            f->setProperty ("nombre", archivo.getFileName());
            f->setProperty ("png", juce::Base64::toBase64 (bytes.getData(), bytes.getSize()));
            fotos.add (juce::var (f));
        }
    auto* sobre = new juce::DynamicObject();
    const juce::var cuidaSobre (sobre);
    sobre->setProperty ("fix", fix);
    sobre->setProperty ("fotos", fotos);
    if (omitida) sobre->setProperty ("fotoOmitida", true);
    const auto entrada = juce::URL (url).withPOSTData (juce::JSON::toString (cuidaSobre, true))
                             .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                     .withExtraHeaders ("Content-Type: application/json\r\nX-Skz-Programa: skzbinary")
                                                     .withConnectionTimeoutMs (12000).withNumRedirectsToFollow (0)
                                                     .withStatusCode (&estado).withHttpRequestCmd ("POST"));
    if (entrada == nullptr || estado != 200) return false;
    char bloque[2048];
    juce::MemoryBlock respuesta;
    for (int n; respuesta.getSize() < 16384 && (n = entrada->read (bloque, (int) sizeof (bloque))) > 0;) respuesta.append (bloque, (size_t) n);
    return (bool) juce::JSON::parse (respuesta.toString())["ok"];
}

struct EnvioFix { int llegaron = 0, quedan = 0, estado = 0; };

// Manda los FIX que la persona pidió mandar y todavía no llegaron (el nuevo y los que quedaron de antes). Va en un hilo aparte:
// puede tardar. Cada uno que llega queda anotado en fix.json ("enviado": cuándo) para no mandarlo dos veces.
inline EnvioFix mandarPendientes()
{
    EnvioFix r;
    const auto archivo = carpetaFix().getChildFile ("fix.json");
    juce::Array<juce::var> pendientes;
    {
        const juce::ScopedLock candado (llaveFix());
        const auto lista = archivo.existsAsFile() ? juce::JSON::parse (archivo) : juce::var();
        if (const auto* todos = lista.getArray())
            for (const auto& f : *todos)
                if ((bool) f["mandar"] && f["enviado"].toString().isEmpty()) pendientes.add (f);
    }
    juce::StringArray llegados;
    for (const auto& f : pendientes)
    {
        int estado = 0;
        if (mandarUno (f, estado)) llegados.add (f["id"].toString());
        else { r.estado = estado; ++r.quedan; if (estado == 0) { r.quedan = pendientes.size() - llegados.size(); break; } }   // sin conexión: no insiste con los demás
    }
    r.llegaron = llegados.size();
    if (r.llegaron > 0)
    {
        const juce::ScopedLock candado (llaveFix());
        auto lista = juce::JSON::parse (archivo);
        if (auto* todos = lista.getArray())
        {
            const auto ahora = juce::Time::getCurrentTime().toISO8601 (true);
            for (auto& f : *todos)
                if (auto* o = f.getDynamicObject(); o != nullptr && llegados.contains (f["id"].toString())) o->setProperty ("enviado", ahora);
            archivo.replaceWithText (juce::JSON::toString (lista));
        }
    }
    return r;
}

// ───────────── Actualizar ─────────────
// La clave PÚBLICA del autor (la misma de todos los programas de BE SKILLZ): sirve para comprobar la firma, no para firmar.
inline const char* const CLAVE_PUBLICA =
    "d613e30092221aaab7ea657466cfc67921444ac1ec23d4a60f2db8974598e0b772c6c370f479bcb734f4b33102130e42de5f6223ddab4a89ed4cb76b94d4c68129b05f4327741f7b0ad843c93c3924abaf1c2d660809ff02b5bf1247a5292b20"
    "2804e6e79008f9f8cf05d11d9eb3ef5ef8646b5071cfa1f26f04775f58a62a211776d4a86fa7f93e9d0e96fed64ba956038ef46da41f6721c21ec462c72722bc9a6f232719a66b46d35ca25d739da26fd14f02742ce49fbbda34ad64749e627f"
    "9791d6e1921b78df28534d93fa8cb0f7ced8238969a69c2bab34157b10ff92311cc78f5e0ffbfe9fd62259d5da5608c9af9d261435b405a4d53062c3027874fd21a3636462c8e5b461048f3a8bab7d8222cbfb2b9432ad0c606eab80fb2d9175"
    "b3c972122d1d8ae9464d0611a7612a6fe3a9faed25b3b7df580b637161dcc6d78c2dd11c1ffef2cb6c5033e57ed1bd091f91295dbc9bfcd913a0c6a8597d66e6102332629203152367227c289c86a5bbeeb6d93001bb08ca26643dc9d37dbf39";

// Dónde se publican. Para probar contra esta misma PC: SKZ_ACTUALIZACIONES_URL=http://127.0.0.1:puerto/ (y ahí, solo ahí, vale
// SKZ_ACTUALIZACIONES_CLAVE con una clave de prueba).
inline juce::String urlBase()
{
    const auto prueba = juce::SystemStats::getEnvironmentVariable ("SKZ_ACTUALIZACIONES_URL", {});
    return prueba.startsWith ("http://127.0.0.1") ? prueba : juce::String ("https://gitlab.com/Beskillz/actualizaciones/-/raw/main/skzbinary/");
}
inline juce::String clavePublica()
{
    const auto prueba = juce::SystemStats::getEnvironmentVariable ("SKZ_ACTUALIZACIONES_CLAVE", {});
    return prueba.isNotEmpty() && urlBase().startsWith ("http://127.0.0.1") ? prueba : juce::String (CLAVE_PUBLICA);
}

inline juce::BigInteger numeroDe (const juce::MemoryBlock& bytes)   // los bytes vienen con el más importante primero
{
    juce::MemoryBlock alReves (bytes.getSize());
    for (size_t i = 0; i < bytes.getSize(); ++i) alReves[i] = bytes[bytes.getSize() - 1 - i];
    juce::BigInteger n;
    n.loadFromMemoryBlock (alReves);
    return n;
}

// ¿Esta firma es de la clave del autor para estos datos? (RSA con SHA-256, relleno PKCS#1 v1.5: igual que firma.py)
inline bool firmaValida (const juce::MemoryBlock& datos, const juce::MemoryBlock& firma, const juce::String& claveHex)
{
    juce::BigInteger n;
    n.parseString (claveHex, 16);
    const int k = (n.getHighestBit() + 8) / 8;   // cuántos bytes mide la clave
    if (k < 256 || (int) firma.getSize() != k) return false;
    juce::BigInteger s = numeroDe (firma);
    if (s.compare (n) >= 0) return false;
    s.exponentModulo (juce::BigInteger ((juce::uint32) 65537), n);
    // lo que tiene que dar: 00 01 FF…FF 00, el prefijo de «esto es un SHA-256» y el SHA-256 de los datos
    static const unsigned char PREFIJO[] { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    const auto huella = juce::SHA256 (datos.getData(), datos.getSize()).getRawData();
    if (huella.getSize() != 32) return false;
    juce::MemoryBlock esperado ((size_t) k, true);
    auto* p = static_cast<unsigned char*> (esperado.getData());
    const size_t cola = sizeof (PREFIJO) + 32;
    p[1] = 1;
    for (size_t i = 2; i < (size_t) k - cola - 1; ++i) p[i] = 0xff;
    std::memcpy (p + (size_t) k - cola, PREFIJO, sizeof (PREFIJO));
    std::memcpy (p + (size_t) k - 32, huella.getData(), 32);
    return s == numeroDe (esperado);
}

inline bool bajar (const juce::String& url, juce::MemoryBlock& destino, size_t limite, int& estado)
{
    estado = 0;
    destino.reset();
    const auto entrada = juce::URL (url).withParameter ("t", juce::String (juce::Time::currentTimeMillis()))   // esquiva copias viejas guardadas en el camino
                             .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                     .withConnectionTimeoutMs (15000).withNumRedirectsToFollow (4).withStatusCode (&estado));
    if (entrada == nullptr || estado != 200) return false;
    char bloque[16384];
    for (;;)
    {
        const int n = entrada->read (bloque, (int) sizeof (bloque));
        if (n <= 0) break;
        destino.append (bloque, (size_t) n);
        if (destino.getSize() > limite) return false;
    }
    return true;
}

inline bool masNueva (const juce::String& a, const juce::String& b)   // ¿la versión a es más nueva que la b?
{
    const auto pa = juce::StringArray::fromTokens (a, ".", ""), pb = juce::StringArray::fromTokens (b, ".", "");
    for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
    {
        const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
        if (x != y) return x > y;
    }
    return false;
}

struct Novedad
{
    bool conexion = false, firmada = false, hay = false;
    int estado = 0;                       // lo que contestó el sitio (404 = todavía no hay nada publicado)
    juce::String version, archivo, sha256;
    juce::StringArray notas;
};

// Tarda (va a internet): llamarla desde un hilo aparte.
inline Novedad buscar (const juce::String& versionActual)
{
    Novedad r;
    const auto base = urlBase();
    juce::MemoryBlock manifiesto, firma64, firma;
    if (! bajar (base + "skzbinary.json", manifiesto, 200000, r.estado)) return r;
    r.conexion = true;
    int e2 = 0;
    if (! bajar (base + "skzbinary.json.firma", firma64, 8192, e2)) return r;
    {
        juce::MemoryOutputStream salida (firma, false);
        if (! juce::Base64::convertFromBase64 (salida, firma64.toString().trim())) return r;
    }
    if (! firmaValida (manifiesto, firma, clavePublica())) return r;
    const auto m = juce::JSON::parse (manifiesto.toString());
    if (m["programa"].toString() != "skzbinary") return r;   // un manifiesto firmado, pero de otro programa
    r.firmada = true;
    r.version = m["version"].toString();
    if (auto* notas = m["notas"].getArray()) for (auto& n : *notas) if (r.notas.size() < 30) r.notas.add (n.toString());
    // En Mac el instalador es otro archivo (un .pkg) y el manifiesto lo trae aparte. Si esa versión todavía no lo tiene,
    // «archivo» queda vacío y la ventana avisa que falta el de Mac.
   #if JUCE_MAC
    const auto inst = m["instalador_mac"];
   #else
    const auto inst = m["instalador"];
   #endif
    r.archivo = inst["archivo"].toString();
    r.sha256 = inst["sha256"].toString().toLowerCase();
    r.hay = masNueva (r.version, versionActual);
    return r;
}

// Baja el instalador de esa novedad, comprueba que sea exactamente el que dice el manifiesto firmado y lo deja en la carpeta
// temporal. Devuelve el archivo, o uno vacío (con el motivo en «error»). Tarda: desde un hilo aparte.
inline juce::File bajarInstalador (const Novedad& n, juce::String& error)
{
   #if JUCE_MAC
    const char* const extension = ".pkg";
   #else
    const char* const extension = ".exe";
   #endif
    if (! n.archivo.endsWithIgnoreCase (extension) || n.archivo.containsAnyOf ("/\\:") || n.sha256.length() != 64) { error = "manifiesto"; return {}; }
    juce::MemoryBlock datos;
    int estado = 0;
    if (! bajar (urlBase() + "instaladores/" + n.archivo, datos, (size_t) 120 * 1024 * 1024, estado)) { error = "bajada"; return {}; }
    if (juce::SHA256 (datos.getData(), datos.getSize()).toHexString().toLowerCase() != n.sha256) { error = "huella"; return {}; }
    const auto destino = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (n.archivo);
    if (! destino.replaceWithData (datos.getData(), datos.getSize())) { error = "disco"; return {}; }
    return destino;
}
} // namespace skz::soporte
