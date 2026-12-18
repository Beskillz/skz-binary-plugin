#include "Motor.h"

namespace skzb
{
namespace
{
    const double PI = juce::MathConstants<double>::pi;
    // El par de 90° del banco de pruebas (banco/pdn.json): dos caminos de cuatro pasa-todo de primer orden; el camino B queda
    // 90° atrás del A entre 20 y 500 Hz (error máximo 1,6°). No tiene latencia.
    const double POLOS_A[4] { 5.786814980167561, 43.75229163606913, 263.93101287250346, 9606.588990236125 };
    const double POLOS_B[4] { 4.194968260651715, 12.757130300477922, 111.9054924810726, 884.4193045418301 };
    double aDe (double f, double fs) { const double t = std::tan (PI * f / fs); return (t - 1.0) / (t + 1.0); }
    double kDe (double fs, double segundos) { return 1.0 - std::exp (-1.0 / (segundos * fs)); }
    double aDb (double num, double den) { return 10.0 * std::log10 (std::max (num, 1.0e-15) / std::max (den, 1.0e-15)); }
    double vuelta (double a) { return std::atan2 (std::sin (a), std::cos (a)); }
}

void Biquad::poner (bool pasaAltos, double fc, double fsm)
{
    const double w = 2.0 * PI * std::clamp (fc, 10.0, fsm * 0.45) / fsm, cs = std::cos (w), al = std::sin (w) / (2.0 * std::sqrt (0.5)), a0 = 1.0 + al;
    const double c1 = pasaAltos ? -(1.0 + cs) : 1.0 - cs, c0 = std::abs (c1) / 2.0;
    b0 = c0 / a0; b1 = c1 / a0; b2 = c0 / a0; a1 = -2.0 * cs / a0; a2 = (1.0 - al) / a0;
}

Motor::Motor()
{
    aTabla (formasDeFabrica()[0].p, tabla);
    for (auto& r : registro) r.store (0);
}

void Motor::preparar (double f)
{
    fs = f > 1000.0 ? f : 48000.0;
    Mlleno = juce::roundToInt (MARGEN * fs);
    Mprec = juce::roundToInt (MARGEN_PRECISION * fs);
    antS = ANTICIPO * fs;
    sepS = SEPARACION * fs;
    ventS = VENTANA_GOLPE * fs;
    for (auto& a : anilloB) a.assign ((size_t) NB, 0.0f);
    anilloK.assign ((size_t) NK, 0.0f);
    anilloKc.assign ((size_t) NK, 0.0f);
    histRap.assign ((size_t) (juce::roundToInt (0.003 * fs) + 2), 0.0);
    kRapA = kDe (fs, 0.0003); kRapS = kDe (fs, 0.008); kLenA = kDe (fs, 0.020); kLenS = kDe (fs, 0.120);
    decPico = std::exp (-1.0 / (4.0 * fs));
    kTh = kDe (fs, 0.080); kV = kDe (fs, 0.005); kPiso = kDe (fs, 0.010); kCorr = kDe (fs, 0.015); kTodo = kDe (fs, 0.010);
    pasoG = 1.0 / (0.005 * fs);
    pasoMix = 1.0 / (0.010 * fs);
    desvS = std::max (8, juce::roundToInt (0.008 * fs));
    saltoF = 0.02 * 48000.0 / fs;   // más del triple de lo que sube o baja, por muestra, la rampa más empinada que se puede pedir
    for (size_t c = 0; c < 2; ++c)
        for (size_t j = 0; j < 4; ++j) { pa[c][j].a = aDe (POLOS_A[j], fs); pb[c][j].a = aDe (POLOS_B[j], fs); }
    for (size_t j = 0; j < 4; ++j) { paA[j].a = aDe (POLOS_A[j], fs); pbA[j].a = aDe (POLOS_B[j], fs); }
    rampaAuto = std::max (1, (int) (0.005 * fs));
    {
        const juce::ScopedLock candado (llaveAuto);
        if (fa.lista() && faFs != fs)   // FASE AUTO ya estaba reservada: se rehace para esta frecuencia
        {
            autoLista.store (false, std::memory_order_release);
            fa.preparar (fs);
            faFs = fs;
            autoLista.store (true, std::memory_order_release);
        }
    }
    fcSuave = std::clamp ((double) aj.corte.load(), 40.0, 400.0);
    ponerCorte (fcSuave);
    reiniciar();
}

// La memoria de FASE AUTO (unos 12 MB a 48 kHz: diez segundos de bajo y de bombo) se reserva recién la primera vez que se
// prende, desde la ventana o al abrir el proyecto. Mientras tanto el hilo del audio no la toca (autoLista).
void Motor::prepararFaseAuto()
{
    const juce::ScopedLock candado (llaveAuto);
    if (fa.lista()) return;   // (si cambia la frecuencia, la rehace preparar)
    fa.preparar (fs);
    faFs = fs;
    autoLista.store (true, std::memory_order_release);
}

void Motor::soltarAuto()
{
    aThN = 0;
    if (aMix <= 0.0 && aMixN == 0) return;
    aMixDesde = aMix; aMixHasta = 0.0; aMixK = 0; aMixN = rampaAuto;
}

// Cuánto va a quedar del bajo (g) y de sus agudos (gh) en las horas t0, t0+paso… del reloj de FASE AUTO, que pueden ser de más
// adelante de lo que está saliendo: la misma cuenta del bombeo de procesar, con lo que se sabe en este bloque (el tempo, la
// forma y los disparos que ya llegaron). Se calcula cada 32 muestras (0,7 ms) y se une con rectas.
void Motor::ganancias (std::int64_t t0e, int cuantos, int paso, float* g, float* gh) const
{
    if (cuantos <= 0) return;
    paso = std::max (1, paso);
    const double p = piso, tm = tM;
    if (p >= 0.99999) { std::fill (g, g + cuantos, 1.0f); std::fill (gh, gh + cuantos, 1.0f); return; }   // no bombea
    const auto& P = pulso;
    auto deformar = [&P] (double u)
    {
        if (! P.hayPwm) return u;
        return u < P.medioPwm ? 0.5 * u / P.medioPwm : 0.5 + 0.5 * (u - P.medioPwm) / (1.0 - P.medioPwm);
    };
    auto fEn = [&] (juce::int64 tn) -> double   // tn: la hora nominal
    {
        if (P.dispara == DISPARA_TEMPO)
        {
            const double v = (P.ppq + (double) (tn - P.reloj) * P.porMuestra) / P.Lb + P.faseLfo;
            double u = 0.0, largo = P.Ls;
            if (P.swing > 0.001)
            {
                double par = 0.5 * v;
                par = 2.0 * (par - std::floor (par));
                if (par < P.parte1) { u = par / P.parte1; largo = P.parte1 * P.Ls; }
                else { u = (par - P.parte1) / (2.0 - P.parte1); largo = (2.0 - P.parte1) * P.Ls; }
            }
            else u = v - std::floor (v);
            const double falta = (1.0 - u) * largo;
            if (falta < antS)
            {
                const double fin = formaEn (deformar (std::max (0.0, 1.0 - antS / largo)), P.dSuave), cuanto = 1.0 - falta / antS;
                return fin + (P.f0 - fin) * (0.5 - 0.5 * std::cos (PI * cuanto));
            }
            return formaEn (deformar (u), P.dSuave);
        }
        // con el bombo o con notas: el último disparo que ya se conoce hasta esa hora, y el que le sigue (si ya llegó)
        bool hay = hayT0, haySig = false;
        juce::int64 tu = t0, sig = 0;
        for (int k = 0; k < disparos.cuantos; ++k)
        {
            const auto d = disparos.en (k);
            if (d <= tn) { tu = d; hay = true; }
            else { sig = d; haySig = true; break; }
        }
        double f = formaEn (deformar (hay ? std::min (1.0, (double) (tn - tu) / P.Ls) : 1.0), P.dSuave);
        if (haySig)
        {
            const double falta = (double) (sig - tn);
            if (falta < antS)
            {
                const double fin = formaEn (deformar (hay ? std::min (1.0, ((double) (sig - tu) - antS) / P.Ls) : 1.0), P.dSuave);
                f = fin + (P.f0 - fin) * (0.5 - 0.5 * std::cos (PI * (1.0 - falta / antS)));
            }
        }
        return f;
    };
    const int salto = 32;
    const juce::int64 base = (juce::int64) t0e + baseAuto;
    double fA = fEn (base);
    int j = 0;
    for (int x0 = 0; j < cuantos; x0 += salto)
    {
        const double fB = fEn (base + x0 + salto);
        for (; j < cuantos && j * paso < x0 + salto; ++j)
        {
            const double f = fA + (fB - fA) * (double) (j * paso - x0) / (double) salto, gg = p + (1.0 - p) * f;
            g[j] = (float) gg;
            gh[j] = (float) (1.0 + tm * (gg - 1.0));
        }
        fA = fB;
    }
}

void Motor::ponerCorte (double fc)
{
    for (size_t c = 0; c < 2; ++c)
    {
        lp1[c].poner (false, fc, fs); lp2[c].poner (false, fc, fs);
        hp1[c].poner (true, fc, fs); hp2[c].poner (true, fc, fs);
        lpK[c].poner (false, fc, fs);
        lpSeco[c].poner (false, fc, fs); lpMd[c].poner (false, fc, fs);
        lpMs[c].poner (false, fc, fs); lpMi[c].poner (false, fc, fs); lpMq[c].poner (false, fc, fs);
        lpA[c].poner (false, fc, fs);
        hpA[c].poner (true, fc, fs);
    }
}

void Motor::reiniciar()
{
    M = precisionPedida.load() ? Mprec : (sinMargenPedido.load() ? 0 : Mlleno);   // FASE AUTO en PRECISIÓN: 40 ms · a TEMPO, sin demora
    margenVivo.store (M);
    for (auto& a : anilloB) std::fill (a.begin(), a.end(), 0.0f);
    std::fill (anilloK.begin(), anilloK.end(), 0.0f);
    std::fill (anilloKc.begin(), anilloKc.end(), 0.0f);
    for (auto& b : lpA) b.limpiar();
    for (auto& b : hpA) b.limpiar();
    for (size_t j = 0; j < 4; ++j) { paA[j].limpiar(); pbA[j].limpiar(); }
    autoVivo = false;
    autoAdel = autoRetardo = 0;
    baseAuto = 0;
    aTh = aThDesde = aThDelta = aMix = aMixDesde = aMixHasta = 0.0;
    cA = 1.0; sA = 0.0;
    aThK = aThN = aMixK = aMixN = 0;
    vAm = vAx = vAy = 0.0;
    d0I = d0Q = 0.0; c0 = 1.0; s0 = 0.0;
    corrVivo = medidorVivo = false;
    autoModo.store (0, std::memory_order_relaxed);
    autoMezcla.store (0.0f, std::memory_order_relaxed);
    std::fill (histRap.begin(), histRap.end(), 0.0);
    for (size_t c = 0; c < 2; ++c)
    {
        lp1[c].limpiar(); lp2[c].limpiar(); hp1[c].limpiar(); hp2[c].limpiar(); lpK[c].limpiar(); lpSeco[c].limpiar(); lpMd[c].limpiar();
        lpMs[c].limpiar(); lpMi[c].limpiar(); lpMq[c].limpiar();
        for (size_t j = 0; j < 4; ++j) { pa[c][j].limpiar(); pb[c][j].limpiar(); }
    }
    reloj = 0;
    rap = len = pico = 0.0;
    ih = 0;
    ultimoGolpe = -1000000000;
    golpes.vaciar();
    disparos.vaciar();
    disparaAntes = -1;
    hayT0 = enRampa = false;
    t0 = 0;
    fUlt = 1.0;
    fSal = 1.0; desvio = 0.0; nDesvio = 0; hayF = false;
    dI = dQ = 0.0; cS = 1.0; sS = 0.0; cV = 1.0; sV = 0.0;
    ventana = false;
    vCol = -1; cN = 0; cG = 0.0; cGolpe = false;
    primero = true;
}

void Motor::ponerForma (const Tabla& t)
{
    const juce::SpinLock::ScopedLockType candado (llaveForma);
    tablaNueva = t;
    hayFormaNueva.store (true, std::memory_order_release);
}

bool Motor::tomarForma()
{
    if (! hayFormaNueva.load (std::memory_order_acquire)) return false;
    const juce::SpinLock::ScopedTryLockType candado (llaveForma);
    if (! candado.isLocked()) return false;   // la ventana la está escribiendo: se toma en el bloque que viene
    tabla = tablaNueva;
    suaveSucia = true;
    hayFormaNueva.store (false, std::memory_order_release);
    return true;
}

// La forma dibujada, promediada en una ventana de 3 ms («medio» es la mitad de esa ventana, en ciclos): un salto a pico pasa a
// ser una rampa de 3 ms y no hace clic. Se rehace solo cuando cambia la forma o el largo del ciclo. Fuera de los bordes la forma
// sigue con el valor de la punta.
void Motor::alisar (double medio)
{
    const double h = medio * (double) NT;   // la mitad de la ventana, en casillas de la tabla
    if (h < 0.01) { tablaSuave = tabla; return; }
    acum[0] = 0.0;
    for (int i = 1; i <= NT; ++i) acum[(size_t) i] = acum[(size_t) i - 1] + 0.5 * ((double) tabla[(size_t) i - 1] + (double) tabla[(size_t) i]);
    auto integral = [this] (double p)
    {
        if (p <= 0.0) return p * (double) tabla[0];
        if (p >= (double) NT) return acum[(size_t) NT] + (p - (double) NT) * (double) tabla[(size_t) NT];
        const int a = (int) p;
        const double fr = p - (double) a, va = (double) tabla[(size_t) a], vb = (double) tabla[(size_t) a + 1];
        return acum[(size_t) a] + fr * va + 0.5 * fr * fr * (vb - va);
    };
    for (int i = 0; i <= NT; ++i)
        tablaSuave[(size_t) i] = (float) ((integral ((double) i + h) - integral ((double) i - h)) / (2.0 * h));
}

// La forma dibujada (d > 0) se lee promediada.
double Motor::formaEn (double x, double d) const { return deTabla (d > 0.0 ? tablaSuave : tabla, x); }

bool Motor::sacarGolpe (Golpe& g)
{
    if (fifo.getNumReady() <= 0) return false;
    const auto ambito = fifo.read (1);
    if (ambito.blockSize1 > 0) g = medidos[(size_t) ambito.startIndex1];
    else if (ambito.blockSize2 > 0) g = medidos[(size_t) ambito.startIndex2];
    else return false;
    return true;
}

void Motor::abrirVentana (juce::int64 t)
{
    ventana = true;
    vInicio = t;
    vN = 0;
    vA = vD0 = vKD0 = vD1 = vKD1 = vB11 = vB22 = vB12 = vC = vS = vDI = vDQ = 0.0;
    vAm = vAx = vAy = 0.0;
}

// Terminó la ventana de un golpe: cómo sumaron el bombo y el bajo en los graves, y qué giro habría dado lo mejor.
void Motor::cerrarVentana()
{
    if (! ventana) return;
    ventana = false;
    Golpe gp;
    const double nn = (double) std::max (1, vN);
    gp.vale = vN > (int) (0.02 * fs) && vA / nn > 1.0e-7 && vD0 / nn > 1.0e-8;
    if (gp.vale)
    {
        gp.antes = (float) std::clamp (aDb (vA + vD0 + 2.0 * vKD0, vA + vD0), -40.0, 6.0);
        gp.ahora = (float) std::clamp (aDb (vA + vD1 + 2.0 * vKD1, vA + vD1), -40.0, 6.0);
        double eM = -1.0, thM = 0.0;
        for (int a = 0; a < 360; ++a)
        {
            const double th = (double) (a - 180) * PI / 180.0, c = std::cos (th), s = std::sin (th);
            const double e = vA + c * c * vB11 + s * s * vB22 - 2.0 * c * s * vB12 + 2.0 * c * vC - 2.0 * s * vS;
            if (e > eM) { eM = e; thM = th; }
        }
        const double c = std::cos (thM), s = std::sin (thM);
        gp.mejor = (float) std::clamp (aDb (eM, vA + c * c * vB11 + s * s * vB22 - 2.0 * c * s * vB12), -40.0, 6.0);
        gp.conviene = (float) (vuelta (thM - std::atan2 (-vDQ, vDI)) * 180.0 / PI);   // contra el cero del GIRO: lo que sale con el GIRO en 0
    }
    if (autoVivo)   // FASE AUTO: cómo decidió este golpe, qué parte de la ventana estuvo girado y cuánto
    {
        gp.autoModo = (int) fa.modoDelGolpeEn (vInicio - baseAuto);
        gp.autoParte = (float) (vAm / nn);
        gp.autoGrados = vAm > 1.0e-9 ? (float) (std::atan2 (vAy, vAx) * 180.0 / PI) : 0.0f;
    }
    const auto ambito = fifo.write (1);
    if (ambito.blockSize1 > 0) medidos[(size_t) ambito.startIndex1] = gp;
    else if (ambito.blockSize2 > 0) medidos[(size_t) ambito.startIndex2] = gp;
}

void Motor::volcarColumna()
{
    if (cN > 0 && vCol >= 0)
    {
        const auto j = (size_t) vCol;
        visor.kMin[j].store (cKmin, std::memory_order_relaxed); visor.kMax[j].store (cKmax, std::memory_order_relaxed);
        visor.aMin[j].store (cAmin, std::memory_order_relaxed); visor.aMax[j].store (cAmax, std::memory_order_relaxed);
        visor.dMin[j].store (cDmin, std::memory_order_relaxed); visor.dMax[j].store (cDmax, std::memory_order_relaxed);
        visor.g[j].store ((float) (cG / (double) cN), std::memory_order_relaxed);
        visor.golpe[j].store (cGolpe, std::memory_order_relaxed);
    }
    cN = 0;
    cG = 0.0;
    cGolpe = false;
}

void Motor::procesar (float* const* ch, int nCh, const float* bombo, int n, const Tiempo& tp, const int* midi, int nMidi, bool apagado)
{
    if (n <= 0 || nCh <= 0 || anilloK.empty()) return;
    nCh = std::min (nCh, 2);
    if (tomarForma()) forzarDesvio = true;
    retardo = retardoPedido.load (std::memory_order_relaxed);
    const int dispara = aj.dispara.load (std::memory_order_relaxed);
    if (dispara != disparaAntes) { disparos.vaciar(); hayT0 = false; enRampa = false; disparaAntes = dispara; forzarDesvio = true; }
    const bool manual = aj.manual.load (std::memory_order_relaxed);
    const bool todo = aj.todo.load (std::memory_order_relaxed);
    const double bpm = tp.bpm > 20.0 && tp.bpm < 999.0 ? tp.bpm : 120.0;
    const double porMuestra = bpm / (60.0 * fs);                       // negras por muestra
    const double Lb = negrasDeRitmo (aj.ritmo.load (std::memory_order_relaxed), tp.num, tp.den, aj.ritmoTipo.load (std::memory_order_relaxed));
    const double Ls = Lb / porMuestra;                                  // el ciclo de la forma, en muestras
    const double suave = std::clamp ((double) aj.suave.load (std::memory_order_relaxed), 0.0, 1.0);
    // el LFO: dónde arranca el ciclo, el swing (el primer ciclo de cada par se lleva más tiempo) y el largo (PWM: la primera
    // mitad de la forma ocupa más o menos que medio ciclo)
    const double faseLfo = std::clamp ((double) aj.fase.load (std::memory_order_relaxed), 0.0, 1.0);
    const double swing = std::clamp ((double) aj.swing.load (std::memory_order_relaxed), 0.0, 1.0);
    const double parte1 = 1.0 + 0.5 * swing;
    const double pwm = std::clamp ((double) aj.pwm.load (std::memory_order_relaxed), -1.0, 1.0), medioPwm = 0.5 + 0.45 * pwm;
    const bool hayPwm = std::abs (pwm) > 0.001;
    // La ventana que promedia la forma (SUAVE), en partes del ciclo. Con LARGO y con swing hay tramos que pasan más rápido: la
    // ventana se agranda lo mismo, así un salto a pico tampoco hace clic ahí.
    const double apuro = (hayPwm ? 0.5 / std::min (medioPwm, 1.0 - medioPwm) : 1.0) * (dispara == DISPARA_TEMPO && swing > 0.001 ? 1.0 / (2.0 - parte1) : 1.0);
    const double dSuave = manual ? std::min (0.1, (SUAVE_MIN + suave * (SUAVE_MAX - SUAVE_MIN)) * fs / Ls * apuro) : 0.0;
    auto deformar = [hayPwm, medioPwm] (double u)
    {
        if (! hayPwm) return u;
        return u < medioPwm ? 0.5 * u / medioPwm : 0.5 + 0.5 * (u - medioPwm) / (1.0 - medioPwm);
    };
    if (manual && (suaveSucia || std::abs (dSuave - suaveHecho) > 0.02 * dSuave))
    {
        alisar (dSuave);
        suaveHecho = dSuave;
        suaveSucia = false;
    }
    {
        // ¿se tocó algo desde el bloque anterior (ritmo, tresillo, de PRESET a dibujada, fase, swing, largo, suave)?
        const int ritmoHoy = aj.ritmo.load (std::memory_order_relaxed), tipoHoy = aj.ritmoTipo.load (std::memory_order_relaxed), manualHoy = manual ? 1 : 0;
        if (ritmoHoy != ritmoAntes || tipoHoy != tipoAntes || manualHoy != manualAntes || faseLfo != faseAntes || swing != swingAntes || pwm != pwmAntes || suave != suaveAntes)
            forzarDesvio = true;
        ritmoAntes = ritmoHoy; tipoAntes = tipoHoy; manualAntes = manualHoy;
        faseAntes = faseLfo; swingAntes = swing; pwmAntes = pwm; suaveAntes = suave;
    }
    const double f0 = formaEn (0.0, dSuave);
    const double baja = std::clamp ((double) aj.baja.load (std::memory_order_relaxed), 0.0, 1.0);
    const double pisoObj = std::pow (10.0, -(double) PISO_DB * baja / 20.0);
    const double giroDeg = std::clamp ((double) aj.giro.load (std::memory_order_relaxed), -180.0, 180.0);
    // FASE AUTO: prendida, con su memoria lista y sin estar apagado desde el DAW. Con ella el GIRO a mano no se usa.
    const bool autoPide = aj.autoFase.load (std::memory_order_relaxed) && ! apagado && autoLista.load (std::memory_order_acquire) && faFs == fs;
    const double cuantoA = std::clamp ((double) aj.autoCuanto.load (std::memory_order_relaxed), 0.0, 1.0);
    const bool giroPuesto = ! autoPide && std::abs (giroDeg) > 0.05;
    const double cosGo = std::cos (giroDeg * PI / 180.0), sinGo = std::sin (giroDeg * PI / 180.0);
    // (sin margen no hay de dónde adelantar el bajo: ahí solo se lo puede atrasar)
    const double corrObj = std::max (-(double) M, std::round (std::clamp ((double) aj.correr.load (std::memory_order_relaxed), -(double) CORRER_MAX, (double) CORRER_MAX) * 0.001 * fs));
    const bool activo = ! apagado && (baja > 0.0005 || giroPuesto || corrObj != 0.0);
    const double umbral = std::clamp ((double) aj.umbral.load (std::memory_order_relaxed), 0.02, 0.95);
    const double fc = std::clamp ((double) aj.corte.load (std::memory_order_relaxed), 40.0, 400.0);
    if (std::abs (fc - fcSuave) > 0.01)
    {
        fcSuave += (fc - fcSuave) * std::min (1.0, (double) n / (0.02 * fs));
        if (std::abs (fc - fcSuave) < 0.05) fcSuave = fc;
        ponerCorte (fcSuave);
    }
    if (primero)   // arranca ya en su lugar, sin rampas
    {
        primero = false;
        piso = pisoObj; tM = todo ? 1.0 : 0.0; mixP = activo ? 1.0 : 0.0; mG = giroPuesto ? 1.0 : 0.0;
        cosG = cosGo; sinG = sinGo; corrSuave = corrObj;
        cV = cS * cosG - sS * sinG; sV = sS * cosG + cS * sinG;
    }
    if (tp.sonando) ppqLibre = tp.ppq;
    const double ppqBloque = ppqLibre;
    const int LAT = M + retardo;
    {   // lo de este bloque que hace falta para saber cuánto va a quedar del bajo más adelante (ganancias)
        pulso.dispara = dispara; pulso.Lb = Lb; pulso.Ls = Ls; pulso.faseLfo = faseLfo; pulso.swing = swing; pulso.parte1 = parte1;
        pulso.medioPwm = medioPwm; pulso.hayPwm = hayPwm; pulso.dSuave = dSuave; pulso.f0 = f0; pulso.ppq = ppqBloque;
        pulso.porMuestra = porMuestra; pulso.reloj = reloj; pulso.LAT = LAT;
    }
    // FASE AUTO mira lo que ya llegó: el bombo y el bajo de la hora s − retardo (M muestras antes de que salgan). Si el bajo va
    // adelantado a mano (CORRER para atrás), lo que va a salir con cada golpe se conoce eso más tarde: el anticipo se achica.
    {
        const int adel = autoPide ? (int) std::ceil (std::max (0.0, -std::min (corrObj, corrSuave))) : 0;
        if (autoPide && (! autoVivo || adel != autoAdel || retardo != autoRetardo))
        {
            fa.reiniciar();
            for (auto& b : lpA) b.limpiar();
            for (auto& b : hpA) b.limpiar();
            for (size_t j = 0; j < 4; ++j) { paA[j].limpiar(); pbA[j].limpiar(); }
            autoVivo = true;
            autoAdel = adel;
            autoRetardo = retardo;
            baseAuto = reloj - retardo - adel;   // la hora nominal de la primera muestra que le entra
            soltarAuto();
        }
        else if (! autoPide && autoVivo)
        {
            autoVivo = false;
            soltarAuto();
        }
    }
    const double negrasVisor = std::max (Lb, 4.0);
    const int nHist = (int) histRap.size();
    int im = 0;
    float picoK = 0.0f, picoB = 0.0f;
    double xUlt = 1.0, gUlt = 1.0, posUlt = 0.0;
    juce::int64 pag = paginaAntes;
    bool huboGolpe = false, huboDisparo = false;

    for (int i = 0; i < n; ++i)
    {
        const juce::int64 s = reloj + i;
        const juce::int64 tau = s - LAT;                                // la hora de lo que sale ahora

        // ── el bombo: dónde empieza cada golpe (la envolvente rápida le saca RAZON_BOMBO veces a la lenta)
        const double kf = bombo != nullptr ? (double) bombo[i] : 0.0;
        {
            const double ax = std::abs (kf);
            picoK = std::max (picoK, (float) ax);
            rap += (ax - rap) * (ax > rap ? kRapA : kRapS);
            len += (ax - len) * (ax > len ? kLenA : kLenS);
            pico = std::max (rap, pico * decPico);
            ih = (ih + 1) % nHist;
            histRap[(size_t) ih] = rap;
            const juce::int64 tk = s - retardo;                         // la hora de esta muestra del bombo
            if (rap > RAZON_BOMBO * len + 1.0e-9 && rap > umbral * pico && rap > 0.003 && (double) (tk - ultimoGolpe) >= sepS)
            {
                int j = 0;   // retrocede hasta donde empezó a subir (como mucho 3 ms)
                while (j < nHist - 2)
                {
                    const double a = histRap[(size_t) ((ih - j + nHist) % nHist)], b = histRap[(size_t) ((ih - j - 1 + 2 * nHist) % nHist)];
                    if (! (b < a && b > 0.05 * rap)) break;
                    ++j;
                }
                ultimoGolpe = tk;
                const juce::int64 tg = tk - j;
                golpes.poner (tg);
                if (autoVivo) fa.golpe (tg - baseAuto);
                if (dispara == DISPARA_BOMBO) { disparos.poner (tg); huboDisparo = true; }
                const int r = nRegistro.load (std::memory_order_relaxed);
                registro[(size_t) (r % 64)].store (tg, std::memory_order_relaxed);
                nRegistro.store (r + 1, std::memory_order_release);
                huboGolpe = true;
            }
        }
        anilloK[(size_t) (s & (NK - 1))] = (float) lpK[1].paso (lpK[0].paso (kf));
        anilloKc[(size_t) (s & (NK - 1))] = (float) kf;

        // ── las notas MIDI
        while (im < nMidi && midi[im] <= i)
        {
            if (dispara == DISPARA_MIDI) { disparos.poner (s); huboDisparo = true; }
            ++im;
        }

        // ── el bajo entra a la demora y sale el de hace LAT muestras (seco) y el corrido (el que se procesa)
        const auto w = (size_t) (s & (NB - 1));
        const auto rd = (size_t) ((s - LAT) & (NB - 1));
        corrSuave += (corrObj - corrSuave) * kCorr;
        if (std::abs (corrObj - corrSuave) < 0.002) corrSuave = corrObj;
        const double lugar = (double) (s - LAT) - corrSuave;
        const auto i0 = (juce::int64) std::floor (lugar);
        const double fr = lugar - (double) i0;
        double lo[2] {}, hi[2] {}, I[2] {}, Q[2] {};
        float xd[2] {};
        double xsC[2] {};                                               // el bajo entero, corrido lo que diga CORRER
        // (FASE AUTO: el mismo bajo corrido, pero el de la hora s − retardo: lo que va a salir dentro de M muestras)
        double xa = 0.0, frA = 0.0;
        juce::int64 iA = 0;
        if (autoVivo)
        {
            const double lugarA = (double) (s - retardo - autoAdel) - corrSuave;
            iA = (juce::int64) std::floor (lugarA);
            frA = lugarA - (double) iA;
        }
        for (int c = 0; c < nCh; ++c)
        {
            auto& an = anilloB[(size_t) c];
            const float entra = ch[c][i];
            an[w] = entra;
            picoB = std::max (picoB, std::abs (entra));
            if (autoVivo)
            {
                double v = (double) an[(size_t) (iA & (NB - 1))];
                if (frA > 0.0) v += ((double) an[(size_t) ((iA + 1) & (NB - 1))] - v) * frA;
                xa += v;
            }
            xd[c] = an[rd];
            double xs = (double) an[(size_t) (i0 & (NB - 1))];
            if (fr > 0.0) xs += ((double) an[(size_t) ((i0 + 1) & (NB - 1))] - xs) * fr;
            xsC[c] = xs;
            const auto cc = (size_t) c;
            lo[c] = lp2[cc].paso (lp1[cc].paso (xs));
            hi[c] = hp2[cc].paso (hp1[cc].paso (xs));
            double a = lo[c], b = lo[c];
            for (size_t j = 0; j < 4; ++j) { a = pa[cc][j].paso (a); b = pb[cc][j].paso (b); }
            I[c] = a;
            Q[c] = b;
        }
        const double medio = nCh > 1 ? 0.5 : 1.0;
        const double loM = (lo[0] + lo[1]) * medio, IM = (I[0] + I[1]) * medio, QM = (Q[0] + Q[1]) * medio;

        // ── FASE AUTO: le entra lo que ya llegó (en mono, por el mismo cruce y el mismo par de 90°) y decide
        if (autoVivo)
        {
            const double b = xa * medio;
            const double gr = lpA[1].paso (lpA[0].paso (b)), ag = hpA[1].paso (hpA[0].paso (b));
            double ia = gr, qa = gr;
            for (size_t j = 0; j < 4; ++j) { ia = paA[j].paso (ia); qa = pbA[j].paso (qa); }
            fa.entra (anilloKc[(size_t) ((s - autoAdel) & (NK - 1))], (float) b, (float) ag, (float) gr, (float) ia, (float) qa);
            fa.paso (M - autoAdel, *this, mixP * (1.0 - tM) >= 0.5);   // con BAJA: TODO lo que no gira sale entero, sin pasar por el cruce
        }

        // ── el giro: I·cos θ − Q·sin θ. θ = el que deja el bajo como entró + lo que pidió el usuario. Se alisa el vector, no el ángulo.
        dI += (loM * IM - dI) * kTh;
        dQ += (loM * QM - dQ) * kTh;
        // (c0, s0): el giro que deja el bajo como ENTRA. El cruce atrasa los graves (62° a 55 Hz con el corte en 150) y este giro
        // lo deshace para la nota que suena. Se sigue igual que (cS, sS), que es el que los deja como salen del cruce.
        const double xsM = (xsC[0] + xsC[1]) * medio;
        d0I += (xsM * IM - d0I) * kTh;
        d0Q += (xsM * QM - d0Q) * kTh;
        if ((s & 7) == 0)   // los dos giros se mueven despacio (80 ms): se llevan a largo 1 una vez cada 8 muestras
        {
            const double nS = std::sqrt (dI * dI + dQ * dQ), n0 = std::sqrt (d0I * d0I + d0Q * d0Q);
            if (nS > 1.0e-14) { cS = dI / nS; sS = -dQ / nS; }
            if (n0 > 1.0e-14) { c0 = d0I / n0; s0 = -d0Q / n0; }
        }
        // El cero del GIRO es lo que sale con el GIRO en 0: con BAJA: GRAVES, los graves del cruce (como hasta la 0.2.2); con TODO,
        // el bajo como entra (0.3.0: ahí ya no pasa por el cruce). Así, salir de 0 no pega un salto.
        const double ceroC = c0 + (1.0 - tM) * (cS - c0), ceroS = s0 + (1.0 - tM) * (sS - s0);
        cosG += (cosGo - cosG) * kV;
        sinG += (sinGo - sinG) * kV;
        cV += (ceroC * cosG - ceroS * sinG - cV) * kV;
        sV += (ceroS * cosG + ceroC * sinG - sV) * kV;
        mG = giroPuesto ? std::min (1.0, mG + pasoG) : std::max (0.0, mG - pasoG);
        double loS[2] { lo[0], lo[1] };
        if (mG > 0.0)
        {
            const double nv = std::sqrt (cV * cV + sV * sV);
            const double c1 = nv > 1.0e-9 ? cV / nv : 1.0, s1 = nv > 1.0e-9 ? sV / nv : 0.0;
            for (int c = 0; c < nCh; ++c) loS[c] = lo[c] + mG * ((I[c] * c1 - Q[c] * s1) - lo[c]);
        }
        const double loSM = (loS[0] + loS[1]) * medio;

        // ── el bombeo: por dónde va el ciclo de la forma y cuánto queda del bajo
        const double ppq = ppqBloque + (double) (i - LAT) * porMuestra;
        double x = 1.0, f = 1.0;
        if (dispara == DISPARA_TEMPO)
        {
            const double v = ppq / Lb + faseLfo;
            double u = 0.0, largo = Ls;                                 // por dónde va este ciclo (de 0 a 1) y cuánto dura, en muestras
            if (swing > 0.001)
            {
                double par = 0.5 * v;
                par = 2.0 * (par - std::floor (par));                   // por dónde va el par de ciclos, de 0 a 2
                if (par < parte1) { u = par / parte1; largo = parte1 * Ls; }
                else { u = (par - parte1) / (2.0 - parte1); largo = (2.0 - parte1) * Ls; }
            }
            else u = v - std::floor (v);
            x = deformar (u);
            const double falta = (1.0 - u) * largo;
            if (falta < antS)
            {
                const double fin = formaEn (deformar (std::max (0.0, 1.0 - antS / largo)), dSuave), cuanto = 1.0 - falta / antS;
                f = fin + (f0 - fin) * (0.5 - 0.5 * std::cos (PI * cuanto));
            }
            else f = formaEn (x, dSuave);
        }
        else
        {
            while (! disparos.vacia() && disparos.frente() <= tau)
            {
                const auto t = disparos.sacar();
                if (hayT0) visor.cicloFin.store ((float) std::min (1.0, (double) (t - t0) / Ls), std::memory_order_relaxed);
                t0 = t;
                hayT0 = true;
                enRampa = false;
            }
            x = deformar (hayT0 ? std::min (1.0, (double) (tau - t0) / Ls) : 1.0);
            f = formaEn (x, dSuave);
            if (! disparos.vacia())
            {
                const double falta = (double) (disparos.frente() - tau);
                if (falta < antS)   // el anticipo: baja con medio coseno y llega abajo justo con el golpe
                {
                    if (! enRampa)
                    {
                        enRampa = true;
                        if (falta > antS - 1.0)
                        {
                            rampaDur = antS;
                            rampaFin = formaEn (deformar (hayT0 ? std::min (1.0, ((double) (disparos.frente() - t0) - antS) / Ls) : 1.0), dSuave);
                        }
                        else { rampaDur = falta + 1.0; rampaFin = fUlt; }   // el golpe se encontró tarde: baja desde donde estaba
                    }
                    const double u = 1.0 - falta / rampaDur;
                    f = rampaFin + (f0 - rampaFin) * (0.5 - 0.5 * std::cos (PI * u));
                }
            }
        }
        fUlt = f;
        // Un cambio de forma, de ritmo o de disparo con el tema sonando (o un salto del tema) dejaría un escalón, que suena a clic:
        // se llega al valor nuevo en 8 ms. Mientras no haya un salto de verdad, esto no toca nada.
        if (nDesvio > 0) f += desvio * (0.5 - 0.5 * std::cos (PI * (double) nDesvio / (double) desvS));
        if (hayF && (std::abs (f - fSal) > saltoF || (forzarDesvio && std::abs (f - fSal) > 1.0e-5)))
        {
            desvio = fSal - fUlt;
            nDesvio = desvS;
            f = fSal;
        }
        else if (nDesvio > 0) --nDesvio;
        forzarDesvio = false;
        fSal = f;
        hayF = true;
        piso += (pisoObj - piso) * kPiso;
        const double g = piso + (1.0 - piso) * f;
        {
            const double tObj = todo ? 1.0 : 0.0;
            tM += (tObj - tM) * kTodo;
            if (std::abs (tObj - tM) < 1.0e-6) tM = tObj;   // llega: con TODO sale el bajo entero, exacto
        }
        const double gh = 1.0 + tM * (g - 1.0);

        // ── FASE AUTO: las rampas de 5 ms hacia el giro que decidió (por el arco más corto) o de vuelta al seco. Cada una
        // empieza en la hora que pidió, contada sobre lo que sale.
        if (aMixN > 0)
        {
            ++aMixK;
            aMix = aMixK >= aMixN ? aMixHasta : aMixDesde + (aMixHasta - aMixDesde) * (0.5 - 0.5 * std::cos (PI * (double) aMixK / (double) aMixN));
            if (aMixK >= aMixN) aMixN = 0;
        }
        if (aThN > 0)
        {
            ++aThK;
            aTh = aThDesde + aThDelta * (aThK >= aThN ? 1.0 : 0.5 - 0.5 * std::cos (PI * (double) aThK / (double) aThN));
            if (aThK >= aThN) { aTh = vuelta (aTh); aThN = 0; }
            cA = std::cos (aTh); sA = std::sin (aTh);
        }
        if (autoVivo)
        {
            FaseAuto::Evento ev;
            const juce::int64 sale = tau - baseAuto;
            while (fa.sacar (sale, ev))
            {
                if (ev.giro)
                {
                    if (aMix <= 0.0 && aMixN == 0) { aTh = ev.th; aThN = 0; cA = std::cos (aTh); sA = std::sin (aTh); }   // desde el seco: no hay nada que barrer
                    else { aThDesde = aTh; aThDelta = vuelta (ev.th - aTh); aThK = 0; aThN = std::max (1, ev.largo); }
                    aMixDesde = aMix; aMixHasta = 1.0; aMixK = 0; aMixN = std::max (1, ev.largo);
                }
                else { aMixDesde = aMix; aMixHasta = 0.0; aMixK = 0; aMixN = std::max (1, ev.largo); }
            }
        }
        // ── la salida
        mixP = activo ? std::min (1.0, mixP + pasoMix) : std::max (0.0, mixP - pasoMix);
        // 0.3.0: con BAJA: TODO y el GIRO en 0 no hace falta partir el bajo en graves y agudos
        // (bajan lo mismo): sale el bajo entero, corrido lo que diga CORRER, por el bombeo. Hasta la 0.2.2 pasaba siempre por el
        // cruce, que atrasa los graves (unos 60° en 55 Hz con el corte en 150): el plugin le corría la fase al bajo sin que nadie se
        // lo pidiera. Con GRAVES, o girando (a mano o FASE AUTO), el cruce hace falta y se sigue usando.
        const double wD = tM * (1.0 - mG);       // cuánto de lo que sale (sin FASE AUTO) va directo
        const double mixX = mixP * (1.0 - wD);   // …y cuánto pasa por el cruce
        // El giro «neutro»: el que deja la fundamental como sale sin FASE AUTO. Con el bombeo andando lo que sale son los graves
        // del cruce (cS, sS). Sin nada andando sale el bajo intacto, y el cruce solo ya corre la fase (62° a 55 Hz): ahí el
        // neutro es el que deja el bajo como ENTRA (c0, s0), que se sigue igual que el otro.
        const double cNe = c0 + mixX * (cS - c0), sNe = s0 + mixX * (sS - s0);
        // cuánto gira (de 0 a 100 %): del neutro al ángulo que pidió FASE AUTO
        double cE = cA, sE = sA;
        if (aMix > 0.0 && cuantoA < 0.999)
        {
            const double seco = std::atan2 (sNe, cNe), th = seco + cuantoA * vuelta (aTh - seco);
            cE = std::cos (th); sE = std::sin (th);
        }
        double saleM = 0.0;
        for (int c = 0; c < nCh; ++c)
        {
            double y = loS[c] * g + hi[c] * gh;
            if (wD > 0.0)   // directo: el bajo entero por el bombeo
            {
                const double yd = xsC[c] * g;
                y = wD >= 1.0 ? yd : y + wD * (yd - y);
            }
            ch[c][i] = mixP <= 0.0 ? xd[c] : (float) (mixP >= 1.0 ? y : (double) xd[c] + mixP * (y - (double) xd[c]));
            if (aMix > 0.0)   // FASE AUTO: de lo que salía (el seco de verdad, o el bombeo) a los graves girados
            {
                const double yA = (I[c] * cE - Q[c] * sE) * g + hi[c] * gh, antes = (double) ch[c][i];
                ch[c][i] = (float) (antes + aMix * (yA - antes));
            }
            saleM += (double) ch[c][i];
        }

        // ── el medidor: desde cada golpe, 0,3 s (o hasta el golpe que sigue)
        const double kd = (double) anilloK[(size_t) ((s - M) & (NK - 1))];
        // El medidor corre solo si hay bombo (hasta 4 s después del último golpe): sin bombo no hay nada que medir, y son ocho
        // filtros por muestra. Cuando el bombo vuelve arranca de cero: el primer golpe después de un silencio se mide con un pelo
        // de error.
        const bool mide = (double) (s - retardo - ultimoGolpe) < 4.0 * fs;
        if (mide && ! medidorVivo)
        {
            for (size_t c = 0; c < 2; ++c) { lpSeco[c].limpiar(); lpMs[c].limpiar(); lpMi[c].limpiar(); lpMq[c].limpiar(); lpMd[c].limpiar(); }
            corrVivo = false;
        }
        medidorVivo = mide;
        double secoM = 0.0, saleLo = 0.0, mI = 0.0, mQ = 0.0;
        if (mide)
        {
        // Los graves como salen de verdad, en dos partes: lo que sale sin tocar (con la fase con la que entró: es secoM) y lo que
        // sale por el cruce, girado o no (el cruce lo atrasa: unos 55° en 50 Hz con el corte en 150). Esa parte, y las dos
        // mitades a 90° con las que se arma cualquier giro, pasan por el mismo filtro que el bombo (kd): se compara el bombo con
        // lo que sale, que es lo que mide el banco por afuera. Hasta la 0.2.2 se comparaba con los graves sin ese filtro, y el
        // medidor y «conviene» quedaban corridos lo que atrasa el cruce.
            // (el bajo entero como sale directo: si CORRER no está en 0 va corrido, y sus graves se filtran aparte)
            const bool corrido = corrObj != 0.0 || corrSuave != 0.0;
            if (corrido && ! corrVivo) lpMd = lpSeco;   // hasta acá las dos venían iguales
            corrVivo = corrido;
            secoM = lpSeco[1].paso (lpSeco[0].paso (((double) xd[0] + (double) xd[1]) * medio));
            const double dirM = corrido ? lpMd[1].paso (lpMd[0].paso (xsM)) : secoM;
            const double enteroM = (1.0 - aMix) * (1.0 - mixX) * dirM;
            const double cruceM = (1.0 - aMix) * mixX * loSM + aMix * (IM * cE - QM * sE);
            saleLo = enteroM * g + lpMs[1].paso (lpMs[0].paso (cruceM * g));
            mI = lpMi[1].paso (lpMi[0].paso (IM * g));
            mQ = lpMq[1].paso (lpMq[0].paso (QM * g));
        }
        bool golpeAhora = false;
        while (! golpes.vacia() && golpes.frente() <= tau)
        {
            cerrarVentana();
            abrirVentana (golpes.sacar());
            golpeAhora = true;
        }
        if (ventana)
        {
            const double b0 = secoM * g, ii = IM * g, qq = QM * g;
            const double bn = ((1.0 - tM) * loM + tM * xsM) * g;   // lo que sale con el GIRO en 0: el cero contra el que se dice «conviene»
            vA += kd * kd;
            vD0 += b0 * b0; vKD0 += kd * b0;
            vD1 += saleLo * saleLo; vKD1 += kd * saleLo;
            vB11 += mI * mI; vB22 += mQ * mQ; vB12 += mI * mQ; vC += kd * mI; vS += kd * mQ;
            vDI += bn * ii; vDQ += bn * qq;
            if (aMix > 0.0)   // FASE AUTO: cuánto de la ventana estuvo girado y cuántos grados, contra el bajo como entra
            {
                vAm += aMix;
                vAx += aMix * (cE * cNe + sE * sNe);
                vAy += aMix * (sE * cNe - cE * sNe);
            }
            if (++vN >= (int) ventS) cerrarVentana();
        }

        // ── el visor: una pantalla que se llena de izquierda a derecha
        {
            double pos = 0.0;
            bool escribe = true;
            if (manual)   // un ciclo de la forma a lo ancho, desde el último disparo
            {
                pos = x;
                escribe = dispara == DISPARA_TEMPO || (hayT0 && (double) (tau - t0) < Ls);
            }
            else
            {
                const double v = ppq / negrasVisor, e = std::floor (v);
                pos = v - e;
                pag = (juce::int64) e;
            }
            if (escribe)
            {
                const int col = std::min (NC - 1, (int) (pos * (double) NC));
                if (col != vCol) { volcarColumna(); vCol = col; }
                // el bombo (sus graves), la pista como entra y como sale: enteras, no solo los graves, que es lo que se escucha bajar
                const float k32 = (float) kd, a32 = (float) (((double) xd[0] + (double) xd[1]) * medio), d32 = (float) (saleM * medio);
                if (cN == 0) { cKmin = cKmax = k32; cAmin = cAmax = a32; cDmin = cDmax = d32; }
                else
                {
                    cKmin = std::min (cKmin, k32); cKmax = std::max (cKmax, k32);
                    cAmin = std::min (cAmin, a32); cAmax = std::max (cAmax, a32);
                    cDmin = std::min (cDmin, d32); cDmax = std::max (cDmax, d32);
                }
                cG += g;
                ++cN;
                if (golpeAhora) cGolpe = true;
            }
            else if (cN > 0) { volcarColumna(); vCol = -1; }
            posUlt = pos;
        }
        {   // la velocidad del ciclo, para el cursor de la ventana (la vuelta al principio no cuenta: se queda con la que traía)
            const double d = x - xAntes;
            if (d >= 0.0 && d < 0.5) dxUlt = d;
            xAntes = x;
        }
        xUlt = x;
        gUlt = g;
    }

    reloj += n;
    ppqLibre = ppqBloque + (double) n * porMuestra;
    paginaAntes = pag;
    visor.pos.store ((float) posUlt, std::memory_order_relaxed);
    visor.gan.store ((float) gUlt, std::memory_order_relaxed);
    {   // Por dónde va el ciclo, a qué velocidad y cuándo se anotó: van juntos. La ventana mira «serie» antes y después de leerlos:
        // si está impar o cambió en el medio, vuelve a leer (así no mezcla lo de un bloque con lo del siguiente).
        const double ahoraMs = juce::Time::getMillisecondCounterHiRes();
        periodo.bloque (ahoraMs);
        visor.serie.fetch_add (1, std::memory_order_acq_rel);
        visor.x.store ((float) xUlt, std::memory_order_relaxed);
        visor.vel.store ((float) (dxUlt * fs), std::memory_order_relaxed);
        visor.periodoMs.store ((float) periodo.ms, std::memory_order_relaxed);
        visor.msX.store (ahoraMs, std::memory_order_relaxed);
        visor.serie.fetch_add (1, std::memory_order_release);
    }
    visor.negras.store ((float) negrasVisor, std::memory_order_relaxed);
    visor.compas.store ((float) negrasDeRitmo (3, tp.num, tp.den), std::memory_order_relaxed);
    visor.num.store (tp.num > 0 ? tp.num : 4, std::memory_order_relaxed);
    visor.den.store (tp.den > 0 ? tp.den : 4, std::memory_order_relaxed);
    visor.pagina.store (pag, std::memory_order_relaxed);
    visor.ciclo.store (manual, std::memory_order_relaxed);
    visor.sonando.store (tp.sonando, std::memory_order_relaxed);
    nivelBombo.store (picoK, std::memory_order_relaxed);
    nivelBajo.store (picoB, std::memory_order_relaxed);
    autoModo.store (autoVivo ? (int) fa.modo() : 0, std::memory_order_relaxed);
    autoMezcla.store ((float) aMix, std::memory_order_relaxed);
    if (huboGolpe)
    {
        golpesVistos.fetch_add (1, std::memory_order_relaxed);
        msUltimoGolpe.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
    }
    if (huboDisparo) msUltimoDisparo.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
}
} // namespace skzb
