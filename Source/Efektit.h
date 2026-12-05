#pragma once
// Taikina: efektipaikat (ei JUCEa). 4 paikkaa sarjassa, kussakin yksi kirjaston efekti ja kolme yleistä
// säädintä (A, B, C, merkitys tyypin mukaan, ks. ParamDefs.h fxRows) sekä MIX.
// Efektiolio luodaan vasta kun tyyppi valitaan (isot kaiut varaavat muistia): plugin rakentaa sen viestisäikeessä
// makeFx-funktiolla ja vaihtaa äänisäikeelle lukituksetta (kuten samplen). Testit käyttävät samaa funktiota.
#include <algorithm>
#include <cmath>
#include <memory>
#include "Fx.h"            // kirjasto: Ensemble, Eq3
#include "JunoChorus.h"
#include "Modulators.h"    // Flanger, Trancegate
#include "Delays.h"        // Perusviive, Kasetti, Rakeviive
#include "Reverbs.h"       // Huone, Sali, Levy, MustaAukko, Spektrikaiku
#include "Pedaalikaiut.h"  // Kukinta
#include "Saturate.h"      // Saturaatio
#include "Dynamics.h"      // Kompressori
#include "Muuntajat.h"     // Taajuussiirto
#include "Mod.h"

namespace tk
{
struct FxCtx { double bpm = 120.0, ppq = -1.0; };   // ppq < 0: isäntä ei soita

// tahdistetut viiveajat (iskuina) A-säätimelle
inline double fxDelayBeats (float a)
{
    static const double b[] = { 0.25, 1.0 / 3, 0.5, 0.75, 2.0 / 3, 1.0, 1.5, 2.0, 3.0, 4.0 };
    return b[std::clamp ((int) std::lround (a * 9.0f), 0, 9)];
}
inline const char* fxDelayName (float a)
{
    static const char* n[] = { "1/16", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1/2 D", "1 BAR" };
    return n[std::clamp ((int) std::lround (a * 9.0f), 0, 9)];
}
inline double fxGateBeats (float a) { static const double b[] = { 0.125, 0.25, 0.5, 1.0 }; return b[std::clamp ((int) std::lround (a * 3.0f), 0, 3)]; }
inline const char* fxGateName (float a) { static const char* n[] = { "1/32", "1/16", "1/8", "1/4" }; return n[std::clamp ((int) std::lround (a * 3.0f), 0, 3)]; }
inline double fxShiftHz (float a) { const double v = a * 2.0 - 1.0; return v * v * v * 1000.0; }
inline double fxGrainSec (float a) { return 0.03 * std::pow (60.0, (double) a); }        // 30 ms .. 1,8 s
inline double fxHallSec (float b) { return 0.3 * std::pow (100.0, (double) b); }         // 0,3 .. 30 s
inline double fxFlangerHz (float a) { return 0.02 * std::pow (250.0, (double) a); }      // 0,02 .. 5 Hz
inline double fxSpectralSec (float a) { return 0.5 + 19.5 * (double) a * a; }

class FxUnit
{
public:
    virtual ~FxUnit() = default;
    virtual void set (const FxP& p, const FxCtx& c) = 0;
    virtual void process (float* L, float* R, int n, const FxCtx& c) = 0;
    int type = fxOff;
};

// efekti, jolla on oma process(float&, float&); kuiva/märkä-sekoitus kääreessä (dryWet) tai efektissä itsessään
template <class F, bool dryWet>
class StereoFx : public FxUnit
{
public:
    F fx; float mix = 0.3f;
    void process (float* L, float* R, int n, const FxCtx&) override
    {
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            fx.process (l, r);
            if (dryWet) { L[i] += (l - L[i]) * mix; R[i] += (r - R[i]) * mix; }
            else { L[i] = l; R[i] = r; }
        }
    }
};

struct FxDrive : FxUnit
{
    kfx::Saturaatio s;
    void set (const FxP& p, const FxCtx&) override
    {
        kfx::Saturaatio::Params q; q.model = std::clamp ((int) (p.c * 3.999f), 0, (int) kfx::smCount - 1);
        q.drive = p.a; q.tone = p.b * 2.0 - 1.0; q.mix = p.mix; s.set (q);
    }
    void process (float* L, float* R, int n, const FxCtx&) override
    { for (int i = 0; i < n; ++i) { double l = L[i], r = R[i]; s.process (l, r); L[i] = (float) l; R[i] = (float) r; } }
};
struct FxChorus : StereoFx<kfx::JunoChorus, true>
{ void set (const FxP& p, const FxCtx&) override { fx.setMode (1 + std::clamp ((int) (p.a * 2.999f), 0, 2)); mix = p.mix; } };
struct FxEnsemble : StereoFx<kfx::Ensemble, true>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a); mix = p.mix; } };
struct FxFlanger : StereoFx<kfx::Flanger, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (0, fxFlangerHz (p.a), p.b, 0.5, p.c * 1.9 - 0.95, p.mix * 0.5, 0.5); } };
struct FxDelay : StereoFx<kfx::Perusviive, false>
{
    void set (const FxP& p, const FxCtx& c) override
    {
        fx.set (std::min (3.9, fxDelayBeats (p.a) * 60.0 / std::max (20.0, c.bpm)), 1.0, p.b * 1.05, p.mix);
        fx.setMode (1); fx.setFilters (60.0, 1000.0 * std::pow (18.0, (double) p.c));
    }
};
struct FxTape : StereoFx<kfx::Kasetti, false>
{
    void set (const FxP& p, const FxCtx& c) override
    {
        fx.set (std::min (3.9, fxDelayBeats (p.a) * 60.0 / std::max (20.0, c.bpm)), p.b * 1.05, p.mix);
        fx.setTape (0.15 + 0.6 * p.c, 0.1 + 0.4 * p.c, 0.8 * p.c, 0.12 * p.c, 0.35, 0.0);
    }
};
struct FxGrainDelay : StereoFx<kfx::Rakeviive, false>
{
    void set (const FxP& p, const FxCtx&) override
    {
        fx.set (fxGrainSec (p.a), 0.12, 25.0, p.c * 0.92, p.mix);
        fx.setPitch (std::round ((p.b * 2.0 - 1.0) * 12.0)); fx.setSpray (0.25); fx.setWidth (0.7);
    }
};
struct FxRoom : StereoFx<kfx::Huone, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a, 0.15 + 2.85 * p.b, p.c, 0.55, 0.4, 1.0, p.mix); } };
struct FxHall : StereoFx<kfx::Sali, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a, fxHallSec (p.b), p.c, 0.8, 0.4, 1.2, 0.3, p.mix); } };
struct FxPlate : StereoFx<kfx::Levy, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a, p.b, p.c, 0.9, 0.8, 0.3, p.mix); } };
struct FxBloom : StereoFx<kfx::Kukinta, false>
{
    void set (const FxP& p, const FxCtx&) override
    { fx.set (p.a, 0.5 + 9.5 * p.b, 0.6, 0.4); fx.setBloom (0.6, p.c * 0.9, 0.3 + 3.0 * p.c); fx.setMix (p.mix); }
};
struct FxBlackHole : StereoFx<kfx::MustaAukko, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a, std::min (0.96, (double) p.b), 0.45, 0.3, 0.5, p.c, 0.1, p.mix); } };
struct FxSpectral : StereoFx<kfx::Spektrikaiku, false>
{
    void set (const FxP& p, const FxCtx&) override
    { fx.set (fxSpectralSec (p.a), 10.0, 0.3, 0.8, p.mix); fx.setShimmer (p.b * 0.9, 12.0); fx.setBlur (p.c); fx.setSmooth (0.7); }
};
struct FxComp : StereoFx<kfx::Kompressori, false>
{ void set (const FxP& p, const FxCtx&) override { fx.set (p.a, p.b, p.c, std::max (0.0001f, p.mix)); fx.setMakeup (true); } };
struct FxEq : FxUnit
{
    kfx::Eq3 eq[2];
    void set (const FxP& p, const FxCtx&) override { for (auto& e : eq) e.set ((p.a * 2.0 - 1.0) * 12.0, (p.b * 2.0 - 1.0) * 12.0, (p.c * 2.0 - 1.0) * 12.0); }
    void process (float* L, float* R, int n, const FxCtx&) override
    { for (int i = 0; i < n; ++i) { L[i] = (float) eq[0].process (L[i]); R[i] = (float) eq[1].process (R[i]); } }
};
struct FxShift : FxUnit
{
    kfx::Taajuussiirto s;
    void set (const FxP& p, const FxCtx&) override { s.set (fxShiftHz (p.a), kfx::Taajuussiirto::ylos, p.c, p.b * 0.9, 0.0, 0.0, 0.0, p.mix); }
    void process (float* L, float* R, int n, const FxCtx&) override
    { for (int i = 0; i < n; ++i) { double l = L[i], r = R[i]; s.process (l, r); L[i] = (float) l; R[i] = (float) r; } }
};
struct FxGate : FxUnit
{
    kfx::Trancegate g; float mix = 1.0f; double fs = 48000.0, ppqFree = 0.0;
    void set (const FxP& p, const FxCtx&) override
    {
        g.setPattern (std::clamp ((int) std::lround (p.c * 10.0f), 0, 10));   // valmiit kuviot (ei "Oma")
        g.set (fxGateBeats (p.a), 16, p.b, 0.6, 2.0, 25.0, 0.0); mix = p.mix;
    }
    void process (float* L, float* R, int n, const FxCtx& c) override
    {
        const double perSample = c.bpm / 60.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            g.process (l, r, c.ppq >= 0.0 ? c.ppq + i * perSample : -1.0, c.bpm);
            L[i] += (l - L[i]) * mix; R[i] += (r - R[i]) * mix;
        }
    }
};

