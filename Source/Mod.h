#pragma once
// Taikina: modulaatio (ei JUCEa).
//
//   ENV 1–3  verhot, kullakin tyyppi: ADSR (LOOP = attack-decay toistuu), BOUNCE (kirjaston Kaikuverho: isku ja
//            kiihtyvät / hidastuvat kaiut kuin pomppiva pallo), CHAIN (Ketjuverho: neljä ketjutettua decayta).
//            ENV 1 on aina VCA. BOUNCE ja CHAIN kulkevat portin (RELEASE) läpi, joten päästettäessä ääni vaimenee.
//   LFO 1–3  globaalit (yhteiset kaikille äänille, tahdistettavissa isännän tempoon). Tyypit: perusaallot, S&H,
//            DRIFT (pehmeä satunnainen), STEP SEQ (kirjaston Askeleet, 1–32 askelta, piirrettävä), BOUNCE
//            (Kaikuverho liipaistaan joka jakson alussa), kaaos: PENDULUM (Heiluri), LORENZ, RUNGLER,
//            3-BODY (KolmeKappaletta). FADE = äänikohtainen sisäänhäivytys (vibrato alkaa vähitellen).
//   MATRIX   8 riviä: lähde x määrä (x VIA-lähde) -> kohde. Lasketaan ohjausnopeudella (16 näytteen välein).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "Modulators.h"   // kirjasto: Kaikuverho, Ketjuverho, Heiluri, Lorenz, Rungler, KolmeKappaletta, Askeleet

namespace tk
{
struct Adsr { float a = 0.002f, d = 0.3f, s = 1.0f, r = 0.25f; };   // sekunteja, s = taso 0..1

enum EnvType { etAdsr = 0, etBounce, etChain, etCount };
enum LfoType { ltSine = 0, ltTri, ltSawUp, ltSawDown, ltSquare, ltSH, ltDrift, ltSteps, ltBounce, ltPendulum, ltLorenz, ltRungler, ltThreeBody, ltCount };
enum ModSrc { msOff = 0, msEnv1, msEnv2, msEnv3, msLfo1, msLfo2, msLfo3, msVel, msNote, msWheel, msAT, msRandom,
              msMacro1, msMacro2, msMacro3, msMacro4, msCount };
enum ModDst { mdOff = 0, mdPitch, mdScan, mdSpeed, mdFormant, mdStart, mdCutoff, mdReso, mdDrive, mdChar, mdAmp, mdPan,
              mdGrSize, mdGrDensity, mdGrSpray, mdGrPitchRnd, mdBlur, mdShimmer, mdPartials, mdStretch,
              mdFx1A, mdFx1Mix, mdFx2A, mdFx2Mix, mdFx3A, mdFx3Mix, mdFx4A, mdFx4Mix,
              mdDigiRate, mdDigiBits, mdCycle, mdMorph, mdFeedback, mdCount };   // FX-kohteet: vain globaalit lähteet. Uudet kohteet aina loppuun (tallennetut projektit)
constexpr int kEnvs = 3, kLfos = 3, kRows = 8, kMacros = 4, kSteps = kfx::Askeleet::kMax;

struct EnvP { int type = etAdsr; Adsr adsr; float x1 = 0.5f, x2 = 0.0f; bool loop = false; };
struct LfoP { int type = ltSine; float rate = 2.0f; int sync = 0; bool retrig = false; float fade = 0.0f, x1 = 0.5f, x2 = 0.0f; int steps = 16; float glide = 0.0f; };
struct MatRow { int src = msOff, dst = mdOff, via = msOff; float amt = 0.0f; };

// efektipaikat (Efektit.h): tyyppi ja kolme yleistä säädintä + MIX
enum FxType { fxOff = 0, fxDrive, fxChorus, fxEnsemble, fxFlanger, fxDelay, fxTape, fxGrainDelay, fxRoom, fxHall, fxPlate,
              fxBloom, fxBlackHole, fxSpectral, fxComp, fxEq, fxShift, fxGate, fxCount };
constexpr int kFxSlots = 4;
struct FxP { int type = fxOff; float a = 0.5f, b = 0.5f, c = 0.5f, mix = 0.3f; };
inline bool globalSrc (int s) { return s == msOff || (s >= msLfo1 && s <= msLfo3) || s == msWheel || s == msAT || (s >= msMacro1 && s <= msMacro4); }

// tahdistus: iskuja (neljäsosia) per jakso; 0 = vapaa (Hz)
inline double syncBeats (int i)
{
    static const double b[] = { 0, 16, 8, 4, 2, 1, 0.5, 0.25, 0.125, 4.0 / 3, 2.0 / 3, 1.0 / 3, 1.0 / 6, 1.5, 0.75, 0.375 };
    return i > 0 && i < (int) (sizeof (b) / sizeof (b[0])) ? b[i] : 0.0;
}
constexpr int kSyncCount = 16;

// ---------------------------------------------------------------------------
// ADSR (eksponentiaaliset vaiheet, attack lineaarinen); loop = attack-decay toistuu niin kauan kuin kosketin on alhaalla
struct Env
{
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage st = Idle; double v = 0.0;
    double aInc = 1, dK = 0, rK = 0, sus = 1; bool loop = false;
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
            case Decay:
                v = sus + (v - sus) * dK;
                if (std::abs (v - sus) < (loop ? 2e-3 : 1e-4)) { v = sus; st = loop && sus < 0.995 ? Attack : Sustain; }
                break;
            case Sustain: v = sus; break;
            case Release: v *= rK; if (v < 1e-5) { v = 0.0; st = Idle; } break;
            case Idle: break;
        }
        return v;
    }
};

