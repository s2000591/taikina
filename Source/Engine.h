#pragma once
// Taikina — luova sampleri (ei JUCEa, C++17).
//
// Ääni: SAMPLE -> MOOTTORI -> SUODIN -> VCA -> (efektit globaalisti)
// Moottorit (yhteinen lukupää Reader, moottorikohtainen tila äänessä):
//   CLASSIC  uudelleensamplaus (NORMAL Hermite / HQ sinc / VINTAGE), alku ja loppu, käänteinen, looppi
//            (eteen tai edestakaisin, ristihäivytys loopin saumassa)
//   STRETCH  sävel ja aika erikseen. Sävelkorkeinen sample: TD-PSOLA perusjaksojen merkeistä (Sample::marks):
//            jakson mittaiset Hann-rakeet (2 jaksoa) toistetaan uuden sävelen tahdissa, joten formantit pysyvät
//            (FORMANT siirtää niitä erikseen lukemalla rakeet nopeammin tai hitaammin). Muu sample: 60 ms:n rakeet
//            50 %:n limityksellä, sävel rakeiden lukunopeudesta (formantit seuraavat säveltä).
//   GRAIN    rakeiden pilvi: tiheys, koko, hajonta (SPRAY), sävelen ja panoroinnin satunnaisuus, takaperin-osuus.
//   Aika (STRETCH ja GRAIN): lukukohta alkaa START-kohdasta ja etenee SPEED-nopeudella (1 = alkuperäinen,
//   0 = paikallaan, negatiivinen = takaperin); SCAN lisätään lukukohtaan (moduloitava kuin wavetable).
//   Looppi koskee lukukohtaa (FORWARD kiertää, PING-PONG kääntää suunnan).
//            STRETCHin POLY (rummut, soinnut): rakeen paikka haetaan niin, että se jatkaa edellistä samassa vaiheessa
//            (WSOLA), ja KEEP HITS soittaa iskut alkuperäisellä nopeudella ja venyttää vain niiden välit.
//   CYCLIC   vanhan samplerin venytys: CYCLE-mittainen pala toistuu ja kohta siirtyy pala kerrallaan (metallinen surina)
//   C64 DIGI ks. C64Digi.h: harva 4-bittinen toisto, kosketin muuttaa kirjoitustahtia
//   SLICE    kosketin valitsee samplen palan (iskuista tai tasavälein); toimii kaikilla moottoreilla
//   FREEZE ja RESYNTH: ks. Spectrum.h (spektrin jäädytys, Panharmonium-henkinen oskillaattoripankki).
// Äänet: 16 (24 paikkaa varastamisen häivytyksille). Modulaatio (Mod.h): ENV 1 = VCA, ENV 2 = suodin (FILTER ENV 2),
// ENV 3 vapaa, LFO 1-3 globaalit, matriisi 8 riviä, makrot 1-4. Ohjausnopeus 16 näytettä.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <vector>
#include "Sample.h"
#include "Suotimet.h"   // kirjasto: kaikki suotimet yhden valitsimen takana
#include "Sampler.h"    // kirjasto: ksamp::SincTable (HQ-interpolointi)
#include "Mod.h"
#include "C64Digi.h"
#include "Amiga.h"

namespace tk
{
enum EngineMode { emClassic = 0, emStretch, emGrain, emFreeze, emResynth, emDigi, emCyclic, emMorph, emAmiga, emCount };
enum MorphType { moBlend = 0, moMultiply, moVocode, moCount };
constexpr int kWarp = 12, kSeqSteps = 32;
// FIT: soittoalueen kesto iskuina (0 = ei)
inline double fitBeats (int i) { static const double b[] = { 0, 1, 2, 4, 8, 16, 32, 64 }; return i > 0 && i < 8 ? b[i] : 0.0; }
// WARP: merkit nousevassa järjestyksessä (0..1 samplesta) ja niiden välien nopeudet (n + 1 kpl)
struct Warp
{
    int n = 0; std::array<float, kWarp> pos {}; std::array<float, kWarp + 1> spd;
    Warp() { spd.fill (1.0f); }
    double at (double x) const { int i = 0; while (i < n && x >= pos[(size_t) i]) ++i; return std::clamp ((double) spd[(size_t) i], 0.05, 8.0); }
    // keskimääräinen 1 / nopeus välillä a..b: FIT säilyttää kokonaiskeston
    double meanSlow (double a, double b) const
    {
        if (b - a < 1e-9) return 1.0;
        double t = 0, x = a;
        for (int i = 0; i <= n; ++i)
        {
            const double e = i < n ? std::clamp ((double) pos[(size_t) i], a, b) : b;
            if (e > x) { t += (e - x) / std::clamp ((double) spd[(size_t) i], 0.05, 8.0); x = e; }
        }
        return t / (b - a);
    }
};
enum StretchAlgo { saAuto = 0, saMelodic, saPoly, saCount };
enum SliceMode { slOff = 0, slHits, slGrid, slCount };
enum Interp { inNormal = 0, inHq, inVintage, inCount };
enum LoopMode { lpOff = 0, lpForward, lpPingPong, lpCount };


struct Params
{
    int mode = emClassic, interp = inHq;
    float tune = 0.0f, fine = 0.0f;           // puolisävelet, sentit
    bool autoRoot = true; int root = 60;      // AUTO: tunnistettu sävel, muuten ROOT
    float keytrack = 1.0f;                    // 1 = kromaattinen, 0 = sama sävel kaikilla koskettimilla
    float start = 0.0f, end = 1.0f; bool reverse = false;
    int loopMode = lpOff; float loopStart = 0.25f, loopEnd = 0.75f, xfade = 0.1f;   // xfade: osuus loopin pituudesta
    float scan = 0.0f, speed = 1.0f, formant = 0.0f;
    float blur = 0.5f, shimmer = 0.0f, rsGlide = 0.05f, rsStretch = 0.0f, rsSlice = 0.0f; int rsPartials = 24, rsWave = 0;
    float grSize = 0.08f, grDensity = 30.0f, grSpray = 0.02f, grPitchRnd = 0.0f, grPanRnd = 0.0f, grReverse = 0.0f;   // s, 1/s, s, sentit, 0..1, 0..1
    int stAlgo = saAuto; float stWindow = 0.06f; bool stHits = true;                 // STRETCH
    float cyLen = 0.04f, cyFade = 0.15f; bool cyKey = false;                          // CYCLIC
    bool stForm = false;                                                              // POLY: KEEP FORMANT
    float grFb = 0.0f; int grFbPitch = 0;                                             // GRAIN: takaisinkytkentä, puolisävelet / kierros
    float morph = 0.5f; int morphType = moBlend;                                      // MORPH (sample B)
    int fit = 0; bool warpOn = false; Warp warp;                                      // ajan kulku: FIT ja WARP
    bool seqOn = false; int seqRate = 7, seqSteps = 16;                               // SLICE-kuvio
    float digiTone = 0.0f;
    bool filterOn = true;                                                             // OFF = suodinta ei lasketa (säästää eniten tehoa)
    bool fbFilter = false;                                                            // GRAIN FEEDBACK: kierros kulkee suotimen läpi
    amiga::AmigaParams am;                                                           // AMIGA
    c64::DigiParams digi;                                                             // C64 DIGI
    int sliceMode = slOff, sliceKey = 36, sliceGrid = 3; float sliceSens = 0.6f, sliceRnd = 0.0f; bool sliceOn = false;   // sliceOn: soi loppuun asti
    int filterType = kh::Suodin::tMoog; float cutoff = 18000.0f, reso = 0.0f, drive = 0.0f, luonne = 0.5f, fkey = 0.5f, fenv = 0.0f, fvel = 0.0f;
    std::array<EnvP, kEnvs> env { { EnvP { etAdsr, { 0.002f, 0.3f, 1.0f, 0.25f } }, EnvP { etAdsr, { 0.005f, 0.4f, 0.0f, 0.3f } },
                                    EnvP { etAdsr, { 0.01f, 0.5f, 0.5f, 0.5f } } } };
    std::array<LfoP, kLfos> lfo {};
    std::array<MatRow, kRows> mat {};
    std::array<float, kMacros> macro {};
    std::array<FxP, kFxSlots> fx { { FxP {}, FxP {}, FxP {}, FxP { fxHall, 0.6f, 0.45f, 0.5f, 0.2f } } };
    float level = 0.0f, pan = 0.0f, velAmp = 0.7f;   // dB, -1..1
    int polyphony = 16;
};

// ---------------------------------------------------------------------------
// Lukupää: interpoloitu luku samplesta (näyte-indeksi double)
struct Reader
{
    const Sample* s = nullptr;
    int interp = inHq;
    void read (double pos, double rate, double& l, double& r) const
    {
        const int i = (int) std::floor (pos); const double f = pos - i;
        switch (interp)
        {
            case inVintage: l = s->at (0, i); r = s->at (1, i); break;
            case inHq: sinc (i, f, rate, l, r); break;
            default: l = herm (0, i, f); r = herm (1, i, f); break;
        }
    }
    double herm (int c, int i, double f) const
    {
        const double y0 = s->at (c, i - 1), y1 = s->at (c, i), y2 = s->at (c, i + 1), y3 = s->at (c, i + 2);
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    // ikkunoitu sinc; rajataajuus seuraa siirtoa ylös (ei laskostumista), enintään 3 oktaavia
    void sinc (int i, double f, double rate, double& l, double& r) const
    {
        const auto& T = ksamp::SincTable::get();
        const double fc = std::max (1.0 / 8.0, std::min (1.0, 1.0 / std::max (1e-6, std::abs (rate))));
        const int half = (int) std::ceil (ksamp::SincTable::H / fc);
        double sl = 0, sr = 0, sw = 0;
        for (int k = -half + 1; k <= half; ++k)
        {
            const double w = T.at (std::abs ((double) k - f) * fc);
            if (w == 0.0) continue;
            sw += w; sl += w * s->at (0, i + k); sr += w * s->at (1, i + k);
        }
        const double n = sw != 0.0 ? 1.0 / sw : 0.0;
        l = sl * n; r = sr * n;
    }
};

// ---------------------------------------------------------------------------
// SLICE: palojen alkukohdat näytteinä soittoalueella [a, b); viimeinen alkio = b. Palauttaa palojen määrän.
constexpr int kMaxSlices = 92;   // C2:sta ylös riittää koskettimia
inline int sliceCountOf (int grid) { return 2 << std::clamp (grid, 0, 5); }   // 2, 4, 8, 16, 32, 64
inline int slices (const Params& p, const Sample& s, double a, double b, std::array<double, kMaxSlices + 1>& out)
{
    int n = 0;
    if (b - a < 32.0 || p.sliceMode == slOff) return 0;
    if (p.sliceMode == slGrid)
    {
        n = sliceCountOf (p.sliceGrid);
        for (int i = 0; i < n; ++i) out[(size_t) i] = a + (b - a) * i / n;
    }
    else
    {
        const float th = 1.0f - std::clamp (p.sliceSens, 0.0f, 1.0f);
        for (size_t i = 0; i < s.onsets.size() && n < kMaxSlices; ++i)
        {
            const double o = s.onsets[i];
            if (s.onsetStr[i] < th || o < a || o >= b - 32.0) continue;
            if (n == 0 && o > a + 0.02 * s.rate) out[(size_t) n++] = a;   // alku ennen ensimmäistä iskua omaksi palakseen
            if (n < kMaxSlices) out[(size_t) n++] = o;
        }
        if (n == 0) out[(size_t) n++] = a;
    }
    out[(size_t) n] = b;
    return n;
}

// ---------------------------------------------------------------------------
// rae: lähteen alkukohta, lukunopeus (näytteitä / ulostulonäyte, negatiivinen = takaperin), pituus ulostulonäytteinä
struct Grain
{
    double c0 = 1.0, c1 = 1.0, cf = 2.0;   // Hann-ikkunan kosini rekursiolla (ei std::cos joka näytteelle)
    double src = 0.0, rate = 1.0, len = 0.0, k = 0.0;   // k alkaa murto-osasta: rae syntyy näytteiden välissä (muuten korkeat nuotit rahisevat)
    float gL = 1.0f, gR = 1.0f; bool on = false; int kind = 0;   // 0 = sample, 1 = oma ulostulo (FEEDBACK), 2 + i = valmiiksi laskettu puskuri i
};
// pieni satunnaislukugeneraattori (xorshift32): äänisäikeessä ei varata eikä lukita
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double uni() { return (next() >> 8) * (1.0 / 16777216.0); }
    double bi() { return 2.0 * uni() - 1.0; }
};

// ---------------------------------------------------------------------------
struct Ctx
{
    const Params* p = nullptr; const Sample* s = nullptr; const Sample* b = nullptr; double bpm = 120.0; double fs = 48000.0; double bend = 0.0, modWheel = 0.0, aftertouch = 0.0;
    const float* lfo[kLfos] {};    // LFO-arvot tämän palan ohjausaskelille (16 näytettä)
    double lfoNow[kLfos] {};       // viimeisin arvo (nuotin alussa)
};
// moduloitavat arvot äänessä (päivitetään ohjausnopeudella)
struct Live
{
    double scan = 0, speed = 1, formant = 0, grSize = 0.08, grDensity = 30, grSpray = 0.02, grPitchRnd = 0, blur = 0.5, shimmer = 0, rsStretch = 0;
    int partials = 24;
    double morph = 0.5, fb = 0.0;
    double digiRate = 8000, cyLen = 0.04; int digiBits = 4;
};

class Voice
{
public:
    void prepare (double sampleRate, int index)
    {
        fs = sampleRate; idx = index;
        filt[0].prepare (fs, (uint32_t) (index * 2 + 1)); filt[1].prepare (fs, (uint32_t) (index * 2 + 2));
        for (auto& e : eg) e.prepare (fs);
        rng.s = 0x12345u + (uint32_t) index * 7919u;
        int want = 1 << 16; while (want < 1.3 * fs) want <<= 1;   // takaisinkytkennän rengas, vähintään 1,3 s
        if ((int) ring.size() != want) ring.assign ((size_t) want, {});
        for (auto& b : fbuf) if (b.size() != 16384) b.assign (16384, {});
        state = Off;
    }
    bool isOff() const { return state == Off; }
    bool isOn() const { return state == On; }
    bool isHeld() const { return state == On && ! released; }
    int note() const { return curNote; }
    long age() const { return startedAt; }
    double level() const { return eg[0].out; }
    double shownPos (const Params& p) const { return p.mode == emClassic || p.mode == emDigi || p.mode == emAmiga ? pos : timePos; }
    void pressure (double v) { polyAT = v; }
    bool sustained = false, seq = false;   // seq = SLICE-kuvion soittama
    struct Opts { int slice = -1; double st = 0.0; bool flip = false; };

