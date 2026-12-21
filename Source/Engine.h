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
#include <cstdint>
#include <vector>
#include "Sample.h"
#include "Suotimet.h"   // kirjasto: kaikki suotimet yhden valitsimen takana
#include "Sampler.h"    // kirjasto: ksamp::SincTable (HQ-interpolointi)
#include "Mod.h"
#include "C64Digi.h"

namespace tk
{
enum EngineMode { emClassic = 0, emStretch, emGrain, emFreeze, emResynth, emDigi, emCyclic, emCount };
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
    double src = 0.0, rate = 1.0; int len = 0, k = 0; float gL = 1.0f, gR = 1.0f; bool on = false;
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
    const Params* p = nullptr; const Sample* s = nullptr; double fs = 48000.0; double bend = 0.0, modWheel = 0.0, aftertouch = 0.0;
    const float* lfo[kLfos] {};    // LFO-arvot tämän palan ohjausaskelille (16 näytettä)
    double lfoNow[kLfos] {};       // viimeisin arvo (nuotin alussa)
};
// moduloitavat arvot äänessä (päivitetään ohjausnopeudella)
struct Live
{
    double scan = 0, speed = 1, formant = 0, grSize = 0.08, grDensity = 30, grSpray = 0.02, grPitchRnd = 0, blur = 0.5, shimmer = 0, rsStretch = 0;
    int partials = 24;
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
        state = Off;
    }
    bool isOff() const { return state == Off; }
    bool isHeld() const { return state == On && ! released; }
    int note() const { return curNote; }
    long age() const { return startedAt; }
    double level() const { return eg[0].out; }
    double shownPos (const Params& p) const { return p.mode == emClassic || p.mode == emDigi ? pos : timePos; }
    void pressure (double v) { polyAT = v; }
    bool sustained = false;

    void start (int n, float vel, long stamp, const Ctx& c)
    {
        const Params& p = *c.p;
        curNote = n; velocity = vel; released = false; sustained = false; startedAt = stamp;
        state = On; fadeG = 1.0; dir = 1;
        for (int k = 0; k < kEnvs; ++k) { eg[k].setup (p.env[(size_t) k]); eg[k].on(); }
        filt[0].reset(); filt[1].reset();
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
            if (p.sliceMode != slOff)   // kosketin valitsee palan
            {
                std::array<double, kMaxSlices + 1> sl; const int cnt = slices (p, *c.s, regA, regB, sl);
                int k = n - p.sliceKey;
                if (k < 0 || k >= cnt) { state = Off; return; }
                if (p.sliceRnd > 0.0f && rng.uni() < p.sliceRnd) k = std::min (cnt - 1, (int) (rng.uni() * cnt));
                const double end = p.sliceOn ? regB : sl[(size_t) k + 1];
                regA = sl[(size_t) k]; regB = end;
            }
            pos = p.reverse ? regB - 1.0 : regA;
            if (startMod != 0.0) pos = std::clamp (pos + (p.reverse ? -startMod : startMod) * len, regA, std::max (regA, regB - 1.0));
            dir = p.reverse ? -1 : 1;
            timePos = pos; tdir = 1;
        }
        for (auto& g : grains) g.on = false;
        nextGrain = 0.0; timeEnded = false; lastSrc = -1.0; hzA = 0.0; hzB = -1.0; cyLeft = 0.0; cyPrevOn = false;
        digi.reset ((uint32_t) (stamp * 40503u + 7u));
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
        const double st0 = (p.sliceMode != slOff ? 0.0 : p.keytrack * (curNote - rootN)) + p.tune + 0.01 * p.fine + c.bend;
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
        const double xf = loop && p.loopMode == lpForward ? std::clamp ((double) p.xfade, 0.0, 0.5) * lpLen : 0.0;
        double rate = 1.0, tgL = 1.0, tgR = 1.0;
        const bool direct = p.mode == emClassic || p.mode == emDigi;   // lukukohta kulkee sävelen tahdissa
        const double digiIn = (s.peak > 1e-6f ? 1.0 / s.peak : 1.0) * std::pow (10.0, p.digi.crunch * 24.0 / 20.0);   // koko bittialue käyttöön
        const double digiOut = std::min (1.0, (double) s.peak) * std::pow (10.0, -p.digi.crunch * 12.0 / 20.0);
        // luku kohdasta x: loopin saumassa ristihäivytys alun edeltävään kohtaan
        auto readAt = [&] (double x, double rt, double& l, double& r)
        {
            reader.read (x, rt, l, r);
            if (xf > 0.0 && x >= lpB - xf && x < lpB)
            {
                const double t = (x - (lpB - xf)) / xf;
                double l2, r2; reader.read (x - lpLen, rt, l2, r2);
                const double ga = std::cos (t * kPi * 0.5), gb = std::sin (t * kPi * 0.5);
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
                lv.scan = p.scan + md[mdScan]; lv.speed = p.speed + md[mdSpeed] * ModScale::speed;
                lv.formant = p.formant + md[mdFormant] * ModScale::formantSt;
                lv.grSize = std::clamp (p.grSize * std::exp2 (md[mdGrSize] * ModScale::sizeOct), 0.003, 2.0);
                lv.grDensity = std::clamp (p.grDensity * std::exp2 (md[mdGrDensity] * ModScale::densOct), 0.5, 400.0);
                lv.grSpray = std::max (0.0, p.grSpray + md[mdGrSpray] * ModScale::spraySec);
                lv.grPitchRnd = std::max (0.0, p.grPitchRnd + md[mdGrPitchRnd] * ModScale::pitchRndC);
                lv.blur = std::clamp (p.blur + md[mdBlur], 0.0, 1.0); lv.shimmer = std::clamp (p.shimmer + md[mdShimmer], 0.0, 1.0);
                lv.rsStretch = std::clamp (p.rsStretch + md[mdStretch], -1.0, 1.0);
                lv.partials = std::clamp ((int) std::lround (p.rsPartials + md[mdPartials] * ModScale::partials), 1, kPeaks);
                lv.digiRate = std::clamp (p.digi.rate * std::exp2 (md[mdDigiRate] * ModScale::digiOct), 500.0, 44100.0);
                lv.digiBits = std::clamp ((int) std::lround (p.digi.bits + md[mdDigiBits] * ModScale::digiBits), 1, 8);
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
            if (p.mode == emFreeze || p.mode == emResynth)
            {
                ended = renderSpectral (p, s, rate, loop, lpA, lpB, l, r);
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
                else
                {
                    c64::DigiParams d = p.digi; d.rate = lv.digiRate; d.bits = lv.digiBits;
                    digi.tick (d, rate * fs / s.rate, fs, [&] (double t, double per, double& a, double& b)
                    { readAt (pos + dir * rate * t, rate * per, a, b); a *= digiIn; b *= digiIn; }, l, r);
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
            // reunan pehmennys: alku- ja loppuhäivytys 2 ms (ei naksua kesken aaltomuodon)
            const double edge = std::min ({ 1.0, (pos - regA) / (0.002 * s.rate) + 0.0, (regB - pos) / (0.002 * s.rate) });
            const double eg0 = (loop || ! direct) ? 1.0 : std::max (0.0, edge);
            const double a1 = eg[0].tick(); eg[1].tick(); eg[2].tick();
            if (state == Fading) { fadeG *= kFade; if (fadeG < 1e-4) { state = Off; break; } }
            const double g = a1 * fadeG * eg0;
            const double fl = filt[0].process ((float) (l * g)), fr = filt[1].process ((float) (r * g));
            L[i] += (float) (fl * gLs); R[i] += (float) (fr * gRs);
            if (ended || (eg[0].done() && ctr > 16)) { state = Off; break; }
        }
    }

private:
    // STRETCH ja GRAIN: yksi ulostulonäyte. Palauttaa true, kun ääni on loppunut (aika ohi eikä rakeita soi).
    bool renderGrains (const Params& p, const Sample& s, double rate, bool loop, double lpA, double lpB, double& l, double& r)
    {
        const int len = s.length;
        const double srcPerOut = s.rate / fs;
        // --- uusi rae
        if (nextGrain <= 0.0 && ! timeEnded)
        {
            double rp = timePos + lv.scan * len;
            // lukukohta pysyy soittoalueella (kiertäen)
            const double A = loop ? lpA : regA, B = loop ? lpB : regB, W = std::max (1.0, B - A);
            if (rp >= B || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
            if (p.mode == emStretch || p.mode == emFreeze || p.mode == emResynth)
            {
                const int mi = p.stAlgo == saPoly || (p.stAlgo == saAuto && ! s.melodic()) ? -1 : s.markNear (rp);
                if (mi >= 0)   // PSOLA
                {
                    const double Pa = std::max (8.0, s.periodAt (mi));
                    const double F = std::exp2 (lv.formant / 12.0);
                    const double half = Pa / (F * srcPerOut);   // rakeen puolikas ulostulonäytteinä
                    spawn (s.marks[(size_t) mi] - Pa, F * srcPerOut, (int) (2.0 * half), 1.0, 1.0);
                    const double Tout = Pa / srcPerOut / std::max (1e-3, rate / srcPerOut);   // ulostulon jakso = lähteen jakso / sävelsuhde
                    nextGrain += Tout;
                    grainNorm = std::min (1.0, Tout / std::max (1.0, half));
                }
                else   // ei sävelkorkeutta: rakeinen venytys
                {
                    const int gl = std::max (64, (int) (std::clamp ((double) p.stWindow, 0.01, 0.4) * fs));
                    const double cont = lastSrc + 0.5 * gl * rate;   // tästä edellinen rae jatkuisi
                    double src = rp;
                    hitZone (p, s, rp, gl * rate, rate, srcPerOut);
                    if (lastSrc >= 0.0)
                    {
                        const bool hit = inHitZone (rp);
                        const double R = std::min (hit ? 0.006 * s.rate : 0.012 * s.rate, 0.25 * gl * rate);
                        if (std::abs (cont - rp) <= (hit && inHit ? 0.02 * s.rate : 1.5)) src = cont;   // iskussa tai alkuperäisellä nopeudella: täysin saumaton
                        else src = align (s, cont, rp, R, 0.5 * gl * rate);
                        if (! hit && hzB >= 0.0 && rp >= hzA && hzB < regB) src = std::min (src, hzB - gl * rate);   // seuraava isku ei vuoda etukäteen
                        inHit = hit;
                    }
                    else inHit = false;
                    lastSrc = src;
                    spawn (src, rate, gl, 1.0, 1.0);
                    nextGrain += 0.5 * gl;
                    grainNorm = 1.0;
                }
            }
            else   // GRAIN
            {
                const double sz = std::clamp (lv.grSize, 0.003, 2.0) * fs;
                const double dens = std::clamp (lv.grDensity, 0.5, 400.0);
                const double src = rp + rng.bi() * lv.grSpray * s.rate;
                const double pr = std::exp2 (rng.bi() * lv.grPitchRnd / 1200.0);
                const bool rev = rng.uni() < p.grReverse;
                const double pn = std::clamp (rng.bi() * p.grPanRnd, -1.0, 1.0);
                const double gR0 = std::sin ((pn + 1.0) * kPi * 0.25) * 1.41421356, gL0 = std::cos ((pn + 1.0) * kPi * 0.25) * 1.41421356;
                const double gr = rate * pr;
                spawn (rev ? src + gr * sz : src, rev ? -gr : gr, (int) sz, gL0, gR0);
                nextGrain += fs / dens * (0.75 + 0.5 * rng.uni());   // pieni ajoitushajonta: ei kampasuodinta
                grainNorm = 1.0 / std::sqrt (std::max (1.0, dens * sz / fs * 0.5));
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
            const double x = (g.k + 0.5) / g.len;
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * x);
            double a, b; rd.read (g.src + g.k * g.rate, g.rate, a, b);
            sl += a * w * g.gL; sr += b * w * g.gR;
            if (++g.k >= g.len) g.on = false;
        }
        l = sl * grainNorm; r = sr * grainNorm;
        // --- aika etenee
        double sp = lv.speed;
        if (p.mode == emStretch && hzB >= 0.0)   // KEEP HITS: isku omalla nopeudellaan, väli venyy enemmän
        {
            double rp = timePos + lv.scan * len; const double A = loop ? lpA : regA, W = std::max (1.0, (loop ? lpB : regB) - A);
            if (rp >= A + W || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
            if (rp >= hzB || rp < hzA) hitZone (p, s, rp, hzGrain, rate, srcPerOut);
            if (hzB >= 0.0) sp = inHitZone (rp) ? rate / srcPerOut : hzSp;
        }
        timePos += tdir * sp * srcPerOut;
        if (loop)
        {
            const double W = lpB - lpA;
            if (p.loopMode == lpPingPong)
            {
                if (timePos >= lpB) { timePos = 2.0 * lpB - timePos; tdir = -tdir; }
                else if (timePos < lpA) { timePos = 2.0 * lpA - timePos; tdir = -tdir; }
            }
            else if (W > 1.0)
            {
                if (timePos >= lpB) timePos -= W;
                else if (timePos < lpA) timePos += W;
            }
        }
        else if (timePos >= regB || timePos < regA - 1.0) timeEnded = true;
        return timeEnded && ! any;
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
    double align (const Sample& s, double cont, double rp, double R, double ov) const
    {
        const int n = s.length, w = std::min ((int) ov, 2048), c = (int) std::floor (cont), t0 = (int) std::floor (rp), rr = (int) R;
        if (w < 32 || rr < 2 || c < 0 || c + w >= n) return rp;
        const float* x = s.ch[0].data(); const float* y = s.ch[1].data();
        auto score = [&] (int d, int st)
        {
            const int q = t0 + d; if (q < 0 || q + w >= n) return -2.0;
            float xy = 0, yy = 1e-9f;
            for (int i = 0; i < w; i += st) { const float a = x[c + i] + y[c + i], b = x[q + i] + y[q + i]; xy += a * b; yy += b * b; }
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
            if (timeEnded) return true;
            const double L0 = std::max (8.0, lv.cyLen * fs / (p.cyKey ? std::max (0.05, rate / srcPerOut) : 1.0));
            cyPrev = cySrc; cyPrevOn = ctr > 1;
            cySrc = readPos (p, s, loop, lpA, lpB);
            cyLeft += L0; cyAge = 0.0; cyF = std::max (0.0005 * fs, std::clamp ((double) p.cyFade, 0.0, 1.0) * L0);   // vähintään 0,5 ms: surina jää, naksu ei
        }
        Reader rd = reader; if (rd.interp == inHq) rd.interp = inNormal;
        rd.read (cySrc, rate, l, r);
        if (cyAge < cyF)
        {
            const double t = cyAge / cyF; double a = 0, b = 0;
            if (cyPrevOn) rd.read (cyPrev, rate, a, b);
            else { a = l; b = r; }
            l = l * t + a * (1.0 - t); r = r * t + b * (1.0 - t);
        }
        cySrc += rate; cyPrev += rate; cyAge += 1.0; cyLeft -= 1.0;
        advanceTime (p, srcPerOut, loop, lpA, lpB);
        return false;
    }
    // lukukohta (lähteen näyte) ja ajan eteneminen: yhteinen rakeille ja spektrimoottoreille
    double readPos (const Params&, const Sample& s, bool loop, double lpA, double lpB) const
    {
        double rp = timePos + lv.scan * s.length;
        const double A = loop ? lpA : regA, B = loop ? lpB : regB, W = std::max (1.0, B - A);
        if (rp >= B || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
        return rp;
    }
    void advanceTime (const Params& p, double srcPerOut, bool loop, double lpA, double lpB)
    {
        timePos += tdir * lv.speed * srcPerOut;
        if (loop)
        {
            const double W = lpB - lpA;
            if (p.loopMode == lpPingPong)
            {
                if (timePos >= lpB) { timePos = 2.0 * lpB - timePos; tdir = -tdir; }
                else if (timePos < lpA) { timePos = 2.0 * lpA - timePos; tdir = -tdir; }
            }
            else if (W > 1.0) { if (timePos >= lpB) timePos -= W; else if (timePos < lpA) timePos += W; }
        }
        else if (timePos >= regB || timePos < regA - 1.0) timeEnded = true;
    }
    // FREEZE ja RESYNTH: yksi ulostulonäyte (mono -> molemmat kanavat; RESYNTHissä parilliset / parittomat osasävelet levitetään)
    bool renderSpectral (const Params& p, const Sample& s, double rate, bool loop, double lpA, double lpB, double& l, double& r)
    {
        const Spectral* sp = s.spec.get();
        const double srcPerOut = s.rate / fs;
        if (sp == nullptr || sp->frames < 2) { l = r = 0.0; return true; }
        const double ratio = rate / srcPerOut;   // sävelsuhde
        if (p.mode == emFreeze)
        {
            if (fz.needHop())
            {
                const double rp = readPos (p, s, loop, lpA, lpB);
                fz.hop (*sp, rp / kSpecHop, ratio, fs, lv.blur, lv.shimmer);
            }
            const float v = fz.next();
            l = r = v;
        }
        else
        {
            if (rs.sliceLeft <= 0.0)
            {
                const double rp = readPos (p, s, loop, lpA, lpB);
                const int f = std::clamp ((int) std::lround (rp / kSpecHop), 0, sp->frames - 1);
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
                rs.sliceLeft = p.rsSlice > 0.001f ? p.rsSlice * fs : kSpecHop / srcPerOut;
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
        advanceTime (p, srcPerOut, loop, lpA, lpB);
        timeEnded = false;   // spektrimoottorit eivät lopu ajan mukaan: lukukohta kiertää soittoalueella
        return false;
    }
    static double polyBlep (double t, double dt)
    {
        if (dt <= 0.0) return 0.0;
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    void spawn (double src, double rt, int len, double gL, double gR)
    {
        if (len < 2) return;
        for (auto& g : grains)
            if (! g.on) { g.on = true; g.src = src; g.rate = rt; g.len = len; g.k = 0; g.gL = (float) gL; g.gR = (float) gR; return; }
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
    double cySrc = 0.0, cyPrev = 0.0, cyLeft = 0.0, cyAge = 0.0, cyF = 1.0; bool cyPrevOn = false;                // CYCLIC
    c64::Digi digi;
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
        (void) ksamp::SincTable::get(); (void) c64::Levels::get();   // taulukot valmiiksi ennen äänisäiettä
    }
    void setParams (const Params& p) { params = p; }
    const Params& getParams() const { return params; }
    void setSample (const Sample* s) { sample = s; }
    const Sample* getSample() const { return sample; }

    void noteOn (int note, float vel)
    {
        // LFO RETRIG: uusi fraasi (ei pidettyjä nuotteja) aloittaa LFO:n alusta
        bool anyHeld = false; for (auto& v : voices) if (! v.isOff() && v.isHeld()) anyHeld = true;
        if (! anyHeld) for (int k = 0; k < kLfos; ++k) if (params.lfo[(size_t) k].retrig) lfos[(size_t) k].restart();
        Ctx c = ctx();
        // sama nuotti soimassa: vanha häivytetään
        for (auto& v : voices) if (! v.isOff() && v.note() == note && v.isHeld()) v.steal();
        int active = 0; for (auto& v : voices) if (! v.isOff()) ++active;
        if (active >= std::clamp (params.polyphony, 1, 16))   // varastetaan vanhin
        {
            Voice* old = nullptr;
            for (auto& v : voices) if (! v.isOff() && (old == nullptr || v.age() < old->age())) old = &v;
            if (old) old->steal();
        }
        for (auto& v : voices) if (v.isOff()) { v.start (note, vel, ++stamp, c); return; }
        Voice* old = &voices[0];
        for (auto& v : voices) if (v.age() < old->age()) old = &v;
        old->kill(); old->start (note, vel, ++stamp, c);
    }
    void noteOff (int note)
    {
        for (auto& v : voices)
            if (! v.isOff() && v.note() == note && v.isHeld()) { if (sustainOn) v.sustained = true; else v.release(); }
    }
    void sustainPedal (bool on)
    {
        sustainOn = on;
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
    void allNotesOff (bool hard) { for (auto& v : voices) { if (hard) v.kill(); else v.release(); } }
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
            const int m = std::min (n, 256);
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
            L += m; R += m; n -= m; done += m;
        }
    }

private:
    Ctx ctx() const
    {
        Ctx c; c.p = &params; c.s = sample; c.fs = fs; c.bend = bend; c.modWheel = mw; c.aftertouch = at;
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