// äänikohtainen verho, kolme tyyppiä
struct EnvGen
{
    void prepare (double sampleRate) { fs = sampleRate; bounce.prepare (fs); chain.prepare (fs); }
    void setup (const EnvP& e)
    {
        type = std::clamp (e.type, 0, (int) etCount - 1); loop = e.loop;
        adsr.set (e.adsr, fs); adsr.loop = loop && type == etAdsr;
        gate.set ({ 0.001f, 0.01f, 1.0f, e.adsr.r }, fs);
        if (type == etBounce)   // A = PING, D = GAP, S = FADE, X1 = ACCEL, X2 = JITTER
            bounce.set (std::clamp ((double) e.adsr.a, 0.01, 2.6), kfx::Kaikuverho::isku, std::clamp ((double) e.adsr.d, 0.005, 2.2), 36,
                        e.adsr.s, e.x1 * 2.0 - 1.0, 0.0, e.x2, 0.5, 0.6);
        else if (type == etChain)   // D = TIME, S = THRESH, X1 = SKEW, X2 = TILT
            chain.set (std::max (0.005, (double) e.adsr.d), std::clamp ((double) e.adsr.s, 0.01, 0.9), e.x1 * 2.0 - 1.0, e.x2 * 2.0 - 1.0, loop);
    }
    void on()
    {
        adsr.v = 0.0; gate.v = 0.0; adsr.gateOn(); gate.gateOn();
        if (type == etBounce) bounce.trigger (1.0);
        if (type == etChain) chain.trigger();
        t = 0; out = 0.0;
    }
    void off() { adsr.gateOff(); gate.gateOff(); }
    double tick()
    {
        ++t;
        switch (type)
        {
            case etBounce:
            {
                const double g = gate.tick();
                const auto o = bounce.tick();
                if (loop && ! bounce.active() && gate.st != Env::Release) bounce.trigger (1.0);
                out = std::max (0.0, o.main) * g;
                break;
            }
            case etChain: { const double g = gate.tick(); out = chain.tick() * g; break; }
            default: out = adsr.tick(); break;
        }
        return out;
    }
    // ääni voi loppua (vain ENV 1:lle merkityksellinen)
    bool done() const
    {
        if (type == etAdsr) return adsr.st == Env::Idle || (adsr.st == Env::Sustain && adsr.sus < 1e-5);   // SUSTAIN 0: ääni vapautuu heti, kun decay on ohi
        if (gate.st == Env::Idle) return true;
        if (loop || t < 64) return false;
        if (type == etBounce) return ! bounce.active();
        return chain.output() < 1e-5;
    }
    bool releasing() const { return type == etAdsr ? adsr.st == Env::Release : gate.st == Env::Release; }
    void kill() { adsr.st = Env::Idle; adsr.v = 0.0; gate.st = Env::Idle; gate.v = 0.0; out = 0.0; }

    double fs = 48000.0, out = 0.0;
    int type = etAdsr; bool loop = false; long t = 0;
    Env adsr, gate;
    kfx::Kaikuverho bounce;
    kfx::Ketjuverho chain;
};