    void start (int n, float vel, long stamp, const Ctx& c) { start (n, vel, stamp, c, Opts()); }
    void start (int n, float vel, long stamp, const Ctx& c, const Opts& opt)
    {
        const Params& p = *c.p;
        curNote = n; velocity = vel; released = false; sustained = false; startedAt = stamp;
        state = On; fadeG = 1.0; dir = 1; seq = opt.slice >= 0; addSt = opt.st; rvs = p.reverse != opt.flip;
        for (int k = 0; k < kEnvs; ++k) { eg[k].setup (p.env[(size_t) k]); eg[k].on(); }
        filt[0].reset(); filt[1].reset(); filtWas = true; fbPre = fbPost = 0.0;
        rnd = rng.bi(); polyAT = 0.0; ageS = 0; gLs = -1.0;
        // START-kohde: arvioidaan nuotin alussa (verhot 0, LFO:t nykyarvollaan)
        double startMod = 0.0;
        {
            double sv[msCount]; sources (c, -1, sv);
            for (const auto& m : p.mat) if (m.dst == mdStart && m.src > msOff && m.src < msCount) startMod += sv[m.src] * m.amt * (m.via > msOff && m.via < msCount ? sv[m.via] : 1.0);
        }
        if (c.s != nullptr && c.s->length > 0)
        {
            const int len = c.s->length;
            const double a = std::clamp ((double) p.start, 0.0, 1.0) * len, b = std::clamp ((double) p.end, 0.0, 1.0) * len;
            regA = std::min (a, b); regB = std::max (a, b);
            fullA = regA; fullB = regB;
            if (p.sliceMode != slOff)   // kosketin valitsee palan
            {
                std::array<double, kMaxSlices + 1> sl; const int cnt = slices (p, *c.s, regA, regB, sl);
                int k = opt.slice >= 0 && cnt > 0 ? opt.slice % cnt : n - p.sliceKey;
                if (k < 0 || k >= cnt) { state = Off; return; }
                if (p.sliceRnd > 0.0f && rng.uni() < p.sliceRnd) k = std::min (cnt - 1, (int) (rng.uni() * cnt));
                const double end = p.sliceOn ? regB : sl[(size_t) k + 1];
                regA = sl[(size_t) k]; regB = end;
            }
            dir = tdir = rvs ? -1 : 1;
            auto from = [&] (bool back) { return std::clamp ((back ? regB - 1.0 : regA) + (back ? -startMod : startMod) * len, regA, std::max (regA, regB - 1.0)); };
            pos = from (rvs);
            timePos = from (rvs != (p.speed < 0.0f));   // aika kulkee taaksepäin: aloitetaan lopusta
        }
        for (auto& g : grains) g.on = false;
        nextGrain = 0.0; timeEnded = false; lastSrc = -1.0; hzA = 0.0; hzB = -1.0; cyLeft = 0.0; cyPrevOn = cyFin = false; ringW = 0; ringEnv = 1.0; fbDc[0] = fbDc[1] = 0.0; tonePh = 0.0; xfFor = { -1.0, -1.0, -1.0 };
        digi.reset ((uint32_t) (stamp * 40503u + 7u)); paula.reset (1u);
        fz.reset ((uint32_t) (stamp * 2654435761u) ^ (uint32_t) (idx + 1)); rs.reset();
        ctr = 0;
    }
    void release() { released = true; for (auto& e : eg) e.off(); }
    void steal() { if (state == On) state = Fading; }
    void kill() { state = Off; for (auto& e : eg) e.kill(); }

