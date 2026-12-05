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
//   FREEZE ja RESYNTH: ks. Spectrum.h (spektrin jäädytys, Panharmonium-henkinen oskillaattoripankki).
// Äänet: 16 (24 paikkaa varastamisen häivytyksille), ENV 1 = VCA, ENV 2 = suodin.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Sample.h"
#include "Suotimet.h"   // kirjasto: kaikki suotimet yhden valitsimen takana
#include "Sampler.h"    // kirjasto: ksamp::SincTable (HQ-interpolointi)

namespace tk
{
enum EngineMode { emClassic = 0, emStretch, emGrain, emFreeze, emResynth, emCount };
enum Interp { inNormal = 0, inHq, inVintage, inCount };
enum LoopMode { lpOff = 0, lpForward, lpPingPong, lpCount };

struct Adsr { float a = 0.002f, d = 0.3f, s = 1.0f, r = 0.25f; };   // sekunteja, s = taso 0..1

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
    int filterType = kh::Suodin::tMoog; float cutoff = 18000.0f, reso = 0.0f, drive = 0.0f, luonne = 0.5f, fkey = 0.5f, fenv = 0.0f, fvel = 0.0f;
    Adsr env1 { 0.002f, 0.3f, 1.0f, 0.25f }, env2 { 0.005f, 0.4f, 0.0f, 0.3f };
    float level = 0.0f, pan = 0.0f, velAmp = 0.7f;   // dB, -1..1
    int polyphony = 16;
};

// ---------------------------------------------------------------------------
// ADSR (eksponentiaaliset vaiheet, attack lineaarinen)
struct Env
{
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage st = Idle; double v = 0.0;
    double aInc = 1, dK = 0, rK = 0, sus = 1;
    void set (const Adsr& p, double fs)
    {
        aInc = 1.0 / std::max (1.0, p.a * fs);
        dK = std::exp (-4.6 / std::max (1.0, p.d * fs));
        rK = std::exp (-4.6 / std::max (1.0, p.r * fs));
        sus = std::clamp ((double) p.s, 0.0, 1.0);
    }
    void gateOn() { st = Attack; }
    void gateOff() { if (st != Idle) st = Release; }
    double tick()
    {
        switch (st)
        {
            case Attack: v += aInc; if (v >= 1.0) { v = 1.0; st = Decay; } break;
            case Decay: v = sus + (v - sus) * dK; if (std::abs (v - sus) < 1e-4) { v = sus; st = Sustain; } break;
            case Sustain: v = sus; break;
            case Release: v *= rK; if (v < 1e-5) { v = 0.0; st = Idle; } break;
            default: break;
        }
        return v;
    }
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
struct Ctx { const Params* p = nullptr; const Sample* s = nullptr; double fs = 48000.0; double bend = 0.0, modWheel = 0.0; };

class Voice
{
public:
    void prepare (double sampleRate, int index)
    {
        fs = sampleRate; idx = index;
        filt[0].prepare (fs, (uint32_t) (index * 2 + 1)); filt[1].prepare (fs, (uint32_t) (index * 2 + 2));
        rng.s = 0x12345u + (uint32_t) index * 7919u;
        state = Off;
    }
    bool isOff() const { return state == Off; }
    bool isHeld() const { return state == On && ! released; }
    int note() const { return curNote; }
    long age() const { return startedAt; }
    double level() const { return e1.v; }
    bool sustained = false;

    void start (int n, float vel, long stamp, const Ctx& c)
    {
        const Params& p = *c.p;
        curNote = n; velocity = vel; released = false; sustained = false; startedAt = stamp;
        state = On; fadeG = 1.0; dir = 1;
        e1.gateOn(); e2.gateOn(); e1.v = 0.0; e2.v = 0.0;
        filt[0].reset(); filt[1].reset();
        if (c.s != nullptr && c.s->length > 0)
        {
            const int len = c.s->length;
            const double a = std::clamp ((double) p.start, 0.0, 1.0) * len, b = std::clamp ((double) p.end, 0.0, 1.0) * len;
            regA = std::min (a, b); regB = std::max (a, b);
            pos = p.reverse ? regB - 1.0 : regA;
            dir = p.reverse ? -1 : 1;
            timePos = pos; tdir = 1;
        }
        for (auto& g : grains) g.on = false;
        nextGrain = 0.0; timeEnded = false;
        fz.reset ((uint32_t) (stamp * 2654435761u) ^ (uint32_t) (idx + 1)); rs.reset();
        ctr = 0;
    }
    void release() { released = true; e1.gateOff(); e2.gateOff(); }
    void steal() { if (state == On) state = Fading; }
    void kill() { state = Off; e1 = {}; e2 = {}; }

