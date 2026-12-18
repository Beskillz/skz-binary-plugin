#include "FaseAuto.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#if SKZ_FA_MIDE
 #include <chrono>
 namespace
 {
     struct Crono
     {
         double& suma;
         std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
         ~Crono() { suma += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); }
     };
 }
 #define SKZ_CRONO(x) Crono crono_##x { medida.x }
#else
 #define SKZ_CRONO(x)
#endif

// El motor «vigía» del banco (banco/vigia.py + banco/fase.py), función por función. Donde el banco miraba el archivo entero,
// acá hay anillos con los últimos 10 s; donde sumaba muestra por muestra tramos largos de señales que ya vienen filtradas
// (debajo del corte), acá se suma salteado: da lo mismo y cuesta la cuarta parte.
namespace skzb
{
namespace
{
    const double PI = 3.14159265358979323846;
    const int ATRASOS[5] { 1, 2, 4, 8, 16 };          // en golpes
    const double UMBRAL_PATRON = 0.6;                 // puntaje mínimo de un atraso para confiar en él
    const double Q_IGUAL = 0.85;                      // parecido mínimo (1 = idéntico, la fase cuenta) para decir «se repitió»
    const double ANGULO_VIGIA = 40.0 * PI / 180.0;    // el error que tolera el vigía
    const double SILENCIO = 0.08;                     // debajo de esto (contra el pico del último segundo) no hay nada que mirar
    const double ESCUCHA_S = 0.050;                   // cuánto escucha una nota nueva antes de girar (dos vueltas de 40 Hz)
    const double MIN_GANA_DB = 0.5;                   // si lo que se gana es menos que esto, no se toca
    double arco (double a)                            // a (−π, π]
    {
        a = std::fmod (a + PI, 2.0 * PI);
        if (a < 0.0) a += 2.0 * PI;
        return a - PI;
    }
}

void FaseAuto::preparar (double f, double segundos)
{
    fs = f > 1000.0 ? f : 48000.0;
    int n = 1024;
    while ((double) n < fs * segundos) n <<= 1;
    N = n;
    mascara = (i64) n - 1;
    for (auto* v : { &rK, &rB, &rAlto, &rBajo, &rI, &rQ }) v->assign ((size_t) N, 0.0f);
    r = std::max (1, (int) (0.005 * fs));             // la rampa
    W = (int) (0.300 * fs);                           // la ventana de cada golpe
    d = std::max (1, (int) (0.001 * fs));             // el detector de golpes tarda ~1 ms
    H = std::max (1, (int) (0.0025 * fs));            // el paso del vigía
    B = std::max (2, (int) (0.010 * fs));             // el bloque que compara el vigía
    atras = (int) (fs / (double) H);                  // 1 s, en bloques
    pasoZ = std::max (1, (int) std::lround (fs / 12000.0));
    pasoP = std::max (1, (int) std::lround (fs / 6000.0));
    pasoA = std::max (1, (int) std::lround (fs / 3000.0));
    pasoF = std::max (1, (int) std::lround (fs / 48000.0));
    nTramo = W + (int) (0.064 * fs) + 64;             // la ventana + el anticipo más largo + la rampa
    for (auto* v : { &tK, &tI, &tQ, &tAlto, &tBajo, &tB, &tG, &tGh, &pI, &pQ, &pBajo }) v->assign ((size_t) nTramo, 0.0f);
    nPer = (int) (0.1 * fs) + 16;
    xPer.assign ((size_t) nPer, 0.0);
    xDec.assign ((size_t) (nPer / pasoP + 2), 0.0);
    acD.assign ((size_t) (nPer / pasoP + 2), 0.0);
    xFin.assign ((size_t) nPer, 0.0);
    for (auto* v : { &lI, &lQ, &lBajo, &lAlto, &lB }) v->assign ((size_t) (nPer / 2 + 24), 0.0f);
    for (int a = 0; a < 72; ++a)
    {
        const double t = -PI + 2.0 * PI * (double) a / 72.0;
        cosT[(size_t) a] = std::cos (t);
        sinT[(size_t) a] = std::sin (t);
    }
    cRapA = std::exp (-1.0 / (0.0003 * fs)); cRapS = std::exp (-1.0 / (0.008 * fs));
    cLenA = std::exp (-1.0 / (0.020 * fs)); cLenS = std::exp (-1.0 / (0.120 * fs));
    nDec = std::exp (-1.0 / (8.0 * fs));
    nHist.assign ((size_t) ((int) (0.003 * fs) + 2), 0.0);
    nSep = (i64) (0.050 * fs);
    reiniciar();
}

void FaseAuto::reiniciar()
{
    T = 0;
    resto = 0;
    ibT = 0;
    ibAct = -1;
    bloques.fill (0.0f);
    nRap = nLen = nPico = 0.0;
    std::fill (nHist.begin(), nHist.end(), 0.0);
    nIh = 0;
    nUlt = -nSep;
    nNotas = 0;
    nG = iSig = 0;
    porPuntuar = -1;
    modos.fill (NINGUNO);
    punt.fill (-1.0);
    E = Estado();
    win = Ventana();
    nPend = 0;
    pred.tipo = NINGUNA;
    nConocidos = 0;
    modoGolpe = NINGUNO;
    cta = Cuenta();
}

void FaseAuto::entra (float bombo, float bajoSeco, float agudos, float graves, float I, float Q)
{
    if (N <= 0) return;
    const auto w = (size_t) (T & mascara);
    rK[w] = bombo; rB[w] = bajoSeco; rAlto[w] = agudos; rBajo[w] = graves; rI[w] = I; rQ[w] = Q;

    // «¿suena el bajo?» se mira en el grave SECO: el par de 90° deja una cola de ~10 ms después de cada nota que no es bajo sonando
    const double ax = std::abs ((double) graves);
    const i64 ib = ibT;
    auto& bl = bloques[(size_t) (ib & 1023)];
    if (ib != ibAct) { bl = 0.0f; ibAct = ib; }
    if ((float) ax > bl) bl = (float) ax;

    // las notas del bajo: la envolvente rápida le saca el doble a la lenta y está arriba del 15 % del pico que vio
    {
        const double ca = ax > nRap ? cRapA : cRapS, cl = ax > nLen ? cLenA : cLenS;
        nRap = ca * nRap + (1.0 - ca) * ax;
        nLen = cl * nLen + (1.0 - cl) * ax;
        nPico = std::max (nRap, nPico * nDec);
        const int nh = (int) nHist.size();
        if (++nIh >= nh) nIh = 0;
        nHist[(size_t) nIh] = nRap;
        if (nRap > 2.0 * nLen + 1.0e-9 && nRap > 0.15 * nPico && nRap > 1.0e-5 && T - nUlt >= nSep)
        {
            int j = 0;   // retrocede hasta donde empezó a subir (como mucho 3 ms)
            while (j < nh - 2)
            {
                const double a = nHist[(size_t) ((nIh - j + nh) % nh)], b = nHist[(size_t) ((nIh - j - 1 + 2 * nh) % nh)];
                if (! (b < a && b > 0.05 * nRap)) break;
                ++j;
            }
            nUlt = T;
            notas[(size_t) (nNotas & 255)] = T - j;
            ++nNotas;
        }
    }
    ++T;
    if (++resto >= H) { resto = 0; ++ibT; }
}

void FaseAuto::golpe (i64 t)
{
    if (N <= 0 || t < 0) return;
    if (nG > 0 && t <= gkEn (nG - 1)) return;        // los golpes llegan en orden
    if (nG - iSig >= 32) return;                      // (no pasa: se atienden a 1 ms de llegar)
    gk[(size_t) (nG & 63)] = t;
    modos[(size_t) (nG & 63)] = NINGUNO;
    ++nG;
}

// El pico del grave seco en el último segundo, hasta el último bloque de 2,5 ms que ya pasó entero.
double FaseAuto::picoEn (i64 hasta) const
{
    i64 ib = std::max<i64> (0, hasta / H - 1);
    ib = std::min (ib, std::max<i64> (0, ibAct));
    const i64 desde = std::max (std::max<i64> (0, ib - atras), ibAct - 1023);
    float m = 0.0f;
    for (i64 j = desde; j <= ib; ++j) m = std::max (m, bloques[(size_t) (j & 1023)]);
    return (double) m + 1.0e-12;
}

double FaseAuto::mediaNivel (i64 desde, int n) const
{
    if (n <= 0) return 0.0;
    const i64 mn = minimo();
    const int p = n > 4 * B ? pasoZ : 1;
    double s = 0.0;
    int c = 0;
    for (int j = 0; j < n; j += p)
    {
        const i64 t = desde + j;
        if (t < mn || t >= T) continue;
        s += std::abs ((double) rBajo[(size_t) (t & mascara)]);
        ++c;
    }
    return c > 0 ? s / (double) c : 0.0;
}

// Qué tan parecidos son dos tramos de z = I + iQ. q = 1 es idéntico; cae con la fase y con la forma. ra = razón de nivel.
FaseAuto::Parecido FaseAuto::parecido (i64 a, i64 b, int n) const
{
    Parecido p;
    if (n <= 0) return p;
    const int paso = n > 4 * B ? pasoZ : 1;
    double ea = 0.0, eb = 0.0, c = 0.0;
    for (int j = 0; j < n; j += paso)
    {
        const auto u = (size_t) ((a + j) & mascara), v = (size_t) ((b + j) & mascara);
        const double ar = rI[u], ai = rQ[u], br = rI[v], bi = rQ[v];
        ea += ar * ar + ai * ai;
        eb += br * br + bi * bi;
        c += br * ar + bi * ai;
    }
    p.q = c / (std::sqrt (ea * eb) + 1.0e-20);
    p.ra = std::sqrt ((ea + 1.0e-20) / (eb + 1.0e-20));
    return p;
}

// Dónde arrancó el golpe de hace «atraso» golpes, si la rejilla entre los dos es pareja. −1 si no.
FaseAuto::i64 FaseAuto::fuente (int i, int atraso) const
{
    if (i - atraso < 0 || i - atraso <= nG - 64) return -1;
    const i64 s = gkEn (i - atraso);
    if (i >= 2)
    {
        double difs[16];
        int n = 0;
        for (int j = std::max (std::max (0, i - 16), nG - 63); j < i; ++j) difs[n++] = (double) (gkEn (j + 1) - gkEn (j));
        if (n > 0)
        {
            std::sort (difs, difs + n);
            const double Tm = (n % 2) ? difs[n / 2] : 0.5 * (difs[n / 2 - 1] + difs[n / 2]);
            if (std::abs ((double) (gkEn (i) - s) - (double) atraso * Tm) > 0.01 * (double) atraso * Tm + 0.002 * fs) return -1;
        }
    }
    return s;
}

// Con la ventana del golpe j ya entera: ¿se pareció a la de hace 1, 2, 4, 8 o 16 golpes?
void FaseAuto::puntuar (int j)
{
    SKZ_CRONO (puntuar);
    const i64 tj = gkEn (j);
    const i64 fj = std::min (tj + W, j + 1 < nG ? gkEn (j + 1) : T);
    const i64 mn = minimo();
    for (int a = 0; a < 5; ++a)
    {
        const int l = ATRASOS[a];
        const i64 s = fuente (j, l);
        if (s < 0 || s < mn) continue;
        const int m = (int) std::min (fj - tj, tj - s);
        if (m < B) continue;
        if (std::max (mediaNivel (tj, m), mediaNivel (s, m)) < SILENCIO * picoEn (tj + m)) continue;
        const auto p = parecido (tj, s, m);
        const double ok = (p.q > Q_IGUAL && p.ra > 0.7 && p.ra < 1.4) ? 1.0 : 0.0;
        punt[(size_t) a] = punt[(size_t) a] < 0.0 ? ok : 0.7 * punt[(size_t) a] + 0.3 * ok;
    }
}

void FaseAuto::planear (i64 ini, bool giro, double th)
{
    if (ini < 0) ini = 0;
    if (! giro && ! E.planGirado) return;
    if (giro && E.planGirado && std::abs (arco (th - E.planTh)) < 5.0 * PI / 180.0) return;
    if (nPend < (int) pend.size())
    {
        auto& e = pend[(size_t) nPend++];
        e.ini = ini; e.largo = r; e.giro = giro; e.th = th;
    }
    E.planGirado = giro;
    if (giro) E.planTh = th;
}

void FaseAuto::olvidarPlan()
{
    nPend = 0;
    E.planGirado = E.girado;
    E.planTh = E.th;
}

bool FaseAuto::sacar (i64 hora, Evento& e)
{
    for (int j = 0; j < nPend; ++j)
        if (pend[(size_t) j].ini <= hora)
        {
            e = pend[(size_t) j];
            for (int k = j; k + 1 < nPend; ++k) pend[(size_t) k] = pend[(size_t) k + 1];
            --nPend;
            if (e.giro) { E.girado = true; E.th = e.th; ++cta.giros; }
            else { E.girado = false; ++cta.secos; }
            return true;
        }
    return false;
}

// Un tramo de la historia, copiado de corrido (lo que todavía no se oyó o ya se perdió, en cero).
void FaseAuto::leer (const std::vector<float>& anillo, i64 desde, int n, std::vector<float>& a, int en) const
{
    if (n <= 0) return;
    float* sale = a.data() + en;
    const i64 ini = std::max (desde, minimo()), fin = std::min (desde + (i64) n, T);
    if (fin <= ini) { std::fill (sale, sale + n, 0.0f); return; }
    std::fill (sale, sale + (ini - desde), 0.0f);
    std::fill (sale + (fin - desde), sale + n, 0.0f);
    for (i64 t = ini; t < fin;)
    {
        const auto u = (size_t) (t & mascara);
        const i64 m = std::min<i64> (fin - t, (i64) N - (i64) u);
        std::memcpy (sale + (t - desde), anillo.data() + u, (size_t) m * sizeof (float));
        t += m;
    }
}

// El mejor giro del tramo (de 72, cada 5°: el que más energía suma con el bombo, con el grave ya pesado por el bombeo) y cuántos
// dB gana el bombo + el bajo girándolo así contra quedarse seco. Vale para lo que ya sonó y para lo predicho.
// Lo que va debajo del corte (g·I, g·Q) se mira cada «pasoZ» muestras. El bombo y los agudos tienen de todo: contra los graves
// entran sumados de a «pasoZ» (así no se pliega nada) y sus energías se cuentan muestra por muestra.
// El bombeo (tG, tGh) viene de a uno por grupo de «pasoZ» muestras: se mueve despacio.
double FaseAuto::evaluar (int n, double& th) const
{
    SKZ_CRONO (evaluar);
    const int D = std::max (1, pasoZ), m0 = (D - 1) / 2, m1 = D / 2, grupos = n / D;
    const float* K = tK.data();
    const float* A = tAlto.data();
    const float* Bj = tBajo.data();
    const float* Bs = tB.data();
    const float* I = tI.data();
    const float* Q = tQ.data();
    double B11 = 0.0, B22 = 0.0, B12 = 0.0, C = 0.0, S = 0.0, CU = 0.0, SU = 0.0, eU = 0.0, e0 = 0.0;
    for (int j = 0; j < grupos; ++j)
    {
        const int a = j * D;
        const float g = tG[(size_t) j], gh = tGh[(size_t) j];
        float kS = 0.0f, uS = 0.0f, eu = 0.0f, ey = 0.0f;
        if (conCruce)
            for (int q = a; q < a + D; ++q)
            {
                const float k = K[q], u = k + gh * A[q], y = u + g * Bj[q];
                kS += k; uS += u; eu += u * u; ey += y * y;
            }
        else
            for (int q = a; q < a + D; ++q)
            {
                const float k = K[q], u = k + gh * A[q], y = k + gh * Bs[q];   // el bajo entero: sin bombeo (gh = 1) o con BAJA: TODO (gh = g)
                kS += k; uS += u; eu += u * u; ey += y * y;
            }
        const double gi = 0.5 * (double) g * ((double) I[a + m0] + (double) I[a + m1]);
        const double gq = 0.5 * (double) g * ((double) Q[a + m0] + (double) Q[a + m1]);
        B11 += gi * gi; B22 += gq * gq; B12 += gi * gq;
        C += (double) kS * gi; S += (double) kS * gq;
        CU += (double) uS * gi; SU += (double) uS * gq;
        eU += (double) eu; e0 += (double) ey;
    }
    B11 *= (double) D; B22 *= (double) D; B12 *= (double) D;
    double eM = -1.0e300;
    int aM = 0;
    for (int a = 0; a < 72; ++a)
    {
        const double c = cosT[(size_t) a], s = sinT[(size_t) a];
        const double e = c * c * B11 + s * s * B22 - 2.0 * c * s * B12 + 2.0 * c * C - 2.0 * s * S;
        if (e > eM) { eM = e; aM = a; }
    }
    th = -PI + 2.0 * PI * (double) aM / 72.0;
    const double c = cosT[(size_t) aM], s = sinT[(size_t) aM];
    const double e1 = eU + 2.0 * (c * CU - s * SU) + c * c * B11 + s * s * B22 - 2.0 * c * s * B12;
    return 10.0 * std::log10 ((std::max (0.0, e1) + 1.0e-20) / (e0 + 1.0e-20));
}

void FaseAuto::anotar (double P)
{
    for (int j = 0; j < nConocidos; ++j)
        if (std::abs (conocidos[(size_t) j] - P) < 0.015 * P)
        {
            for (int k = j; k + 1 < nConocidos; ++k) conocidos[(size_t) k] = conocidos[(size_t) k + 1];
            --nConocidos;
            break;
        }
    const int n = std::min (nConocidos, (int) conocidos.size() - 1);
    for (int k = n; k > 0; --k) conocidos[(size_t) k] = conocidos[(size_t) k - 1];
    conocidos[0] = P;
    nConocidos = n + 1;
}

// El período de lo que sonó en I desde «desde» (n muestras), en muestras y con decimales, por autocorrelación: el primer pico
// que llega al 90 % del mayor (así no se confunde con la octava de abajo). 0 si no hay nota clara. De 25 a 300 Hz.
double FaseAuto::periodo (i64 desde, int n)
{
    SKZ_CRONO (periodo);
    if (n > nPer) { desde += n - nPer; n = nPer; }
    if (desde < minimo()) { n -= (int) (minimo() - desde); desde = minimo(); }
    const int lo = (int) (fs / 300.0), hi0 = (int) (fs / 25.0);
    if (n < 2 * lo + 8) return 0.0;
    double mx = 0.0, media = 0.0;
    for (int j = 0; j < n; ++j)
    {
        const double x = rI[(size_t) ((desde + j) & mascara)];
        xPer[(size_t) j] = x;
        media += x;
        mx = std::max (mx, std::abs (x));
    }
    if (mx < 1.0e-6) return 0.0;
    media /= (double) n;
    for (int j = 0; j < n; ++j) xPer[(size_t) j] -= media;
    const int hi = std::min (hi0, n / 2);
    // la autocorrelación, sobre la señal achicada (de a «pasoA» muestras sumadas; lo que entra ya viene filtrado debajo del
    // corte): alcanza para encontrar el pico
    const int D = pasoA, nd = n / D;
    for (int j = 0; j < nd; ++j)
    {
        double s = 0.0;
        for (int k = 0; k < D; ++k) s += xPer[(size_t) (j * D + k)];
        xDec[(size_t) j] = s;
    }
    const int loD = (lo + D - 1) / D, hiD = hi / D, cuantos = hiD - loD + 1;
    if (cuantos < 3) return 0.0;
    double ac0 = 0.0;
    for (int j = 0; j < nd; ++j) ac0 += xDec[(size_t) j] * xDec[(size_t) j];
    if (ac0 <= 0.0) return 0.0;
    double tope = -1.0e300;
    for (int m = loD; m <= hiD; ++m)
    {
        double s0 = 0.0, s1 = 0.0;
        const int fin = nd - m;
        int j = 0;
        for (; j + 1 < fin; j += 2) { s0 += xDec[(size_t) j] * xDec[(size_t) (j + m)]; s1 += xDec[(size_t) (j + 1)] * xDec[(size_t) (j + 1 + m)]; }
        if (j < fin) s0 += xDec[(size_t) j] * xDec[(size_t) (j + m)];
        const double v = (s0 + s1) / ac0 * (double) nd / (double) (nd - m);   // normalizada por lo que se superponen
        acD[(size_t) (m - loD)] = v;
        tope = std::max (tope, v);
    }
    if (tope < 0.5) return 0.0;
    int cand = -1;
    for (int i = 1; i < cuantos - 1; ++i)
        if (acD[(size_t) i] >= acD[(size_t) i - 1] && acD[(size_t) i] >= acD[(size_t) i + 1] && acD[(size_t) i] >= 0.9 * tope) { cand = i; break; }
    if (cand < 0) return 0.0;
    // dónde cae el pico entre dos atrasos (una parábola por los tres puntos)
    const double ya = acD[(size_t) cand - 1], yb = acD[(size_t) cand], yc = acD[(size_t) cand + 1];
    const double entre = std::clamp (0.5 * (ya - yc) / (ya - 2.0 * yb + yc - 1.0e-20), -0.5, 0.5);
    const int P0 = (int) std::lround (((double) (loD + cand) + entre) * (double) D);
    // afinar con la correlación normalizada (sin sesgo de bordes): x[P…] contra x[0…], atraso por atraso y con TODAS las
    // muestras (la cuenta del banco: salteando muestras el pico se corre y la nota se sigue mal). La energía de cada lado se
    // lleva de un atraso al siguiente (sale una muestra de cada uno), así cada atraso cuesta una sola suma de productos.
    // A 96 kHz o más se mira una muestra de cada dos o de cada cuatro: es la misma señal, que no tiene nada arriba de 1 kHz.
    const int F = pasoF;
    const double* x = xPer.data();
    int nF = n;
    if (F > 1)
    {
        nF = n / F;
        for (int j = 0; j < nF; ++j) xFin[(size_t) j] = xPer[(size_t) (j * F)];
        x = xFin.data();
    }
    const int PF = (P0 + F / 2) / F, R = 8 + D / (4 * F), l0 = std::max (std::max (1, lo / F), PF - R), l1 = std::min (nF / 2, PF + R + 1);
    if (l1 - l0 < 1) return 0.0;
    auto punto = [] (const double* a, const double* b, int m)
    {
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
        int j = 0;
        for (; j + 3 < m; j += 4) { s0 += a[j] * b[j]; s1 += a[j + 1] * b[j + 1]; s2 += a[j + 2] * b[j + 2]; s3 += a[j + 3] * b[j + 3]; }
        for (; j < m; ++j) s0 += a[j] * b[j];
        return (s0 + s1) + (s2 + s3);
    };
    double vals[64];
    const int nl = std::min (64, l1 - l0);
    double uu = punto (x + l0, x + l0, nF - l0), vv = punto (x, x, nF - l0);
    int jM = 0;
    for (int q = 0; q < nl; ++q)
    {
        const int P = l0 + q;
        vals[q] = punto (x + P, x, nF - P) / std::sqrt (std::max (0.0, uu * vv) + 1.0e-20);
        if (vals[q] > vals[jM]) jM = q;
        uu -= x[P] * x[P];
        vv -= x[nF - 1 - P] * x[nF - 1 - P];
    }
    if (jM > 0 && jM < nl - 1)
    {
        const double a = vals[jM - 1], b = vals[jM], c = vals[jM + 1];
        const double dd = 0.5 * (a - c) / (a - 2.0 * b + c + 1.0e-20);
        return ((double) (l0 + jM) + std::clamp (dd, -0.5, 0.5)) * (double) F;
    }
    return (double) (l0 + jM) * (double) F;
}

// Sigue la nota que suena repitiendo su última vuelta, de T al final de la ventana, y decide girar o quedar seco.
// medir: el período sale de lo que sonó desde «desde» (hacen falta dos vueltas); si no, viene en P (una nota ya conocida:
// alcanza con una vuelta).
bool FaseAuto::seguir (i64 desde, bool medir, i64 ini, double P)
{
    SKZ_CRONO (seguir);
    if (! win.hay || bombeo == nullptr) return false;
    const i64 t = win.t, fin = win.fin;
    if (fin - T < (i64) (0.03 * fs) || win.i < 1) return false;
    const i64 mn = minimo();
    if (medir)
    {
        const i64 a_ = std::max (std::max (mn + 1, T - (i64) (0.1 * fs)), std::min (desde, T - (i64) (0.010 * fs)));
        P = periodo (a_, (int) (T - a_));
        if (P <= 0.0) return false;
        anotar (P);
    }
    if (P < 2.0 || (double) T - P < (double) mn + 3.0) return false;
    const i64 a = std::max (mn, std::min (ini, T));
    const int n1 = (int) std::min<i64> (T - a, nTramo / 4);
    const i64 a1 = T - n1;
    const int total = (int) std::min<i64> (fin - a1, nTramo), nfut = total - n1;
    if (nfut <= 0) return false;
    // lo que ya se oyó de este tramo
    leer (rI, a1, n1, tI); leer (rQ, a1, n1, tQ); leer (rAlto, a1, n1, tAlto); leer (rBajo, a1, n1, tBajo); leer (rB, a1, n1, tB);
    // lo que viene: la última vuelta, repetida (entre muestras, en línea recta). La muestra tau sale de
    // T + tau − P·techo((tau + 1) / P): va de T − P a T − 1 y vuelve a empezar. Adentro de cada vuelta el corrimiento entre
    // muestras es siempre el mismo: la última vuelta se copia de corrido y cada vuelta sale de ahí.
    const int nP = (int) std::ceil (P) + 2;
    if (nP + 1 > (int) lI.size()) return false;
    leer (rI, T - nP, nP, lI); leer (rQ, T - nP, nP, lQ); leer (rBajo, T - nP, nP, lBajo); leer (rAlto, T - nP, nP, lAlto); leer (rB, T - nP, nP, lB);
    for (auto* v : { &lI, &lQ, &lBajo, &lAlto, &lB }) (*v)[(size_t) nP] = (*v)[(size_t) nP - 1];
    bool algo = false;
    for (int j = 0; j < nP && ! algo; ++j) algo = lI[(size_t) j] != 0.0f || lQ[(size_t) j] != 0.0f;
    if (! algo) return false;
    {
        const double corr = (double) nP - P;   // dónde cae T − P en la copia
        double v = 0.0;
        for (int tau = 0; tau < nfut;)
        {
            const double x = std::max (0.0, corr + v);
            const int i0 = std::min ((int) x, nP - 1);
            const float ff = (float) (x - (double) i0);
            const int c = std::max (1, std::min (std::min (nfut - tau, (int) std::floor (P - 1.0 - v) + 1), nP - i0));
            const float* sI = lI.data() + i0;
            const float* sQ = lQ.data() + i0;
            const float* sJ = lBajo.data() + i0;
            const float* sA = lAlto.data() + i0;
            const float* sB = lB.data() + i0;
            float* dI = tI.data() + n1 + tau;
            float* dQ = tQ.data() + n1 + tau;
            float* dJ = tBajo.data() + n1 + tau;
            float* dA = tAlto.data() + n1 + tau;
            float* dB = tB.data() + n1 + tau;
            float* eI = pI.data() + tau;
            float* eQ = pQ.data() + tau;
            float* eJ = pBajo.data() + tau;
            for (int k = 0; k < c; ++k) { const float z = sI[k] + ff * (sI[k + 1] - sI[k]); dI[k] = z; eI[k] = z; }
            for (int k = 0; k < c; ++k) { const float z = sQ[k] + ff * (sQ[k + 1] - sQ[k]); dQ[k] = z; eQ[k] = z; }
            for (int k = 0; k < c; ++k) { const float z = sJ[k] + ff * (sJ[k + 1] - sJ[k]); dJ[k] = z; eJ[k] = z; }
            for (int k = 0; k < c; ++k) dA[k] = sA[k] + ff * (sA[k + 1] - sA[k]);
            for (int k = 0; k < c; ++k) dB[k] = sB[k] + ff * (sB[k + 1] - sB[k]);
            tau += c;
            v += (double) c - P;
        }
    }
    // el molde del bombo: el golpe anterior, más lo que ya se oyó de este
    leer (rK, gkEn (win.i - 1) + (a1 - t), total, tK);
    leer (rK, a1, n1, tK);
    { SKZ_CRONO (bombeo); bombeo->ganancias (a1 + pasoZ / 2, std::max (1, total / pasoZ), pasoZ, tG.data(), tGh.data()); }
    double th = 0.0;
    const double gana = evaluar (total, th);
    planear (ini, gana >= MIN_GANA_DB, th);
    pred.tipo = TABLA; pred.t0 = T; pred.len = nfut; pred.src = 0;
    return true;
}

void FaseAuto::alGolpe (int i)
{
    SKZ_CRONO (golpe);
    const i64 t = gkEn (i);
    win.hay = true; win.i = i; win.t = t; win.fin = t + W;
    olvidarPlan();
    E.tOn = E.tTry = -1;
    ++cta.golpes;
    const i64 a0 = std::max (L == 0 ? t + d : t - r, T - L);   // la primera rampa de este golpe
    if (i == 0 || bombeo == nullptr)   // todavía no hay molde del bombo: si no sé, no toco
    {
        planear (a0, false, 0.0);
        pred.tipo = NINGUNA;
        E.modo = modoGolpe = NINGUNO;
        modos[(size_t) (i & 63)] = NADA;
        return;
    }
    const i64 mn = minimo();
    const int pre = (int) (0.010 * fs), c5 = (int) (0.005 * fs);

    // ── 1. patrón
    double mejorP = -1.0;
    i64 mejorS = -1;
    for (int a = 0; a < 5; ++a)
    {
        const int l = ATRASOS[a];
        // el golpe anterior se prueba aunque todavía no haya con qué puntuarlo (el vigía lo frena si no era)
        const double pl = punt[(size_t) a] >= 0.0 ? punt[(size_t) a] : (l == 1 ? UMBRAL_PATRON : -1.0);
        if (pl < UMBRAL_PATRON) continue;
        const i64 s = fuente (i, l);
        if (s < 0 || s - pre < mn || t - pre < mn) continue;
        // si el bajo viene sonando al llegar el golpe (en este o en aquel), lo de justo antes también tiene que repetirse; si
        // los dos callan, lo de antes no importa
        if (std::max (mediaNivel (t - c5, c5), mediaNivel (s - c5, c5)) >= SILENCIO * picoEn (t))
        {
            const auto p = parecido (t - 2 * c5, s - 2 * c5, 2 * c5 + d);
            if (! (p.q > 0.7 && p.ra > 0.5 && p.ra < 2.0)) continue;
        }
        if (mejorS < 0 || pl > mejorP + 1.0e-9) { mejorP = pl; mejorS = s; }
    }
    if (mejorS >= 0)
    {
        const i64 s = mejorS;
        const int m = (int) std::min<i64> (W, t - s);
        // cada nota del bajo de aquel golpe es un corte: se decide tramo por tramo
        i64 cortes[20];
        int nc = 0;
        cortes[nc++] = t;
        for (int q = std::max (0, nNotas - 256); q < nNotas && nc < 18; ++q)
        {
            const i64 x = notas[(size_t) (q & 255)];
            if (x > s + (i64) (0.004 * fs) && x < s + m - (i64) (0.02 * fs)) cortes[nc++] = t + (x - s);
        }
        cortes[nc++] = t + m;
        const double pk = picoEn (t);
        for (int c = 0; c + 1 < nc; ++c)
        {
            const i64 as = cortes[c], bs = cortes[c + 1];
            const int n = (int) std::min<i64> (bs - as, nTramo);
            if (n <= 0) continue;
            const i64 src = s + (as - t);
            if (mediaNivel (src, n) < SILENCIO * pk) continue;   // ahí el bajo calla: no hay nada que girar ni motivo para cambiar
            leer (rK, src, n, tK); leer (rI, src, n, tI); leer (rQ, src, n, tQ);
            leer (rAlto, src, n, tAlto); leer (rBajo, src, n, tBajo); leer (rB, src, n, tB);
            { SKZ_CRONO (bombeo); bombeo->ganancias (as + pasoZ / 2, std::max (1, n / pasoZ), pasoZ, tG.data(), tGh.data()); }
            double th = 0.0;
            const double gana = evaluar (n, th);
            planear (as == t ? a0 : as - r, gana >= MIN_GANA_DB, th);
        }
        pred.tipo = HISTORIA; pred.t0 = t; pred.len = m; pred.src = s;
        E.modo = modoGolpe = PATRON;
        modos[(size_t) (i & 63)] = PATRON;
        ++cta.patron;
        return;
    }

    // ── 2. sigue la nota que viene sonando
    i64 ult = -1000000000;
    for (int q = std::max (0, nNotas - 256); q < nNotas; ++q)
    {
        const i64 x = notas[(size_t) (q & 255)];
        if (x <= t + d) ult = x;
    }
    double picoL = 0.0;
    for (i64 j = std::max (mn, t - (i64) (0.5 * fs)); j < t; j += 4 * pasoZ)   // (es una envolvente: se mueve despacio)
    {
        const auto u = (size_t) (j & mascara);
        picoL = std::max (picoL, (double) rI[u] * (double) rI[u] + (double) rQ[u] * (double) rQ[u]);
    }
    picoL = std::sqrt (picoL);
    double antes = 0.0;
    if (t - 1 >= mn) { const auto u = (size_t) ((t - 1) & mascara); antes = std::hypot ((double) rI[u], (double) rQ[u]); }
    const bool viene = (t - ult > (i64) (0.030 * fs)) && t > mn && antes > 0.3 * (picoL + 1.0e-12);
    if (viene && seguir (ult + (i64) (0.020 * fs), true, a0, 0.0))
    {
        E.modo = modoGolpe = SIGUE;
        modos[(size_t) (i & 63)] = SIGUE;
        ++cta.sigue;
        return;
    }

    // ── 3. no sé: seco, y a esperar que suene algo
    planear (a0, false, 0.0);
    pred.tipo = CEROS; pred.t0 = T; pred.len = (int) std::max<i64> (0, win.fin - T); pred.src = 0;
    E.modo = modoGolpe = NADA;
    modos[(size_t) (i & 63)] = NADA;
    ++cta.nada;
}

void FaseAuto::predEn (int k, double& pr, double& pi, double& pb) const
{
    if (pred.tipo == HISTORIA)
    {
        const auto u = (size_t) ((pred.src + k) & mascara);
        pr = rI[u]; pi = rQ[u]; pb = rBajo[u];
    }
    else if (pred.tipo == TABLA) { pr = pI[(size_t) k]; pi = pQ[(size_t) k]; pb = pBajo[(size_t) k]; }
    else pr = pi = pb = 0.0;
}

// El vigía: lo que suena contra lo predicho, en los últimos 10 ms. Si no coincide, vuelve al seco y se pone a escuchar.
void FaseAuto::vigia()
{
    if (pred.tipo == NINGUNA) return;
    const i64 t0 = pred.t0;
    if (T - t0 > pred.len) { pred.tipo = NINGUNA; return; }
    if (T - B < t0) return;
    const i64 a = T - B;
    const int k0 = (int) (a - t0);
    double la = 0.0, lp = 0.0, cr = 0.0, ci = 0.0;
    for (int j = 0; j < B; ++j)
    {
        const auto u = (size_t) ((a + j) & mascara);
        const double ar = rI[u], ai = rQ[u];
        double pr, pi, pb;
        predEn (k0 + j, pr, pi, pb);
        la += std::abs ((double) rBajo[u]);
        lp += std::abs (pb);
        cr += pr * ar + pi * ai;
        ci += pr * ai - pi * ar;
    }
    la /= (double) B;
    lp /= (double) B;
    if (std::max (la, lp) < SILENCIO * picoEn (T)) return;
    const double ra = (la + 1.0e-12) / (lp + 1.0e-12);
    const double ang = lp > 0.0 ? std::abs (std::atan2 (ci, cr)) : PI;
    if (ra > 2.0 || ra < 0.5 || ang > ANGULO_VIGIA)
    {
        if (E.modo != NADA) ++cta.vigia;
        olvidarPlan();
        // con anticipo no hace falta soltar antes de donde cambió (el bloque que falló). Y si es la misma nota apagándose
        // (misma fase, menos nivel), se suelta recién acá, en su cola
        const bool apagando = lp > 0.0 && ra < 0.5 && ang <= ANGULO_VIGIA;
        planear (std::max (T - L, T - (apagando ? r : B + r)), false, 0.0);
        pred.tipo = NINGUNA;
        E.modo = ESCUCHA;
        if (win.hay) modos[(size_t) (win.i & 63)] = ESCUCHA;
        E.tOn = T - B;
        E.tTry = E.tOn + (i64) (ESCUCHA_S * fs);
    }
}

// Escuchar la nota nueva y recién girar.
void FaseAuto::escuchar()
{
    if (E.modo != ESCUCHA || ! win.hay) return;
    if (T >= win.fin - (i64) (0.03 * fs)) { E.modo = NINGUNO; return; }
    if (mediaNivel (T - B, B) < SILENCIO * picoEn (T) && T - E.tOn > 2 * B)
    {
        pred.tipo = CEROS; pred.t0 = T; pred.len = (int) std::max<i64> (0, win.fin - T); pred.src = 0;
        E.modo = NADA;
        modos[(size_t) (win.i & 63)] = NADA;
        return;
    }
    if (T >= E.tTry)
    {
        if (seguir (E.tOn + (i64) (0.003 * fs), true, std::max (T - L, E.tOn), 0.0)) { E.modo = SIGUE; ++cta.escucha; }
        else E.tTry = T + (i64) (0.025 * fs);
        return;
    }
    // ¿es una nota que ya conozco? Con una vuelta y cuarto alcanza: el último cuarto contra el de una vuelta antes.
    // (Un semitono de diferencia ya da 21° por vuelta: no pasa el 0,97.)
    const i64 listo = std::max (E.tOn + (i64) (0.005 * fs), minimo());
    double mejorQ = -1.0, mejorPc = 0.0;
    for (int c = 0; c < nConocidos; ++c)
    {
        const double Pc = conocidos[(size_t) c];
        const int Pi = (int) std::lround (Pc), m = std::max ((int) (0.004 * fs), Pi / 4);
        if (T - m - Pi < listo) continue;
        const auto p = parecido (T - m, T - m - Pi, m);
        if (p.q > 0.97 && p.ra > 0.8 && p.ra < 1.25 && p.q > mejorQ) { mejorQ = p.q; mejorPc = Pc; }
    }
    if (mejorQ > 0.0 && seguir (0, false, std::max (T - L, E.tOn), mejorPc)) { E.modo = SIGUE; ++cta.rapida; }
}

void FaseAuto::paso (int anticipo, const FuenteBombeo& fuenteDelBombeo, bool cruce)
{
    if (N <= 0) return;
    const bool hayGolpe = iSig < nG && gkEn (iSig) + d <= T;
    if (! hayGolpe && resto != 0) return;
    L = std::max (0, anticipo);
    bombeo = &fuenteDelBombeo;
    conCruce = cruce;
    // La ventana del golpe anterior se puntúa apenas está entera (0,3 s después de su golpe), no cuando llega el siguiente: así
    // ese trabajo no cae en la misma muestra que decidir el golpe nuevo. Si el siguiente llega antes, se puntúa ahí.
    while (iSig < nG && gkEn (iSig) + d <= T)
    {
        if (porPuntuar >= 0) { puntuar (porPuntuar); porPuntuar = -1; }
        alGolpe (iSig);
        porPuntuar = iSig;
        ++iSig;
    }
    if (porPuntuar >= 0 && T >= gkEn (porPuntuar) + W + H) { puntuar (porPuntuar); porPuntuar = -1; }
    SKZ_CRONO (vigia);
    vigia();
    escuchar();
}
} // namespace skzb