// uusi efekti (viestisäikeessä: varaa muistia); nullptr = OFF
inline std::unique_ptr<FxUnit> makeFx (int type, double fs, uint32_t seed = 1)
{
    std::unique_ptr<FxUnit> u;
    switch (type)
    {
        case fxDrive: { auto x = std::make_unique<FxDrive>(); x->s.setFixedLatency (true); x->s.prepare (fs); u = std::move (x); break; }
        case fxChorus: { auto x = std::make_unique<FxChorus>(); x->fx.prepare (fs); u = std::move (x); break; }
        case fxEnsemble: { auto x = std::make_unique<FxEnsemble>(); x->fx.prepare (fs); u = std::move (x); break; }
        case fxFlanger: { auto x = std::make_unique<FxFlanger>(); x->fx.prepare (fs); u = std::move (x); break; }
        case fxDelay: { auto x = std::make_unique<FxDelay>(); x->fx.prepare (fs, 4.0); u = std::move (x); break; }
        case fxTape: { auto x = std::make_unique<FxTape>(); x->fx.prepare (fs, 4.0, seed); u = std::move (x); break; }
        case fxGrainDelay: { auto x = std::make_unique<FxGrainDelay>(); x->fx.prepare (fs, 6.0, seed); u = std::move (x); break; }
        case fxRoom: { auto x = std::make_unique<FxRoom>(); x->fx.prepare (fs, seed); u = std::move (x); break; }
        case fxHall: { auto x = std::make_unique<FxHall>(); x->fx.prepare (fs, seed); u = std::move (x); break; }
        case fxPlate: { auto x = std::make_unique<FxPlate>(); x->fx.prepare (fs, seed); u = std::move (x); break; }
        case fxBloom: { auto x = std::make_unique<FxBloom>(); x->fx.prepare (fs); u = std::move (x); break; }
        case fxBlackHole: { auto x = std::make_unique<FxBlackHole>(); x->fx.prepare (fs, seed); u = std::move (x); break; }
        case fxSpectral: { auto x = std::make_unique<FxSpectral>(); x->fx.prepare (fs, seed); u = std::move (x); break; }
        case fxComp: { auto x = std::make_unique<FxComp>(); x->fx.prepare (fs); u = std::move (x); break; }
        case fxEq: { auto x = std::make_unique<FxEq>(); for (auto& e : x->eq) e.prepare (fs); u = std::move (x); break; }
        case fxShift: { auto x = std::make_unique<FxShift>(); x->s.prepare (fs); u = std::move (x); break; }
        case fxGate: { auto x = std::make_unique<FxGate>(); x->g.prepare (fs); x->fs = fs; u = std::move (x); break; }
        default: return nullptr;
    }
    u->type = type;
    return u;
}
} // namespace tk