    void render (float* L, float* R, int n, const Ctx& c)
    {
        if (state == Off || c.s == nullptr || c.s->length <= 0) { if (state != Off && (c.s == nullptr || c.s->length <= 0)) state = Off; return; }
        const Params& p = *c.p;
        const Sample& s = *c.s;
        reader.s = &s; reader.interp = p.interp;
        e1.set (p.env1, fs); e2.set (p.env2, fs);
        const int ft = p.filterType;
        filt[0].setType (ft); filt[1].setType (ft);
        const double rootN = p.autoRoot ? (double) s.rootNote : (double) p.root;
        const double st = p.keytrack * (curNote - rootN) + p.tune + 0.01 * p.fine + c.bend;
        const double rate = std::exp2 (st / 12.0) * s.rate / fs;
        const double velA = 1.0 - p.velAmp * (1.0 - velocity);
        const double lvl = std::pow (10.0, p.level / 20.0) * velA;
        const double pan = std::clamp ((double) p.pan, -1.0, 1.0);
        const double gL = std::cos ((pan + 1.0) * kPi * 0.25) * 1.41421356, gR = std::sin ((pan + 1.0) * kPi * 0.25) * 1.41421356;
        const double kFade = std::exp (-1.0 / (0.004 * fs));
        // looppi
        const int len = s.length;
        double lpA = std::clamp ((double) p.loopStart, 0.0, 1.0) * len, lpB = std::clamp ((double) p.loopEnd, 0.0, 1.0) * len;
        if (lpA > lpB) std::swap (lpA, lpB);
        lpA = std::max (lpA, regA); lpB = std::min (lpB, regB);
        const bool loop = p.loopMode != lpOff && lpB - lpA >= 16.0;
        const double lpLen = lpB - lpA;
        const double xf = loop && p.loopMode == lpForward ? std::clamp ((double) p.xfade, 0.0, 0.5) * lpLen : 0.0;

        for (int i = 0; i < n; ++i)
        {
            if ((ctr++ & 15) == 0)   // ohjausnopeus: suodin
            {
                const double env2 = e2.v;
                const double fk = std::exp2 ((curNote - 60) / 12.0 * p.fkey);
                const double fv = std::exp2 (p.fvel * 4.0 * (velocity - 0.75));
                const double cut = std::clamp (p.cutoff * fk * fv * std::exp2 (p.fenv * 10.0 * env2), 16.0, 0.45 * fs);
                filt[0].set (cut, p.reso, p.drive, p.luonne, 0.3); filt[1].set (cut, p.reso, p.drive, p.luonne, 0.3);
            }
            double l = 0, r = 0;
            bool ended = false;
            if (p.mode == emFreeze || p.mode == emResynth)
            {
                ended = renderSpectral (p, s, rate, loop, lpA, lpB, l, r);
            }
            else if (p.mode != emClassic)
            {
                ended = renderGrains (p, s, rate, loop, lpA, lpB, l, r);
            }
            // --- CLASSIC
            else if (dir > 0 ? pos >= regB : pos < regA) ended = true;
            if (p.mode == emClassic && ! ended)
            {
                reader.read (pos, rate, l, r);
                if (xf > 0.0 && pos >= lpB - xf && pos < lpB)   // loopin sauma: ristihäivytys alun edeltävään kohtaan
                {
                    const double t = (pos - (lpB - xf)) / xf;
                    double l2, r2; reader.read (pos - lpLen, rate, l2, r2);
                    const double ga = std::cos (t * kPi * 0.5), gb = std::sin (t * kPi * 0.5);
                    l = l * ga + l2 * gb; r = r * ga + r2 * gb;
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
            const double eg = (loop || p.mode != emClassic) ? 1.0 : std::max (0.0, edge);
            const double a1 = e1.tick(); e2.tick();
            if (state == Fading) { fadeG *= kFade; if (fadeG < 1e-4) { state = Off; break; } }
            const double g = a1 * lvl * fadeG * eg;
            const double fl = filt[0].process ((float) (l * g)), fr = filt[1].process ((float) (r * g));
            L[i] += (float) (fl * gL); R[i] += (float) (fr * gR);
            if (ended || (e1.st == Env::Idle && ctr > 16)) { state = Off; break; }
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
            double rp = timePos + (double) p.scan * len;
            // lukukohta pysyy soittoalueella (kiertäen)
            const double A = loop ? lpA : regA, B = loop ? lpB : regB, W = std::max (1.0, B - A);
            if (rp >= B || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
            if (p.mode == emStretch || p.mode == emFreeze || p.mode == emResynth)
            {
                const int mi = s.markNear (rp);
                if (mi >= 0)   // PSOLA
                {
                    const double Pa = std::max (8.0, s.periodAt (mi));
                    const double F = std::exp2 (p.formant / 12.0);
                    const double half = Pa / (F * srcPerOut);   // rakeen puolikas ulostulonäytteinä
                    spawn (s.marks[(size_t) mi] - Pa, F * srcPerOut, (int) (2.0 * half), 1.0, 1.0);
                    const double Tout = Pa / srcPerOut / std::max (1e-3, rate / srcPerOut);   // ulostulon jakso = lähteen jakso / sävelsuhde
                    nextGrain += Tout;
                    grainNorm = std::min (1.0, Tout / std::max (1.0, half));
                }
                else   // ei sävelkorkeutta: rakeinen venytys
                {
                    const int gl = (int) (0.06 * fs);
                    spawn (rp, rate, gl, 1.0, 1.0);
                    nextGrain += 0.5 * gl;
                    grainNorm = 1.0;
                }
            }
            else   // GRAIN
            {
                const double sz = std::clamp ((double) p.grSize, 0.003, 2.0) * fs;
                const double dens = std::clamp ((double) p.grDensity, 0.5, 400.0);
                const double src = rp + rng.bi() * p.grSpray * s.rate;
                const double pr = std::exp2 (rng.bi() * p.grPitchRnd / 1200.0);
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
        timePos += tdir * p.speed * srcPerOut;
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
    // lukukohta (lähteen näyte) ja ajan eteneminen: yhteinen rakeille ja spektrimoottoreille
    double readPos (const Params& p, const Sample& s, bool loop, double lpA, double lpB) const
    {
        double rp = timePos + (double) p.scan * s.length;
        const double A = loop ? lpA : regA, B = loop ? lpB : regB, W = std::max (1.0, B - A);
        if (rp >= B || rp < A) rp = A + std::fmod (std::fmod (rp - A, W) + W, W);
        return rp;
    }
    void advanceTime (const Params& p, double srcPerOut, bool loop, double lpA, double lpB)
    {
        timePos += tdir * p.speed * srcPerOut;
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
                fz.hop (*sp, rp / kSpecHop, ratio, fs, p.blur, p.shimmer);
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
                const int n = std::clamp (p.rsPartials, 1, kPeaks);
                for (int i = 0; i < kPeaks; ++i)
                {
                    double hz = sp->pkHz[(size_t) f * kPeaks + (size_t) i], a = sp->pkAmp[(size_t) f * kPeaks + (size_t) i];
                    if (i >= n || hz <= 0.0) { rs.tAmp[(size_t) i] = 0.0; continue; }
                    if (p.rsStretch != 0.0f) hz = root * std::pow (hz / root, 1.0 + p.rsStretch);
                    hz *= ratio;
                    if (hz > 0.45 * fs) a = 0.0;
                    rs.tHz[(size_t) i] = hz; rs.tAmp[(size_t) i] = a;
                    if (rs.amp[(size_t) i] < 1e-4) rs.hz[(size_t) i] = hz;   // hiljainen oskillaattori hyppää suoraan
                }
                rs.sliceLeft = p.rsSlice > 0.001f ? p.rsSlice * fs : kSpecHop / srcPerOut;
            }
            rs.sliceLeft -= 1.0;
            const double kG = 1.0 - std::exp (-1.0 / std::max (1.0, p.rsGlide * fs));
            const double kA = 1.0 - std::exp (-1.0 / std::max (1.0, (0.005 + 0.5 * p.blur) * fs));
            const int n = std::clamp (p.rsPartials, 1, kPeaks);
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
    Env e1, e2;
    kh::Suodin filt[2];
    Reader reader;
    double pos = 0.0, regA = 0.0, regB = 0.0, fadeG = 1.0;
    int dir = 1; unsigned ctr = 0;
    // STRETCH / GRAIN
    std::array<Grain, 48> grains {};
    double timePos = 0.0, nextGrain = 0.0, grainNorm = 1.0; int tdir = 1; bool timeEnded = false;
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
        (void) ksamp::SincTable::get();
    }
    void setParams (const Params& p) { params = p; }
    void setSample (const Sample* s) { sample = s; }
    const Sample* getSample() const { return sample; }

    void noteOn (int note, float vel)
    {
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
    void allNotesOff (bool hard) { for (auto& v : voices) { if (hard) v.kill(); else v.release(); } }
    int activeVoices() const { int a = 0; for (auto& v : voices) a += v.isOff() ? 0 : 1; return a; }

    void render (float* L, float* R, int n)
    {
        const Ctx c = ctx();
        for (auto& v : voices) v.render (L, R, n, c);
    }

private:
    Ctx ctx() const { Ctx c; c.p = &params; c.s = sample; c.fs = fs; c.bend = bend; c.modWheel = mw; return c; }
    std::array<Voice, kVoices> voices;
    Params params;
    const Sample* sample = nullptr;
    double fs = 48000.0, bend = 0.0, mw = 0.0;
    long stamp = 0;
    bool sustainOn = false;
};
} // namespace tk