    // modulaatiolähteet; j = ohjausaskel palassa (-1 = nuotin alku)
    void sources (const Ctx& c, int j, double* sv) const
    {
        const Params& p = *c.p;
        sv[msOff] = 0.0;
        for (int k = 0; k < kEnvs; ++k) sv[msEnv1 + k] = eg[k].out;
        for (int k = 0; k < kLfos; ++k)
        {
            const double v = j < 0 || c.lfo[k] == nullptr ? c.lfoNow[k] : (double) c.lfo[k][j];
            const double fd = p.lfo[(size_t) k].fade;
            sv[msLfo1 + k] = fd > 0.001 ? v * std::min (1.0, (double) ageS / (fd * fs)) : v;
        }
        sv[msVel] = velocity; sv[msNote] = (curNote - 60) / 60.0; sv[msWheel] = c.modWheel;
        sv[msAT] = std::max (c.aftertouch, polyAT); sv[msRandom] = rnd;
        for (int k = 0; k < kMacros; ++k) sv[msMacro1 + k] = p.macro[(size_t) k];
    }

    void render (float* L, float* R, int n, const Ctx& c)
    {
        if (state == Off || c.s == nullptr || c.s->length <= 0) { if (state != Off && (c.s == nullptr || c.s->length <= 0)) state = Off; return; }
        const Params& p = *c.p;
        const Sample& s = *c.s;
        reader.s = &s; reader.interp = p.interp;
        for (int k = 0; k < kEnvs; ++k) eg[k].setup (p.env[(size_t) k]);
        const int ft = p.filterType;
        filt[0].setType (ft); filt[1].setType (ft);
        const double rootN = p.autoRoot ? (double) s.rootNote : (double) p.root;
        const double st0 = (p.sliceMode != slOff ? 0.0 : p.keytrack * (curNote - rootN)) + addSt + p.tune + 0.01 * p.fine + c.bend;
        const double velA = 1.0 - p.velAmp * (1.0 - velocity);
        const double lvl = std::pow (10.0, p.level / 20.0) * velA;
        const double kFade = std::exp (-1.0 / (0.004 * fs));
        const double kSm = 1.0 - std::exp (-1.0 / (0.002 * fs));
        // looppi
        const int len = s.length;
        double lpA = std::clamp ((double) p.loopStart, 0.0, 1.0) * len, lpB = std::clamp ((double) p.loopEnd, 0.0, 1.0) * len;
        if (lpA > lpB) std::swap (lpA, lpB);
        lpA = std::max (lpA, regA); lpB = std::min (lpB, regB);
        const bool loop = p.loopMode != lpOff && lpB - lpA >= 16.0;
        const double lpLen = lpB - lpA;
        // häivytys lukee loopin alkua edeltävää ääntä: sitä on vain lpA näytettä
        const double xf = loop && p.loopMode == lpForward ? std::min (std::clamp ((double) p.xfade, 0.0, 0.5) * lpLen, lpA) : 0.0;
        if (xf > 0.0 && (std::abs (xfFor[0] - lpA) > 0.5 || std::abs (xfFor[1] - lpB) > 0.5 || std::abs (xfFor[2] - xf) > 0.5)) { xfFor = { lpA, lpB, xf }; xfCorr = seamCorr (s, lpA, lpB, xf); }
        // FIT: S - E kestää valitun määrän iskuja (WARP huomioiden), SPEED kertoo sitä edelleen
        double fitMul = 1.0;
        if (const double beats = fitBeats (p.fit); beats > 0.0 && fullB - fullA > 1.0)
            fitMul = (fullB - fullA) / s.rate / (beats * 60.0 / std::max (20.0, c.bpm)) * (p.warpOn ? p.warp.meanSlow (fullA / len, fullB / len) : 1.0);
        double rate = 1.0, tgL = 1.0, tgR = 1.0;
        const bool direct = p.mode == emClassic || p.mode == emDigi || p.mode == emAmiga;   // lukukohta kulkee sävelen tahdissa
        const double digiIn = (s.peak > 1e-6f ? 1.0 / s.peak : 1.0) * std::pow (10.0, (p.mode == emAmiga ? p.am.hot : p.digi.crunch) * 24.0 / 20.0);   // koko bittialue käyttöön
        const double digiOut = std::min (1.0, (double) s.peak) * std::pow (10.0, -(p.mode == emAmiga ? p.am.hot : p.digi.crunch) * 12.0 / 20.0);
        // luku kohdasta x: loopin saumassa ristihäivytys alun edeltävään kohtaan
        auto readAt = [&] (double x, double rt, double& l, double& r)
        {
            reader.read (x, rt, l, r);
            if (xf > 0.0 && x >= lpB - xf && x < lpB)
            {
                const double t = (x - (lpB - xf)) / xf;
                double l2, r2; reader.read (x - lpLen, rt, l2, r2);
                double ga = std::cos (t * kPi * 0.5), gb = std::sin (t * kPi * 0.5);
                const double nrm = 1.0 / std::sqrt (1.0 + 2.0 * xfCorr * ga * gb); ga *= nrm; gb *= nrm;   // samanvaiheinen sauma ei pullistu (+3 dB)
                l = l * ga + l2 * gb; r = r * ga + r2 * gb;
            }
        };

        for (int i = 0; i < n; ++i)
        {
            if ((i & 15) == 0)   // ohjausnopeus: modulaatio, sävel, suodin, voimakkuus ja panorointi
            {
                double sv[msCount]; sources (c, i >> 4, sv);
                double md[mdCount] {};
                for (const auto& m : p.mat)
                    if (m.src > msOff && m.src < msCount && m.dst > mdOff && m.dst < mdCount && m.amt != 0.0f)
                        md[m.dst] += sv[m.src] * m.amt * (m.via > msOff && m.via < msCount ? sv[m.via] : 1.0);
                rate = std::exp2 ((st0 + md[mdPitch] * ModScale::pitchSt) / 12.0) * s.rate / fs;
                lv.scan = p.scan + md[mdScan]; lv.speed = (p.speed + md[mdSpeed] * ModScale::speed) * fitMul * (p.warpOn && p.warp.n > 0 ? p.warp.at (timePos / len) : 1.0);
                lv.morph = std::clamp (p.morph + md[mdMorph], 0.0, 1.0); lv.fb = std::clamp (p.grFb + md[mdFeedback], 0.0, 1.0);
                toneInc = std::min (0.45, 440.0 * std::exp2 ((curNote - 69 + p.tune + 0.01 * p.fine + c.bend + md[mdPitch] * ModScale::pitchSt) / 12.0) / fs);
                lv.formant = p.formant + md[mdFormant] * ModScale::formantSt;
                lv.grSize = std::clamp (p.grSize * std::exp2 (md[mdGrSize] * ModScale::sizeOct), 0.003, 2.0);
                lv.grDensity = std::clamp (p.grDensity * std::exp2 (md[mdGrDensity] * ModScale::densOct), 0.5, 400.0);
                lv.grSpray = std::max (0.0, p.grSpray + md[mdGrSpray] * ModScale::spraySec);
                lv.grPitchRnd = std::max (0.0, p.grPitchRnd + md[mdGrPitchRnd] * ModScale::pitchRndC);
                lv.blur = std::clamp (p.blur + md[mdBlur], 0.0, 1.0); lv.shimmer = std::clamp (p.shimmer + md[mdShimmer], 0.0, 1.0);
                lv.rsStretch = std::clamp (p.rsStretch + md[mdStretch], -1.0, 1.0);
                lv.partials = std::clamp ((int) std::lround (p.rsPartials + md[mdPartials] * ModScale::partials), 1, kPeaks);
                lv.digiRate = std::clamp ((p.mode == emAmiga ? p.am.rate : p.digi.rate) * std::exp2 (md[mdDigiRate] * ModScale::digiOct), 500.0, 44100.0);
                lv.digiBits = std::clamp ((int) std::lround ((p.mode == emAmiga ? p.am.bits : p.digi.bits) + md[mdDigiBits] * ModScale::digiBits), 1, 8);
                lv.cyLen = std::clamp (p.cyLen * std::exp2 (md[mdCycle] * ModScale::cycleOct), 0.001, 1.0);
                const double env2 = eg[1].out;
                const double fk = p.sliceMode != slOff ? 1.0 : std::exp2 ((curNote - 60) / 12.0 * p.fkey);   // SLICE: kosketin on pala, ei sävel
                const double fv = std::exp2 (p.fvel * 4.0 * (velocity - 0.75));
                const double cut = std::clamp (p.cutoff * fk * fv * std::exp2 (p.fenv * 10.0 * env2 + md[mdCutoff] * ModScale::cutoffOct), 16.0, 0.45 * fs);
                const double rs0 = std::clamp (p.reso + md[mdReso], 0.0, 1.0), dr = std::clamp (p.drive + md[mdDrive], 0.0, 1.0);
                const double lu = std::clamp (p.luonne + md[mdChar], 0.0, 1.0);
                filt[0].set (cut, rs0, dr, lu, 0.3); filt[1].set (cut, rs0, dr, lu, 0.3);
                const double pan = std::clamp (p.pan + md[mdPan], -1.0, 1.0);
                const double am = lvl * std::clamp (1.0 + md[mdAmp], 0.0, 2.0);
                tgL = std::cos ((pan + 1.0) * kPi * 0.25) * 1.41421356 * am; tgR = std::sin ((pan + 1.0) * kPi * 0.25) * 1.41421356 * am;
                if (gLs < 0.0) { gLs = tgL; gRs = tgR; }
            }
            gLs += (tgL - gLs) * kSm; gRs += (tgR - gRs) * kSm;
            ++ageS; ++ctr;
            double l = 0, r = 0;
            bool ended = false;
            if (p.mode == emFreeze || p.mode == emResynth || p.mode == emMorph)
            {
                ended = renderSpectral (p, s, c.b, rate, loop, lpA, lpB, l, r);
            }
            else if (p.mode == emCyclic)
            {
                ended = renderCyclic (p, s, rate, loop, lpA, lpB, l, r);
            }
            else if (! direct)
            {
                ended = renderGrains (p, s, rate, loop, lpA, lpB, l, r);
            }
            // --- CLASSIC ja C64 DIGI
            else if (dir > 0 ? pos >= regB : pos < regA) ended = true;
            if (direct && ! ended)
            {
                if (p.mode == emClassic) readAt (pos, rate, l, r);
                else if (p.mode == emAmiga)
                {
                    amiga::AmigaParams d = p.am; d.rate = lv.digiRate; d.bits = lv.digiBits;
                    paula.tick (d, rate * fs / s.rate, fs, [&] (double t, double per, double& a, double& b)
                    { readAt (pos + dir * rate * t, rate * per, a, b); a *= digiIn; b *= digiIn; }, l, r);
                    l *= digiOut; r *= digiOut;
                }
                else
                {
                    c64::DigiParams d = p.digi; d.rate = lv.digiRate; d.bits = lv.digiBits;
                    digi.tick (d, rate * fs / s.rate, fs, [&] (double t, double per, double& a, double& b)
                    { readAt (pos + dir * rate * t, rate * per, a, b); a *= digiIn; b *= digiIn; }, l, r);
                    if (p.digiTone > 0.0f)   // SIDin oma ääni: pulssi, jonka voimakkuutta digi heiluttaa samalla rekisterillä
                    {
                        tonePh += toneInc; if (tonePh >= 1.0) tonePh -= 1.0;
                        double q = tonePh + 0.75; if (q >= 1.0) q -= 1.0;
                        const double pu = (tonePh < 0.25 ? 1.0 : -1.0) + polyBlep (tonePh, toneInc) - polyBlep (q, toneInc) + 0.5;
                        const double tn = 0.7 * p.digiTone * pu * digi.volume();
                        l += tn; r += tn;
                    }
                    l *= digiOut; r *= digiOut;
                }
                pos += dir * rate;
                if (loop)
                {
                    if (p.loopMode == lpForward)
                    {
                        if (dir > 0 && pos >= lpB) pos -= lpLen;
                        else if (dir < 0 && pos < lpA) pos += lpLen;
                    }
                    else   // edestakaisin
                    {
                        if (dir > 0 && pos >= lpB) { pos = 2.0 * lpB - pos; dir = -1; }
                        else if (dir < 0 && pos < lpA) { pos = 2.0 * lpA - pos; dir = 1; }
                    }
                }
            }
            // lopun pehmennys 2 ms (ei naksua kesken aaltomuodon). Alun hoitaa ENV 1:n attack: oma häivytys söisi iskut.
            const double edge = std::min (1.0, (dir > 0 ? regB - pos : pos - regA) / (0.002 * s.rate));
            const double eg0 = (loop || ! direct) ? 1.0 : std::max (0.0, edge);
            const double a1 = eg[0].tick(); eg[1].tick(); eg[2].tick();
            if (state == Fading) { fadeG *= kFade; if (fadeG < 1e-4) { state = Off; break; } }
            const double g = a1 * fadeG * eg0;
            // suodin ennen VCA:ta: resonanssi vaimenee verhon mukana eikä katkea naksahtaen äänen lopussa
            double fl = l, fr = r;
            if (p.filterOn)
            {
                if (! filtWas) { filt[0].reset(); filt[1].reset(); filtWas = true; }
                fl = filt[0].process ((float) l); fr = filt[1].process ((float) r);
                // FB FILTER: kierrokseen menee suodatettu ääni, joten pilvi tummuu, kirkastuu tai jää soimaan resonanssilla.
                // Suotimen oma tasoero (esim. SEM -10 dB) kumotaan hitaalla tasonseurannalla: suodin muuttaa kierroksen
                // väriä, ei sitä, kasvaako vai hiipuuko pilvi (sen määrää FEEDBACK).
                if (p.fbFilter && p.mode == emGrain && ringW > 0)
                {
                    const double kf = 1.0 / (0.1 * fs);
                    fbPre += (l * l + r * r - fbPre) * kf; fbPost += (fl * fl + fr * fr - fbPost) * kf;
                    const double gn = std::clamp (std::sqrt ((fbPre + 1e-12) / (fbPost + 1e-12)), 0.25, 4.0);
                    ring[(size_t) (ringW - 1) & (ring.size() - 1)] = { (float) std::tanh (fl * gn), (float) std::tanh (fr * gn) };
                }
            }
            else filtWas = false;
            L[i] += (float) (fl * g * gLs); R[i] += (float) (fr * g * gRs);
            if (eg[0].done() && ctr > 16) { state = Off; break; }
            if (ended && state == On) state = Fading;   // suotimen häntä ja tasajännite häivytetään, ei katkaista
        }
    }

private:
    // samanvaiheisuus loopin saumassa (0 = eri äänet, 1 = sama aalto)
    static double seamCorr (const Sample& s, double lpA, double lpB, double xf)
    {
        const int n = 512; double xy = 0, xx = 1e-12, yy = 1e-12;
        for (int i = 0; i < n; ++i)
        {
            const int o = (int) (xf * (i + 0.5) / n), a = (int) (lpA - xf) + o, b = (int) (lpB - xf) + o;
            const double u = s.at (0, a) + s.at (1, a), v = s.at (0, b) + s.at (1, b); xy += u * v; xx += u * u; yy += v * v;
        }
        return std::clamp (xy / std::sqrt (xx * yy), -0.6, 1.0);
    }
    // soittoalueen reunat rakeille: rae ei lue naapuripalaa (2 ms:n pehmeä häivytys, ei naksua)
    double regionGain (double x, double srcRate) const
    {
        const double ms = 0.002 * srcRate;
        double g = std::clamp ((regB - x) / ms, 0.0, 1.0);
        if (regA > 0.5) g = std::min (g, std::clamp ((x - regA) / ms + 1.0, 0.0, 1.0));
        return g * g * (3.0 - 2.0 * g);
    }
    bool backward() const { return tdir * lv.speed < 0.0; }
    // STRETCH ja GRAIN: yksi ulostulonäyte. Palauttaa true, kun ääni on loppunut (aika ohi eikä rakeita soi).
    bool renderGrains (const Params& p, const Sample& s, double rate, bool loop, double lpA, double lpB, double& l, double& r)
    {
        const double srcPerOut = s.rate / fs;
        const bool fbOn = p.mode == emGrain && lv.fb > 0.001;
        // --- uusi rae
        if (nextGrain <= 0.0 && (! timeEnded || fbOn))
        {
            const double frac = std::min (1.0, -nextGrain);   // rae olisi syntynyt näin monta näytettä sitten
            const double rp = readPos (p, s, loop, lpA, lpB);
            const double sg = backward() ? -1.0 : 1.0;
            if (p.mode == emStretch)
            {
                const int mi = p.stAlgo == saPoly || (p.stAlgo == saAuto && ! s.melodic()) ? -1 : s.markNear (rp);
                if (mi >= 0)   // PSOLA
                {
                    const double Pa = std::max (8.0, s.periodAt (mi));
                    const double F = std::exp2 (lv.formant / 12.0);
                    const double Tout = Pa / std::max (1e-3, rate);   // ulostulon jakso = lähteen jakso / sävelsuhde
                    const double half = std::min (Pa / (F * srcPerOut), 22.0 * Tout);   // rakeen puolikas ulostulonäytteinä; rakeita enintään 44 päällekkäin
                    spawn (s.marks[(size_t) mi] - half * F * srcPerOut, F * srcPerOut, 2.0 * half, 1.0, 1.0, frac);
                    nextGrain += Tout;
                    grainNorm = std::min (1.0, Tout / std::max (1.0, half));
                }
                else   // POLY
                {
                    int gl = std::max (64, (int) (std::clamp ((double) p.stWindow, 0.01, 0.4) * fs)) & ~1;
                    if (p.stForm) gl = std::min (gl, 16384);
                    const double cont = lastSrc + sg * 0.5 * gl * rate;   // tästä edellinen rae jatkuisi
                    double src = rp;
                    hitZone (p, s, rp, gl * rate, rate, srcPerOut);
                    if (lastSrc >= 0.0)
                    {
                        const bool hit = inHitZone (rp);
                        const double R = std::min (hit ? 0.006 * s.rate : 0.012 * s.rate, 0.25 * gl * rate);
                        if (std::abs (cont - rp) <= (hit && inHit ? 0.02 * s.rate : 1.5)) src = cont;   // iskussa tai alkuperäisellä nopeudella: täysin saumaton
                        else src = align (s, cont, rp, R, 0.5 * gl * rate, sg > 0 ? 1 : -1);
                        if (! hit && hzB >= 0.0 && rp >= hzA && hzB < regB) src = std::min (src, hzB - gl * rate);   // seuraava isku ei vuoda etukäteen
                        inHit = hit;
                    }
                    else inHit = false;
                    lastSrc = std::max (0.0, src);
                    const int kind = p.stForm ? formantGrain (s, src, sg * rate, gl, rate / srcPerOut) : 0;
                    spawn (src, sg * rate, gl, 1.0, 1.0, 0.0, kind);
                    nextGrain += 0.5 * gl;
                    grainNorm = 1.0;
                }
            }
            else   // GRAIN
            {
                const double sz = std::clamp (lv.grSize, 0.003, 2.0) * fs;
                // paikkoja on 48: tiheys rajataan niin, että kaikki rakeet mahtuvat (muuten pilvi aukeaa ja hiljenee)
                const double dens = std::min (std::clamp (lv.grDensity, 0.5, 400.0), (fbOn ? 20.0 : 40.0) * fs / sz);
                grainNorm = 1.0 / std::sqrt (std::max (1.0, dens * sz / fs * 0.5));
                if (! timeEnded)
                {
                    const double src = rp + rng.bi() * lv.grSpray * s.rate;
                    const double pr = std::exp2 (rng.bi() * lv.grPitchRnd / 1200.0);
                    const bool rev = (rng.uni() < p.grReverse) != backward();
                    const double pn = std::clamp (rng.bi() * p.grPanRnd, -1.0, 1.0);
                    const double gR0 = std::sin ((pn + 1.0) * kPi * 0.25) * 1.41421356, gL0 = std::cos ((pn + 1.0) * kPi * 0.25) * 1.41421356;
                    const double gr = rate * pr;
                    spawn (rev ? src + gr * sz : src, rev ? -gr : gr, sz, gL0, gR0, frac);
                }
                if (fbOn)   // FEEDBACK: rae omasta menneestä ulostulosta, joka kierroksella FB PITCHin verran siirrettynä
                {
                    const double fl = std::min (sz, 0.3 * (double) ring.size()), fr = std::exp2 (p.grFbPitch / 12.0);
                    const double back = std::max (0.0, fr - 1.0) * fl + 64.0 + rng.uni() * std::min (0.15 * fs, 0.2 * (double) ring.size());
                    // Hann-rakeiden teho kumotaan: kierroksen vahvistus on 1,8 x FEEDBACK tiheydestä riippumatta. Rakeet summautuvat satunnaisissa
                    // vaiheissa, joten pilvi alkaa käytännössä kasvaa noin 60 %:ssa.
                    const double gf = 1.8 * lv.fb / (grainNorm * std::sqrt (0.375 * std::max (0.5, dens * fl / fs)));
                    spawn ((double) ringW - back, fr, fl, gf, gf, frac, 1);
                }
                nextGrain += fs / dens * (0.75 + 0.5 * rng.uni());   // pieni ajoitushajonta: ei kampasuodinta
            }
        }
        nextGrain -= 1.0;
        // --- rakeiden summa (Hann-ikkuna)
        double sl = 0, sr = 0; bool any = false;
        Reader rd = reader; if (rd.interp == inHq) rd.interp = inNormal;   // rakeissa Hermite riittää (monta lukua näytettä kohden)
        for (auto& g : grains)
        {
            if (! g.on) continue;
            any = true;
            double w = 0.5 - 0.5 * g.c0;
            { const double nx = g.cf * g.c0 - g.c1; g.c1 = g.c0; g.c0 = nx; }
            double a = 0, b = 0;
            const double x = g.src + g.k * g.rate;
            if (g.kind == 0) { rd.read (x, g.rate, a, b); w *= regionGain (x, s.rate); }
            else if (g.kind == 1)
            {
                if (x >= 0.0 && x < (double) ringW)
                {
                    const long long i = (long long) x; const float f = (float) (x - (double) i); const size_t m = ring.size() - 1;
                    const auto u = ring[(size_t) i & m], v = i + 1 < ringW ? ring[(size_t) (i + 1) & m] : u;
                    a = u.real() + (v.real() - u.real()) * f; b = u.imag() + (v.imag() - u.imag()) * f;
                }
            }
            else { const auto& v = fbuf[(size_t) (g.kind - 2)][(size_t) g.k]; a = v.real(); b = v.imag(); w *= regionGain (x, s.rate); }
            sl += a * w * g.gL; sr += b * w * g.gR;
            g.k += 1.0;
            if (g.k >= g.len) g.on = false;
        }
        l = sl * grainNorm; r = sr * grainNorm;
        if (p.mode == emGrain)
        {
            if (fbOn)   // tasajännite pois: se summautuu aina samassa vaiheessa ja tukkisi kierroksen
            {
                const double kd = 6.2832 * 40.0 / fs;
                fbDc[0] += (l - fbDc[0]) * kd; l -= fbDc[0]; fbDc[1] += (r - fbDc[1]) * kd; r -= fbDc[1];
            }
            const float a = (float) std::tanh (l), b = (float) std::tanh (r);   // pehmeä katto: takaisinkytkentä kasvaa mutta ei karkaa
            ring[(size_t) ringW & (ring.size() - 1)] = { a, b }; ++ringW;
            if (fbOn) { l = a; r = b; }
            ringEnv = std::max ((double) std::max (std::abs (a), std::abs (b)), ringEnv * (1.0 - 2.0 / fs));
        }
        // --- aika etenee
        double sp = lv.speed;
        if (p.mode == emStretch && hzB >= 0.0)   // KEEP HITS: isku omalla nopeudellaan, väli venyy enemmän
        {
            const double rp = readPos (p, s, loop, lpA, lpB);
            if (rp >= hzB || rp < hzA) hitZone (p, s, rp, hzGrain, rate, srcPerOut);
            if (hzB >= 0.0) sp = inHitZone (rp) ? rate / srcPerOut : hzSp;
        }
        advanceTime (p, sp * srcPerOut, loop, lpA, lpB);
        return timeEnded && (fbOn ? ringEnv < 2e-4 : ! any);
    }
    // KEEP FORMANT: rae lasketaan valmiiksi. Koko pala luetaan uudella sävelellä, ja sen spektrin verho palautetaan
    // alkuperäiselle paikalleen (FORMANTin verran siirrettynä). Lähde tunnetaan etukäteen, joten viivettä ei tule.
    int formantGrain (const Sample& s, double src, double rt, int gl, double ratio)
    {
        const Spectral* sp = s.spec.get();
        if (sp == nullptr || sp->frames < 2) return 0;
        int N = 256; while (N < gl) N <<= 1;
        if (N > 16384) return 0;
        const int bi = nextBuf; nextBuf = (nextBuf + 1) % (int) fbuf.size();
        auto* b = fbuf[(size_t) bi].data();
        Reader rd = reader; if (rd.interp == inHq) rd.interp = inNormal;
        for (int k = 0; k < N; ++k)   // täyte: puolet jatkoa, puolet alkua edeltävää, joten kehyksen sauma jää Hann-ikkunan ulkopuolelle
        {
            double x = 0, y = 0;
            const int q = k < gl ? k : (k - gl < (N - gl) / 2 ? k : k - N);
            rd.read (src + q * rt, rt, x, y); b[k] = { (float) x, (float) y };
        }
        fft (b, N, false);
        const float* m = sp->frame ((int) std::lround ((src + 0.5 * gl * rt) / sp->hop));
        smoothSpectrum (m, envA.data(), std::max (2, (int) (280.0 * kSpecN / sp->rate)));
        float top = 1e-9f; for (int i = 0; i < kSpecBins; ++i) top = std::max (top, envA[(size_t) i]);
        const double F = std::exp2 (lv.formant / 12.0), toSrc = fs / N / (sp->rate / kSpecN);
        auto E = [&] (double x) { if (x >= kSpecBins - 1) return 0.0f; const int i = (int) x; return envA[(size_t) i] + (envA[(size_t) i + 1] - envA[(size_t) i]) * (float) (x - i); };
        const float inv = 1.0f / (float) N;
        for (int k = 0; k <= N / 2; ++k)
        {
            const float g = std::clamp ((E (k * toSrc / F) + 1e-4f * top) / (E (k * toSrc / ratio) + 1e-4f * top), 0.05f, 12.0f) * inv;
            b[k] *= g; if (k > 0 && k < N / 2) b[N - k] *= g;
        }
        fft (b, N, true);
        return 2 + bi;
    }
    // lukukohta (lähteen näyte): SCAN kiertää alueella. Loopin alue on voimassa vasta, kun aika on siellä, joten loopin
    // eteen jäävä alku kuuluu normaalisti.
    double readPos (const Params&, const Sample& s, bool loop, double lpA, double lpB) const
    {
        double rp = timePos + lv.scan * s.length;
        const bool in = loop && timePos >= lpA && timePos < lpB;
        const double A = in ? lpA : regA, B = in ? lpB : regB, W = std::max (1.0, B - A);
        if (rp >= B || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
        return rp;
    }
    void advanceTime (const Params& p, double step, bool loop, double lpA, double lpB)
    {
        const double v = tdir * step;
        timePos += v;
        if (loop)
        {
            const double W = lpB - lpA;
            if (v >= 0.0 && timePos >= lpB) { if (p.loopMode == lpPingPong) { timePos = std::max (lpA, 2.0 * lpB - timePos); tdir = -tdir; } else timePos = std::max (lpA, timePos - W); }
            else if (v < 0.0 && timePos < lpA) { if (p.loopMode == lpPingPong) { timePos = std::min (lpB - 1.0, 2.0 * lpA - timePos); tdir = -tdir; } else timePos = std::min (lpB - 1.0, timePos + W); }
        }
        else if ((v > 0.0 && timePos >= regB) || (v < 0.0 && timePos < regA)) timeEnded = true;
    }
    // KEEP HITS: iskut ovat kiintopisteitä, jotka osuvat tasan SPEEDin mukaiseen aikaan. Iskun jälkeen 30 ms [hzA, hzHit)
    // ja seuraavaa iskua ennen rakeen mitta [hzPre, hzB) soitetaan alkuperäisellä nopeudella (isku ei toistu eikä
    // sumene), ja väli [hzHit, hzPre) venyy sen verran enemmän. false = ei suojausta tässä kohdassa.
    bool hitZone (const Params& p, const Sample& s, double rp, double grain, double rate, double srcPerOut)
    {
        hzB = -1.0; hzGrain = grain;
        const double r = rate / srcPerOut, v = lv.speed;
        if (! p.stHits || tdir < 0 || v <= 0.02 || v >= 0.98 * r || s.onsets.empty()) return false;
        constexpr float kStr = 0.35f;
        const auto& o = s.onsets;
        int k = (int) (std::upper_bound (o.begin(), o.end(), (int) rp) - o.begin()) - 1;
        while (k >= 0 && s.onsetStr[(size_t) k] < kStr) --k;
        size_t j = (size_t) (k + 1); while (j < o.size() && s.onsetStr[j] < kStr) ++j;
        const bool first = k < 0 || o[(size_t) k] < regA, last = j >= o.size() || o[j] >= regB;
        if (first && last) return false;
        const double a = first ? regA : o[(size_t) k], b = last ? regB : o[j];
        const double after = first ? 0.0 : 0.03 * s.rate, before = last ? 0.0 : grain;
        const double D = b - a, Z = after + before;
        if (rp < a || rp >= b || D < 1.1 * Z || D / v < 1.05 * Z / r) return false;   // liian tiheät iskut: tavallinen venytys
        hzA = a; hzHit = a + after; hzPre = b - before; hzB = b; hzSp = (D - Z) / (D / v - Z / r);
        return true;
    }
    bool inHitZone (double rp) const { return hzB >= 0.0 && rp >= hzA && rp < hzB && (rp < hzHit || rp >= hzPre); }
    // WSOLA: kohta rp:n läheltä (±R), jossa aaltomuoto jatkaa parhaiten kohdasta cont alkavaa (karkea haku, sitten tarkennus)
    double align (const Sample& s, double cont, double rp, double R, double ov, int sg) const
    {
        const int n = s.length, w = std::min ((int) ov, 2048), c = (int) std::floor (cont), t0 = (int) std::floor (rp), rr = (int) R;
        if (w < 32 || rr < 2 || std::min (c, c + sg * w) < 0 || std::max (c, c + sg * w) >= n) return rp;
        const float* x = s.ch[0].data(); const float* y = s.ch[1].data();
        auto score = [&] (int d, int st)
        {
            const int q = t0 + d; if (std::min (q, q + sg * w) < 0 || std::max (q, q + sg * w) >= n) return -2.0;
            float xy = 0, yy = 1e-9f;
            for (int i = 0; i < w; i += st) { const int o = sg * i; const float a = x[c + o] + y[c + o], b = x[q + o] + y[q + o]; xy += a * b; yy += b * b; }
            return (double) xy / std::sqrt ((double) yy);
        };
        const int coarse = std::max (5, w / 160), fine = std::max (1, w / 512);   // kuorma vakio rakeen pituudesta riippumatta
        int best = 0; double bs = -1e9;
        for (int d = -rr; d <= rr; d += 4) { const double v = score (d, coarse); if (v > bs) { bs = v; best = d; } }
        const int b0 = best; bs = -1e9;
        for (int d = b0 - 4; d <= b0 + 4; ++d) { const double v = score (d, fine); if (v > bs) { bs = v; best = d; } }
        return bs <= -1.0 ? rp : t0 + best + (cont - c);
    }
    // CYCLIC: CYCLE-mittainen pala soi omalla sävelellään, ja seuraava alkaa siitä, mihin aika on ehtinyt
    bool renderCyclic (const Params& p, const Sample& s, double rate, bool loop, double lpA, double lpB, double& l, double& r)
    {
        const double srcPerOut = s.rate / fs;
        l = r = 0.0;
        if (cyLeft <= 0.0)
        {
            if (cyFin) return true;
            const double L0 = std::max (8.0, lv.cyLen * fs / (p.cyKey ? std::max (0.05, rate / srcPerOut) : 1.0));
            cyPrev = cySrc; cyPrevOn = ctr > 1;
            cyFin = timeEnded;   // loppu: viimeinen pala häivytetään hiljaisuuteen
            cySrc = readPos (p, s, loop, lpA, lpB);
            cyLeft += L0; cyAge = 0.0; cyF = std::max (0.0005 * fs, std::clamp ((double) p.cyFade, 0.0, 1.0) * L0);   // vähintään 0,5 ms: surina jää, naksu ei
            if (cyFin) { cyF = std::max (cyF, 0.002 * fs); cyLeft = cyF; }
        }
        Reader rd = reader; if (rd.interp == inHq) rd.interp = inNormal;
        const double rt = backward() ? -rate : rate;
        auto get = [&] (double x, double& a, double& b) { rd.read (x, rate, a, b); const double g = regionGain (x, s.rate); a *= g; b *= g; };
        if (cyFin) l = r = 0.0; else get (cySrc, l, r);
        if (cyAge < cyF)
        {
            const double t = cyAge / cyF; double a = 0, b = 0;
            if (cyPrevOn) get (cyPrev, a, b);
            else { a = l; b = r; }
            l = l * t + a * (1.0 - t); r = r * t + b * (1.0 - t);
        }
        cySrc += rt; cyPrev += rt; cyAge += 1.0; cyLeft -= 1.0;
        advanceTime (p, lv.speed * srcPerOut, loop, lpA, lpB);
        return false;
    }
    // FREEZE ja RESYNTH: yksi ulostulonäyte (mono -> molemmat kanavat; RESYNTHissä parilliset / parittomat osasävelet levitetään)
    bool renderSpectral (const Params& p, const Sample& s, const Sample* sB, double rate, bool loop, double lpA, double lpB, double& l, double& r)
    {
        const Spectral* sp = s.spec.get();
        const double srcPerOut = s.rate / fs;
        if (sp == nullptr || sp->frames < 2) { l = r = 0.0; return true; }
        const double ratio = rate / srcPerOut;   // sävelsuhde
        if (p.mode == emFreeze || p.mode == emMorph)
        {
            if (fz.needHop())
            {
                const double rp = readPos (p, s, loop, lpA, lpB);
                FreezeState::spectrumAt (*sp, rp / sp->hop, ratio, fs, magA.data());
                bool st = FreezeState::balanceAt (*sp, rp / sp->hop, ratio, fs, balA.data());
                if (p.mode == emMorph && sB != nullptr && sB->spec && sB->spec->frames > 1) st = morphInto (p, s, *sB, (rp - regA) / std::max (1.0, regB - regA), ratio, st);
                fz.hop (magA.data(), lv.blur, lv.shimmer, st ? balA.data() : nullptr);
            }
            fz.next (l, r);
        }
        else
        {
            if (rs.sliceLeft <= 0.0)
            {
                const double rp = readPos (p, s, loop, lpA, lpB);
                const int f = std::clamp ((int) std::lround (rp / sp->hop), 0, sp->frames - 1);
                const double root = s.rootHz > 20.0 ? s.rootHz : 220.0;
                const int n = lv.partials;
                for (int i = 0; i < kPeaks; ++i)
                {
                    double hz = sp->pkHz[(size_t) f * kPeaks + (size_t) i], a = sp->pkAmp[(size_t) f * kPeaks + (size_t) i];
                    if (i >= n || hz <= 0.0) { rs.tAmp[(size_t) i] = 0.0; continue; }
                    if (lv.rsStretch != 0.0) hz = root * std::pow (hz / root, 1.0 + lv.rsStretch);
                    hz *= ratio;
                    if (hz > 0.45 * fs) a = 0.0;
                    rs.tHz[(size_t) i] = hz; rs.tAmp[(size_t) i] = a;
                    if (rs.amp[(size_t) i] < 1e-4) rs.hz[(size_t) i] = hz;   // hiljainen oskillaattori hyppää suoraan
                }
                rs.sliceLeft = p.rsSlice > 0.001f ? p.rsSlice * fs : sp->hop / srcPerOut;
            }
            rs.sliceLeft -= 1.0;
            const double kG = 1.0 - std::exp (-1.0 / std::max (1.0, p.rsGlide * fs));
            const double kA = 1.0 - std::exp (-1.0 / std::max (1.0, (0.005 + 0.5 * lv.blur) * fs));
            const int n = lv.partials;
            double sl = 0, sr = 0;
            for (int i = 0; i < n; ++i)
            {
                double& a = rs.amp[(size_t) i];
                a += (rs.tAmp[(size_t) i] - a) * kA;
                rs.hz[(size_t) i] += (rs.tHz[(size_t) i] - rs.hz[(size_t) i]) * kG;
                if (a < 1e-5) continue;
                const double dt = rs.hz[(size_t) i] / fs;
                double& ph = rs.ph[(size_t) i];
                ph += dt; ph -= std::floor (ph);
                double v;
                switch (p.rsWave)
                {
                    case 1: v = 1.0 - 4.0 * std::abs (ph - 0.5); break;                                       // kolmio
                    case 2: v = 2.0 * ph - 1.0 - polyBlep (ph, dt); v *= 0.7; break;                          // saha
                    case 3: v = (ph < 0.5 ? 1.0 : -1.0) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + 0.5, 1.0), dt); v *= 0.6; break;   // kantti
                    default: v = fastSin (ph); break;
                }
                v *= a;
                if (i & 1) { sl += 0.8 * v; sr += 1.2 * v; } else { sl += 1.2 * v; sr += 0.8 * v; }
            }
            l = sl; r = sr;
        }
        advanceTime (p, lv.speed * srcPerOut, loop, lpA, lpB);
        timeEnded = false;   // spektrimoottorit eivät lopu ajan mukaan: lukukohta kiertää soittoalueella
        return false;
    }
    // MORPH: magA:n päälle sekoitus sample B:stä samasta suhteellisesta kohdasta. B viritetään A:n säveleen.
    //   BLEND = liuku A:sta B:hen, MULTIPLY = vain yhteiset taajuudet, VOCODE = B soi A:n puheella (A:n verho, B:n sävyt)
    // Stereokuva liukuu samalla A:sta B:hen (mono = keskellä). Palauttaa true, jos tulos on stereo.
    bool morphInto (const Params& p, const Sample& s, const Sample& B, double rel, double ratio, bool stA)
    {
        const double rb = s.rootHz > 20.0 && B.rootHz > 20.0 ? ratio * s.rootHz / B.rootHz : ratio;
        const double fB = std::clamp (rel, 0.0, 1.0) * (B.spec->frames - 1);
        FreezeState::spectrumAt (*B.spec, fB, rb, fs, magB.data());
        const bool stB = FreezeState::balanceAt (*B.spec, fB, rb, fs, envB.data());
        if (stA || stB)
        {
            const float mm = (float) lv.morph;
            for (size_t i = 0; i < (size_t) kSpecBins; ++i) { const float a = stA ? balA[i] : 0.5f, b = stB ? envB[i] : 0.5f; balA[i] = a + (b - a) * mm; }
        }
        morphMags (p, s, B);
        return stA || stB;
    }
    void morphMags (const Params& p, const Sample& s, const Sample& B)
    {
        const float m = (float) lv.morph, lev = B.peak > 1e-6f ? s.peak / B.peak : 1.0f;
        if (p.morphType == moBlend) { for (int b = 0; b < kSpecBins; ++b) magA[(size_t) b] += (magB[(size_t) b] * lev - magA[(size_t) b]) * m; return; }
        if (p.morphType == moVocode)
        {
            const int h = std::max (2, (int) (280.0 * kSpecN / fs));
            smoothSpectrum (magA.data(), envA.data(), h); smoothSpectrum (magB.data(), envB.data(), h);
        }
        double ea = 0, ex = 1e-18; float top = 1e-9f; for (auto v : magB) top = std::max (top, v);
        for (int b = 0; b < kSpecBins; ++b)
        {
            const size_t i = (size_t) b;
            const float x = p.morphType == moMultiply ? std::sqrt (magA[i] * magB[i]) : magB[i] * envA[i] / (envB[i] + 1e-3f * top);
            ea += (double) magA[i] * magA[i]; ex += (double) x * x; magB[i] = x;
        }
        const float g = (float) std::min (1e4, std::sqrt (ea / ex));   // sama voimakkuus kuin A:lla
        for (size_t i = 0; i < (size_t) kSpecBins; ++i) magA[i] += (magB[i] * g - magA[i]) * m;
    }
    static double polyBlep (double t, double dt)
    {
        if (dt <= 0.0) return 0.0;
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    void spawn (double src, double rt, double len, double gL, double gR, double frac = 0.0, int kind = 0)
    {
        if (len < 2.0) return;
        for (auto& g : grains)
            if (! g.on) { const double th = 2.0 * kPi / len; g.c0 = std::cos (th * (frac + 0.5)); g.c1 = std::cos (th * (frac - 0.5)); g.cf = 2.0 * std::cos (th);
                          g.on = true; g.src = src; g.rate = rt; g.len = len; g.k = frac; g.gL = (float) gL; g.gR = (float) gR; g.kind = kind; return; }
    }

    double fs = 48000.0; int idx = 0;
    enum State { Off, On, Fading } state = Off;
    int curNote = 60; float velocity = 1.0f; bool released = false; long startedAt = 0;
    EnvGen eg[kEnvs];
    Live lv;
    double rnd = 0.0, polyAT = 0.0, gLs = -1.0, gRs = 0.0; long ageS = 0;
    kh::Suodin filt[2];
    Reader reader;
    double pos = 0.0, regA = 0.0, regB = 0.0, fadeG = 1.0;
    int dir = 1; unsigned ctr = 0;
    // STRETCH / GRAIN
    std::array<Grain, 48> grains {};
    double timePos = 0.0, nextGrain = 0.0, grainNorm = 1.0; int tdir = 1; bool timeEnded = false;
    double lastSrc = -1.0, hzA = 0.0, hzHit = 0.0, hzB = -1.0, hzSp = 1.0, hzPre = 0.0, hzGrain = 0.0; bool inHit = false;   // POLY ja KEEP HITS
    double cySrc = 0.0, cyPrev = 0.0, cyLeft = 0.0, cyAge = 0.0, cyF = 1.0; bool cyPrevOn = false, cyFin = false;                // CYCLIC
    amiga::Paula paula; c64::Digi digi; double tonePh = 0.0, toneInc = 0.0;
    bool rvs = false; double addSt = 0.0, fullA = 0.0, fullB = 0.0;
    std::array<double, 3> xfFor { -1.0, -1.0, -1.0 }; double xfCorr = 0.0;
    std::vector<std::complex<float>> ring; long long ringW = 0; double ringEnv = 0.0, fbDc[2] {};   // GRAIN FEEDBACK
    std::array<std::vector<std::complex<float>>, 3> fbuf; int nextBuf = 0;               // KEEP FORMANT: kaksi soi, kolmas laskettavana
    std::array<float, kSpecBins> magA {}, magB {}, envA {}, envB {}, balA {};
    bool filtWas = true; double fbPre = 0.0, fbPost = 0.0;
    Rng rng;
    FreezeState fz; ResynthState rs;
};

// ---------------------------------------------------------------------------
class Engine
{
public:
    static constexpr int kVoices = 24;
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int i = 0; i < kVoices; ++i) voices[(size_t) i].prepare (fs, i);
        for (int k = 0; k < kLfos; ++k) lfos[(size_t) k].prepare (fs, (uint32_t) (101 + 37 * k));
        (void) ksamp::SincTable::get(); (void) c64::Levels::get(); (void) FftTable::get();   // taulukot valmiiksi ennen äänisäiettä
    }
    void setParams (const Params& p) { params = p; }
    const Params& getParams() const { return params; }
    // eripituinen sample: vanhat äänet häivytetään, niiden rajat eivät päde uuteen dataan
    void setSample (const Sample* s) { const int len = s != nullptr ? s->length : 0; if (len != sampleLen) for (auto& v : voices) v.steal(); sampleLen = len; sample = s; }
    void setSampleB (const Sample* s) { sampleB = s; }
    // SLICE-kuvio: palan numero, kRest (tauko) tai kTie (edellinen jatkuu); rev = takaperin
    static constexpr int kRest = -1, kTie = -2;
    void setSeqStep (int i, int slice, bool rev) { if (i >= 0 && i < kSeqSteps) { seqSlice[(size_t) i] = slice; seqRev[(size_t) i] = rev; } }
    int seqStep() const { return seqHeld > 0 ? seqShown : -1; }
    const Sample* getSample() const { return sample; }

    void noteOn (int note, float vel)
    {
        // LFO RETRIG: uusi fraasi (ei pidettyjä nuotteja) aloittaa LFO:n alusta
        if (seqMode()) { seqOnNote (note, vel); return; }
        bool anyHeld = false; for (auto& v : voices) if (! v.isOff() && v.isHeld()) anyHeld = true;
        if (! anyHeld) for (int k = 0; k < kLfos; ++k) if (params.lfo[(size_t) k].retrig) lfos[(size_t) k].restart();
        Ctx c = ctx();
        // sama nuotti soimassa: vanha häivytetään
        for (auto& v : voices) if (! v.isOff() && v.note() == note && v.isHeld()) v.steal();
        makeRoom();
        freeVoice().start (note, vel, ++stamp, c);
    }
    void noteOff (int note)
    {
        if (seqHeld > 0) { seqOffNote (note); return; }
        for (auto& v : voices)
            if (! v.isOff() && v.note() == note && v.isHeld()) { if (sustainOn) v.sustained = true; else v.release(); }
    }
    void sustainPedal (bool on)
    {
        sustainOn = on;
        if (! on && seqHeld > 0 && seqNotes == 0) seqStop();
        if (! on) for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); }
    }
    void pitchBend (double v) { bend = v * 2.0; }
    void modWheel (double v) { mw = v; }
    void aftertouch (double v) { at = v; }
    void polyPressure (int note, double v) { for (auto& vo : voices) if (! vo.isOff() && vo.note() == note) vo.pressure (v); }
    // isännän tempo ja positio (neljäsosina) lohkon alussa; playing = false -> tahdistetut LFO:t vapaina tempon mukaan
    void setTransport (double bpm, double ppq, bool playing) { tempo = bpm > 1.0 ? bpm : 120.0; ppqPos = ppq; hostPlaying = playing; done = 0; }
    kfx::Askeleet& steps (int k) { return seqs[(size_t) std::clamp (k, 0, kLfos - 1)]; }
    double lfoValue (int k) const { return lfos[(size_t) std::clamp (k, 0, kLfos - 1)].value(); }
    // FX-kohteiden modulaatio (globaalit lähteet: LFO:t ilman äänikohtaista FADEa, pyörä, kanava-aftertouch, makrot)
    void fxMods (double* out) const   // kFxSlots * 2: A, MIX
    {
        for (int i = 0; i < kFxSlots * 2; ++i) out[i] = 0.0;
        auto val = [this] (int s)
        {
            if (s >= msLfo1 && s <= msLfo3) return lfos[(size_t) (s - msLfo1)].value();
            if (s == msWheel) return mw;
            if (s == msAT) return at;
            if (s >= msMacro1 && s <= msMacro4) return (double) params.macro[(size_t) (s - msMacro1)];
            return 0.0;
        };
        for (const auto& m : params.mat)
            if (m.dst >= mdFx1A && m.dst <= mdFx4Mix && globalSrc (m.src) && m.src != msOff && m.amt != 0.0f)
                out[m.dst - mdFx1A] += val (m.src) * m.amt * (m.via != msOff ? (globalSrc (m.via) ? val (m.via) : 0.0) : 1.0);
    }
    double lfoPhase (int k) const { return lfos[(size_t) std::clamp (k, 0, kLfos - 1)].phase(); }
    void allNotesOff (bool hard) { seqHeld = seqNotes = 0; for (auto& v : voices) { if (hard) v.kill(); else v.release(); } }
    // viimeksi soitetun äänen lukukohta 0..1 (-1 = ei soi): käyttöliittymän soittokohta
    double playPos() const
    {
        const Voice* n = nullptr; for (auto& v : voices) if (! v.isOff() && (n == nullptr || v.age() > n->age())) n = &v;
        return n == nullptr || sample == nullptr || sample->length < 1 ? -1.0 : std::clamp (n->shownPos (params) / sample->length, 0.0, 1.0);
    }
    int activeVoices() const { int a = 0; for (auto& v : voices) a += v.isOff() ? 0 : 1; return a; }

    void render (float* L, float* R, int n)
    {
        while (n > 0)   // palat enintään 256 näytettä: LFO-puskuri pysyy pienenä
        {
            int m = std::min (n, 256);
            if (seqHeld > 0) { if (seqMode()) m = std::min (m, seqAdvance()); else seqStop(); }
            const int steps = (m + 15) / 16;
            for (int k = 0; k < kLfos; ++k)
            {
                const LfoP& lp = params.lfo[(size_t) k];
                const double beats = syncBeats (lp.sync);   // STEP SEQ: yksi askel
                const double hz = beats > 0.0 ? tempo / 60.0 / beats : std::max (0.001, (double) lp.rate);
                for (int j = 0; j < steps; ++j)
                {
                    const int len = std::min (16, m - j * 16);
                    double lock = -1.0;
                    if (beats > 0.0 && hostPlaying && ! lp.retrig)   // tahdistettu ja soitto käynnissä: vaihe isännän positiosta
                    {
                        const double cycBeats = beats * (lp.type == ltSteps ? std::clamp (lp.steps, 1, kSteps) : 1);
                        lock = (ppqPos + (done + j * 16 + len) / fs * tempo / 60.0) / cycBeats;
                    }
                    lfoBuf[(size_t) k][(size_t) j] = (float) lfos[(size_t) k].run (lp, hz, len, seqs[(size_t) k], lock);
                }
            }
            Ctx c = ctx();
            for (int k = 0; k < kLfos; ++k) c.lfo[k] = lfoBuf[(size_t) k].data();
            for (auto& v : voices) v.render (L, R, m, c);
            L += m; R += m; n -= m; done += m; seqFree += m / fs * tempo / 60.0;
        }
    }