// ---------------------------------------------------------------------------
// Globaali LFO. run(n) etenee n näytettä ja palauttaa arvon (-1..1; BOUNCE 0..1).
class Lfo
{
public:
    void prepare (double sampleRate, uint32_t seed)
    {
        fs = sampleRate; rs = seed * 2654435761u + 1u;
        heil.prepare (fs, seed + 5); lor.prepare (fs); rung.prepare (fs); kk.prepare (fs, seed + 9); bounce.prepare (fs);
        ph = 0.0; a = rnd(); b = rnd(); val = 0.0;
    }
    void restart() { ph = 0.0; wrapped = true; }
    double phase() const { return ph; }
    double value() const { return val; }
    // hz = jaksoa sekunnissa (STEP SEQ: askelta sekunnissa), lock >= 0: vaihe tahdistettuna isännän positioon
    double run (const LfoP& p, double hz, int n, kfx::Askeleet& seq, double lock = -1.0)
    {
        const int type = std::clamp (p.type, 0, (int) ltCount - 1);
        if (type != lastType) { lastType = type; wrapped = true; if (type == ltBounce) bounce.reset(); }
        seq.set (p.steps, p.glide);
        const double cyc = type == ltSteps ? hz / std::max (1, seq.length()) : hz;
        const double x1 = std::clamp ((double) p.x1, 0.0, 1.0), x2 = std::clamp ((double) p.x2, 0.0, 1.0);
        // vaihe
        double nph = lock >= 0.0 ? lock - std::floor (lock) : ph + cyc * n / fs;
        if (lock < 0.0 && nph >= 1.0) { nph -= std::floor (nph); wrapped = true; }
        else if (lock >= 0.0 && nph < ph - 1e-9) wrapped = true;
        ph = nph;
        if (wrapped)
        {
            wrapped = false;
            a = b;
            if (type == ltDrift) b = std::clamp (a + rnd() * (0.05 + 1.95 * x1), -1.0, 1.0);
            else b = rnd();
            if (type == ltBounce)
            {
                const double per = 1.0 / std::max (0.01, cyc);
                bounce.set (std::clamp (per * 0.08, 0.01, 2.6), kfx::Kaikuverho::isku, std::clamp (per * 0.22, 0.005, 2.2), 36,
                            0.55 + 0.45 * x2, x1 * 2.0 - 1.0, 0.0, 0.0, 0.5, 0.6);
                bounce.trigger (1.0);
            }
        }
        const double q = ph + (type <= ltSquare ? x2 : 0.0);
        const double f = q - std::floor (q);
        switch (type)
        {
            case ltSine: val = std::sin (2.0 * 3.14159265358979 * f); break;
            case ltTri: { const double k = std::clamp (x1, 0.02, 0.98); val = f < k ? -1.0 + 2.0 * f / k : 1.0 - 2.0 * (f - k) / (1.0 - k); break; }
            case ltSawUp: val = 2.0 * f - 1.0; break;
            case ltSawDown: val = 1.0 - 2.0 * f; break;
            case ltSquare: val = f < std::clamp (x1, 0.02, 0.98) ? 1.0 : -1.0; break;
            case ltSH:   // x1 = SMOOTH (liukuma jakson osuutena)
            {
                const double sm = x1 * 0.999;
                if (sm < 0.01) val = b;
                else { double t = std::min (1.0, ph / sm); t = t * t * (3.0 - 2.0 * t); val = a + (b - a) * t; }
                break;
            }
            case ltDrift: { const double t = ph * ph * (3.0 - 2.0 * ph); val = a + (b - a) * t; break; }
            case ltSteps: val = seq.value (ph); break;
            case ltBounce: for (int i = 0; i < n; ++i) val = std::max (0.0, bounce.tick().main); break;
            case ltPendulum:
                heil.set (hz, 0.0, 0.6, 1.0 + 3.0 * x1, 0.5 + 1.5 * x1);
                for (int i = 0; i < n; ++i) heil.tick();
                val = (1.0 - x2) * heil.out1() + x2 * heil.tipX();
                break;
            case ltLorenz:
                lor.set (hz * 2.0, 10.0 + 50.0 * x1);
                for (int i = 0; i < n; ++i) lor.tick();
                val = (1.0 - x2) * lor.outX() + x2 * lor.outZ();
                break;
            case ltRungler:
                rung.set (hz, hz * (1.3 + 4.7 * x1), 1.0, 1.0, x2 > 0.5);
                for (int i = 0; i < n; ++i) rung.tick();
                val = rung.cv() * 2.0 - 1.0;
                break;
            case ltThreeBody:
                kk.set (hz * 6.0, x1, x2);
                for (int i = 0; i < n; ++i) kk.tick();
                val = kk.x (0);
                break;
            default: val = 0.0; break;
        }
        val = std::clamp (val, -1.0, 1.0);
        return val;
    }

private:
    double rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) * (1.0 / 8388608.0) - 1.0; }
    double fs = 48000.0, ph = 0.0, a = 0.0, b = 0.0, val = 0.0;
    uint32_t rs = 1;
    int lastType = -1; bool wrapped = true;
    kfx::Heiluri heil; kfx::Lorenz lor; kfx::Rungler rung; kfx::KolmeKappaletta kk; kfx::Kaikuverho bounce;
};

// kohteiden skaalaus (määrä 100 %): ks. ParamDefs.h dstNames / ohjeet
struct ModScale
{
    static constexpr double pitchSt = 24.0, formantSt = 24.0, cutoffOct = 8.0, sizeOct = 4.0, densOct = 4.0;
    static constexpr double digiOct = 3.0, digiBits = 7.0, cycleOct = 4.0;
    static constexpr double speed = 2.0, spraySec = 0.5, pitchRndC = 1200.0, partials = 64.0;
};
} // namespace tk