private:
    // vain soivat äänet lasketaan (häipyvät eivät): muuten nopea mono-soitto jättäisi ääniä päälle. Päästetyt varastetaan ensin.
    void makeRoom()
    {
        for (;;)
        {
            int on = 0; Voice* old = nullptr;
            for (auto& v : voices)
            {
                if (! v.isOn()) continue;
                ++on;
                if (old == nullptr || (v.isHeld() ? 1 : 0) < (old->isHeld() ? 1 : 0) || (v.isHeld() == old->isHeld() && v.age() < old->age())) old = &v;
            }
            if (on < std::clamp (params.polyphony, 1, 16) || old == nullptr) return;
            old->steal();
        }
    }
    Voice& freeVoice()
    {
        for (auto& v : voices) if (v.isOff()) return v;
        Voice* old = nullptr;   // häipyvistä vanhin, muuten vanhin
        for (auto& v : voices) if (old == nullptr || (! v.isOn() && old->isOn()) || (v.isOn() == old->isOn() && v.age() < old->age())) old = &v;
        old->kill(); return *old;
    }
    // --- SLICE-kuvio: yksi kosketin soittaa paloja järjestyksessä. Isännän soidessa askeleet lukittuvat sen iskuihin,
    // muuten kuvio alkaa koskettimesta. Kosketin suhteessa FIRST KEYhin siirtää säveltä.
    bool seqMode() const { return params.seqOn && params.sliceMode != slOff; }
    double seqBeat() const { return hostPlaying ? ppqPos + done / fs * tempo / 60.0 : seqFree; }
    double seqLen() const { const double b = syncBeats (params.seqRate); return b > 0.0 ? b : 0.25; }
    void seqOnNote (int note, float vel)
    {
        const bool first = seqHeld == 0;
        if (seqNotes < (int) seqStack.size()) seqStack[(size_t) seqNotes++] = note;
        seqKey = note; seqVel = vel; seqHeld = 1;
        if (! first) return;
        for (int k = 0; k < kLfos; ++k) if (params.lfo[(size_t) k].retrig) lfos[(size_t) k].restart();
        seqFree = 0.0;
        const double q = seqBeat() / seqLen(), i = std::floor (q + 1e-6);
        seqLast = hostPlaying && q - i > 0.2 ? (long long) i : std::numeric_limits<long long>::min();   // selvästi askeleen yli: odotetaan seuraavaa
    }
    void seqOffNote (int note)
    {
        int w = 0; for (int i = 0; i < seqNotes; ++i) if (seqStack[(size_t) i] != note) seqStack[(size_t) w++] = seqStack[(size_t) i];
        seqNotes = w;
        if (w > 0) seqKey = seqStack[(size_t) w - 1];
        else if (! sustainOn) seqStop();
    }
    void seqStop() { seqHeld = seqNotes = 0; for (auto& v : voices) if (v.isOn() && v.seq) v.release(); }
    int seqAdvance()   // laukaisee askeleen, jos sen aika on; palauttaa näytteet seuraavaan
    {
        const double q = seqBeat() / seqLen(), i = std::floor (q + 1e-6);
        if ((long long) i != seqLast)
        {
            seqLast = (long long) i;
            const int n = std::clamp (params.seqSteps, 1, kSeqSteps), st = (int) (((seqLast % n) + n) % n), sl = seqSlice[(size_t) st];
            seqShown = st;
            if (sl != kTie) for (auto& v : voices) if (v.isOn() && v.seq) v.steal();
            if (sl >= 0) { Voice::Opts o; o.slice = sl; o.st = seqKey - params.sliceKey; o.flip = seqRev[(size_t) st]; makeRoom(); freeVoice().start (seqKey, seqVel, ++stamp, ctx(), o); }
        }
        return std::max (1, (int) std::ceil ((i + 1.0 - q) * seqLen() * 60.0 / tempo * fs - 1e-6));
    }
    std::array<int, kSeqSteps> seqSlice {}; std::array<bool, kSeqSteps> seqRev {};
    std::array<int, 16> seqStack {}; int seqNotes = 0, seqHeld = 0, seqKey = 36, seqShown = 0; float seqVel = 1.0f;
    double seqFree = 0.0; long long seqLast = 0;
    const Sample* sampleB = nullptr; int sampleLen = 0;

    Ctx ctx() const
    {
        Ctx c; c.p = &params; c.s = sample; c.b = sampleB; c.bpm = tempo; c.fs = fs; c.bend = bend; c.modWheel = mw; c.aftertouch = at;
        for (int k = 0; k < kLfos; ++k) c.lfoNow[k] = lfos[(size_t) k].value();
        return c;
    }
    std::array<Lfo, kLfos> lfos;
    std::array<kfx::Askeleet, kLfos> seqs;
    std::array<std::array<float, 16>, kLfos> lfoBuf {};
    double tempo = 120.0, ppqPos = 0.0, at = 0.0; bool hostPlaying = false; long long done = 0;
    std::array<Voice, kVoices> voices;
    Params params;
    const Sample* sample = nullptr;
    double fs = 48000.0, bend = 0.0, mw = 0.0;
    long stamp = 0;
    bool sustainOn = false;
};
} // namespace tk
