// Taikina: moottorin testit ilman JUCEa (CMake -DTK_BUILD_TESTS=ON). Tulostaa "ok" / "FAIL" ja palauttaa virheiden määrän.
#include <memory>     // moottori on lähes 5 Mt, joten se ei mahdu pinoon
#include <cstdio>
#include <string>
#include "Engine.h"
#include "Efektit.h"
#include "ParamDefs.h"
#include "Muokkaus.h"
#include <chrono>
#include <set>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("  %s   %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (! ok) ++fails; }

// testisample: saha 220 Hz (vibrato 5 Hz, 15 senttiä), oma verho: isku + hidas vaimeneminen
static std::shared_ptr<tk::Sample> violinish (double rate, double sec, const tk::FlattenOpts& fo)
{
    const int n = (int) (rate * sec);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        const double f = 220.0 * std::exp2 (0.15 / 12.0 * std::sin (2 * tk::kPi * 5.0 * t));
        ph += f / rate; ph -= std::floor (ph);
        double saw = 0; for (int k = 1; k <= 20; ++k) saw += std::sin (2 * tk::kPi * k * ph) / k;   // kaistarajattu
        const double env = std::min (1.0, t / 0.02) * (0.25 + 0.75 * std::exp (-t / 0.4));
        L[(size_t) i] = R[(size_t) i] = (float) (0.4 * saw * env);
    }
    return tk::build (L, R, 2, rate, "violinish", fo);
}

static std::vector<float> play (tk::Engine& e, int note, double sec, double fs, double releaseAt = 1e9)
{
    const int n = (int) (sec * fs);
    std::vector<float> L ((size_t) n, 0.0f), R ((size_t) n, 0.0f);
    e.noteOn (note, 1.0f);
    for (int i = 0; i < n; i += 256)
    {
        if (i <= releaseAt * fs && i + 256 > releaseAt * fs) e.noteOff (note);
        e.render (L.data() + i, R.data() + i, std::min (256, n - i));
    }
    return L;
}

static double band_ (const std::vector<float>& x, double hz, double t0, double fs)
{
    double re = 0, im = 0; const int a = (int) (t0 * fs), N = 19200;
    for (int i = 0; i < N && a + i < (int) x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos (2 * tk::kPi * i / N), t = 2 * tk::kPi * hz * i / fs; re += x[(size_t) (a + i)] * w * std::cos (t); im += x[(size_t) (a + i)] * w * std::sin (t); }
    return 4.0 * std::sqrt (re * re + im * im) / N;
}

int main()
{
    const double fs = 48000.0;
    tk::FlattenOpts off; auto s = violinish (44100.0, 2.0, off);
    check (std::abs (s->rootNote - 57.0f) < 0.3f, "perussävel tunnistettu: " + std::to_string (s->rootNote) + " (A3 = 57)");
    // FLATTEN: verhon vaihtelu (RMS 50 ms ikkunoissa, max/min välillä 0,1-1,8 s) pienenee
    auto spread = [] (const tk::Sample& x)
    {
        const int w = (int) (0.05 * x.rate); double mx = 0, mn = 1e9;
        for (int a = (int) (0.1 * x.rate); a + w < (int) (1.8 * x.rate); a += w)
        { double e = 0; for (int i = a; i < a + w; ++i) e += x.ch[0][(size_t) i] * x.ch[0][(size_t) i]; e = std::sqrt (e / w); mx = std::max (mx, e); mn = std::min (mn, e); }
        return 20 * std::log10 (mx / mn);
    };
    tk::FlattenOpts on; on.on = true;
    auto f = violinish (44100.0, 2.0, on);
    check (spread (*s) > 8.0 && spread (*f) < 1.0, "FLATTEN: tason vaihtelu " + std::to_string (spread (*s)) + " dB -> " + std::to_string (spread (*f)) + " dB");
    // AUTO LOOP: sauman hyppy (näytteen ero ja derivaatan ero) pieni
    auto lp = tk::findLoop (*f, (int) (0.6 * f->rate), (int) (1.4 * f->rate));
    const double jump = std::abs (f->ch[0][(size_t) lp.end] - f->ch[0][(size_t) lp.start]);
    double rough = 0; for (int i = lp.start; i < lp.end - 1; ++i) rough = std::max (rough, (double) std::abs (f->ch[0][(size_t) i + 1] - f->ch[0][(size_t) i]));
    check (lp.score > 0.9 && jump < 0.5 * rough, "AUTO LOOP: korrelaatio " + std::to_string (lp.score) + ", sauman hyppy " + std::to_string (jump) + " (suurin askel " + std::to_string (rough) + ")");
    // CLASSIC: soitto ylös oktaavi, looppi pitää äänen pidempään kuin sample
    auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); e.setSample (f.get());
    tk::Params p; p.loopMode = tk::lpForward; p.loopStart = (float) lp.start / f->length; p.loopEnd = (float) lp.end / f->length; p.xfade = 0.05f;
    p.cutoff = 20000.0f; e.setParams (p);
    auto y = play (e, 57, 4.0, fs, 3.5);
    double late = 0; for (int i = (int) (3.0 * fs); i < (int) (3.4 * fs); ++i) late = std::max (late, (double) std::abs (y[(size_t) i]));
    double peak = 0; for (auto v : y) peak = std::max (peak, (double) std::abs (v));
    bool fin = true; for (auto v : y) fin &= std::isfinite (v);
    check (fin && late > 0.3 * peak && peak < 1.5, "looppi: soi 3 s:n jälkeen (2 s:n sample), taso " + std::to_string (late / peak));
    // HQ-interpolointi oktaavin ylös: ei laskostumista (energia yli 20 kHz) -- tarkistetaan vain että ääni on olemassa
    p.loopMode = tk::lpOff; e.setParams (p);
    auto z = play (e, 69, 1.0, fs);
    double zp = 0; for (auto v : z) zp = std::max (zp, (double) std::abs (v));
    check (zp > 0.05, "CLASSIC: soitto oktaavin ylös");
    // --- STRETCH (PSOLA): sävel ylös oktaavi, kesto ennallaan; SPEED 0,5 = kaksi kertaa pidempi; FORMANT
    auto pitchOf = [&] (const std::vector<float>& x, double t0)
    {
        const int a = (int) (t0 * fs), w = 2048; double best = -1; int bl = 0;
        for (int lag = 40; lag < 600; ++lag)
        {
            double xy = 0, xx = 0, yy = 0;
            for (int i = 0; i < w; ++i) { const double u = x[(size_t) (a + i)], v = x[(size_t) (a + i + lag)]; xy += u * v; xx += u * u; yy += v * v; }
            const double c = xy / std::sqrt (xx * yy + 1e-20);
            if (c > best) { best = c; bl = lag; }
        }
        return fs / bl;
    };
    // perustaajuus spektrin voimakkaimmasta huipusta 80-700 Hz (Goertzel 0,5 Hz:n välein, 0,5 s ikkuna)
    auto peakHz = [&] (const std::vector<float>& x, double t0)
    {
        const int a = (int) (t0 * fs), N = (int) (0.5 * fs); double best = 0, bf = 0;
        for (double hz = 80.0; hz < 700.0; hz += 0.5)
        {
            const double w = 2.0 * std::cos (2 * tk::kPi * hz / fs); double s1 = 0, s2 = 0;
            for (int i = 0; i < N; ++i) { const double win = 0.5 - 0.5 * std::cos (2 * tk::kPi * i / N); const double s0 = x[(size_t) (a + i)] * win + w * s1 - s2; s2 = s1; s1 = s0; }
            const double p = s1 * s1 + s2 * s2 - w * s1 * s2;
            if (p > best) { best = p; bf = hz; }
        }
        return bf;
    };
    auto endOf = [&] (const std::vector<float>& x) { double pk = 0; for (auto v : x) pk = std::max (pk, (double) std::abs (v)); size_t last = 0; for (size_t i = 0; i < x.size(); ++i) if (std::abs (x[i]) > 0.01 * pk) last = i; return last / fs; };
    auto centroid = [&] (const std::vector<float>& x, double t0)
    {
        const int a = (int) (t0 * fs), N = 4096; double sw = 0, sf = 0;
        for (int k = 1; k < N / 2; k += 2)
        {
            double re = 0, im = 0;
            for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * tk::kPi * i / N); re += x[(size_t) (a + i)] * w * std::cos (2 * tk::kPi * k * i / N); im -= x[(size_t) (a + i)] * w * std::sin (2 * tk::kPi * k * i / N); }
            const double m = re * re + im * im; sw += m; sf += m * k * fs / N;
        }
        return sf / sw;
    };
    {
        auto st = violinish (44100.0, 2.0, off);
        check (st->marks.size() > 400, "STRETCH: perusjaksojen merkit " + std::to_string (st->marks.size()) + " (odotus noin 440)");
        auto e2P = std::make_unique<tk::Engine>(); auto& e2 = *e2P; e2.prepare (fs); e2.setSample (st.get());
        tk::Params q; q.mode = tk::emStretch; q.cutoff = 20000.0f; q.env[0].adsr.r = 0.01f; e2.setParams (q);
        auto a = play (e2, 69, 3.0, fs);   // A4 = oktaavi ylös
        const double f1 = pitchOf (a, 0.5), d1 = endOf (a);
        q.speed = 0.5f; e2.setParams (q);
        auto b = play (e2, 57, 5.0, fs);
        const double d2 = endOf (b), f2 = pitchOf (b, 1.0);
        bool fin = true; for (auto v : a) fin &= std::isfinite (v);
        check (fin && std::abs (f1 - 440.0) < 8.0 && std::abs (d1 - 2.0) < 0.15, "STRETCH +12 st: sävel " + std::to_string (f1) + " Hz, kesto " + std::to_string (d1) + " s (sample 2 s)");
        check (std::abs (d2 - 4.0) < 0.2 && std::abs (f2 - 220.0) < 5.0, "STRETCH SPEED 50 %: kesto " + std::to_string (d2) + " s, sävel " + std::to_string (f2) + " Hz");
        q.speed = 1.0f; e2.setParams (q);
        auto c0 = play (e2, 57, 1.0, fs);
        q.formant = 7.0f; e2.setParams (q);
        auto c1 = play (e2, 57, 1.0, fs);
        const double k0 = centroid (c0, 0.3), k1 = centroid (c1, 0.3), p1 = pitchOf (c1, 0.3);
        check (k1 > 1.25 * k0 && std::abs (p1 - 220.0) < 5.0, "FORMANT +7 st: painopiste " + std::to_string (k0) + " -> " + std::to_string (k1) + " Hz, sävel pysyy " + std::to_string (p1) + " Hz");
        // GRAIN: SPEED 0 pitää paikallaan, ääni jatkuu (sample 2 s), rajallinen
        q.mode = tk::emGrain; q.formant = 0.0f; q.speed = 0.0f; q.scan = 0.4f; q.grDensity = 40.0f; q.grSize = 0.1f; q.grSpray = 0.05f; q.grPanRnd = 0.5f; e2.setParams (q);
        auto g = play (e2, 57, 3.0, fs);
        double late = 0, pk = 0; bool gf = true;
        for (size_t i = 0; i < g.size(); ++i) { gf &= std::isfinite (g[i]); pk = std::max (pk, (double) std::abs (g[i])); if (i > (size_t) (2.5 * fs)) late = std::max (late, (double) std::abs (g[i])); }
        check (gf && late > 0.2 * pk && pk < 2.0, "GRAIN: SPEED 0 soi 2,5 s:n jälkeen (" + std::to_string (late / pk) + "), huippu " + std::to_string (pk));
    }
    // --- FREEZE ja RESYNTH: jäätynyt sävy soi, sävelkorkeus seuraa kosketinta, taso lähellä alkuperäistä
    {
        auto st = violinish (44100.0, 2.0, off);
        check (st->spec && st->spec->frames > 150, "spektrianalyysi: " + std::to_string (st->spec ? st->spec->frames : 0) + " kehystä");
        auto e3P = std::make_unique<tk::Engine>(); auto& e3 = *e3P; e3.prepare (fs); e3.setSample (st.get());
        tk::Params q; q.mode = tk::emFreeze; q.speed = 0.0f; q.scan = 0.5f; q.cutoff = 20000.0f; q.velAmp = 0.0f; e3.setParams (q);
        auto a = play (e3, 57, 2.5, fs);
        double rmsF = 0; for (int i = (int) (1.0 * fs); i < (int) (2.0 * fs); ++i) rmsF += a[(size_t) i] * a[(size_t) i]; rmsF = std::sqrt (rmsF / fs);
        double rmsS = 0; for (int i = (int) (0.9 * 44100); i < (int) (1.1 * 44100); ++i) rmsS += st->ch[0][(size_t) i] * st->ch[0][(size_t) i]; rmsS = std::sqrt (rmsS / (0.2 * 44100));
        const double fF = peakHz (a, 1.5);
        bool fin = true; for (auto v : a) fin &= std::isfinite (v);
        check (fin && std::abs (fF - 220.0) < 6.0 && rmsF > 0.4 * rmsS && rmsF < 2.0 * rmsS, "FREEZE: sävel " + std::to_string (fF) + " Hz, taso " + std::to_string (20 * std::log10 (rmsF / rmsS)) + " dB alkuperäiseen");
        e3.allNotesOff (true);
        auto b = play (e3, 64, 2.0, fs);
        e3.allNotesOff (true);
        check (std::abs (peakHz (b, 1.2) - 329.6) < 6.0, "FREEZE +7 st: " + std::to_string (peakHz (b, 1.2)) + " Hz (E4 329,6)");
        q.mode = tk::emResynth; q.rsPartials = 24; e3.setParams (q);
        auto c = play (e3, 57, 1.5, fs);
        double rmsR = 0; for (int i = (int) (0.5 * fs); i < (int) (1.3 * fs); ++i) rmsR += c[(size_t) i] * c[(size_t) i]; rmsR = std::sqrt (rmsR / (0.8 * fs));
        bool fc = true; for (auto v : c) fc &= std::isfinite (v);
        check (fc && std::abs (peakHz (c, 0.8) - 220.0) < 6.0 && rmsR > 0.3 * rmsS && rmsR < 3.0 * rmsS, "RESYNTH 24 osasäveltä: sävel " + std::to_string (peakHz (c, 0.8)) + " Hz, taso " + std::to_string (20 * std::log10 (rmsR / rmsS)) + " dB");
        q.rsWave = 2; q.rsStretch = 0.3f; e3.setParams (q);
        auto d = play (e3, 57, 1.0, fs);
        bool fd = true; double pd = 0; for (auto v : d) { fd &= std::isfinite (v); pd = std::max (pd, (double) std::abs (v)); }
        check (fd && pd > 0.01 && pd < 3.0, "RESYNTH saha + STRETCH: soi, huippu " + std::to_string (pd));
    }
    // ===================== MODULAATIO
    {
        // siniaalto 220 Hz, 3 s (toinen versio nousevalla voimakkuudella START-testiin)
        const double sr = 48000.0; const int n = (int) (3.0 * sr);
        std::vector<float> L ((size_t) n), R ((size_t) n), L2 ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            L[(size_t) i] = R[(size_t) i] = (float) (0.5 * std::sin (2 * tk::kPi * 220.0 * i / sr));
            L2[(size_t) i] = L[(size_t) i] * (float) i / (float) n;
        }
        auto sn = tk::build (L, R, 2, sr, "sine", off, 220.0);
        auto ramp = tk::build (L2, L2, 2, sr, "ramp", off, 220.0);
        auto zcHz = [&] (const std::vector<float>& a, double t0, double t1)
        {
            int z = 0; double first = -1, last = -1;
            for (int i = (int) (t0 * fs) + 1; i < (int) (t1 * fs); ++i)
                if (a[(size_t) i - 1] < 0.0f && a[(size_t) i] >= 0.0f)
                {
                    const double x = i - 1 + a[(size_t) i - 1] / (a[(size_t) i - 1] - a[(size_t) i]);
                    if (first < 0) first = x;
                    last = x; ++z;
                }
            return z > 1 ? (z - 1) * fs / (last - first) : 0.0;
        };
        auto rmsW = [&] (const std::vector<float>& a, double t0, double t1)
        { double e = 0; int c = 0; for (int i = (int) (t0 * fs); i < (int) (t1 * fs) && i < (int) a.size(); ++i) { e += a[(size_t) i] * a[(size_t) i]; ++c; } return std::sqrt (e / std::max (1, c)); };
        auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); e.setSample (sn.get());
        tk::Params q; q.cutoff = 20000.0f; q.velAmp = 0.0f; q.autoRoot = false; q.root = 57;
        // LFO 1 SINE 4 Hz -> PITCH ±1 st
        q.lfo[0].type = tk::ltSine; q.lfo[0].rate = 4.0f; q.lfo[0].retrig = true;
        q.mat[0] = { tk::msLfo1, tk::mdPitch, tk::msOff, 1.0f / 24.0f };
        e.setParams (q);
        auto a = play (e, 57, 1.0, fs); e.allNotesOff (true);
        double lo = 1e9, hi = 0;
        for (double t = 0.05; t < 0.95; t += 0.025) { const double h = zcHz (a, t, t + 0.025); if (h > 0) { lo = std::min (lo, h); hi = std::max (hi, h); } }
        check (lo > 200.0 && lo < 212.0 && hi > 228.0 && hi < 240.0, "LFO SINE -> PITCH ±1 st: " + std::to_string (lo) + " .. " + std::to_string (hi) + " Hz (207,7 .. 233,1)");
        // FADE IN 1 s: vibrato alussa pieni
        q.lfo[0].fade = 1.0f; e.setParams (q);
        a = play (e, 57, 1.5, fs); e.allNotesOff (true);
        double dev0 = 0, dev1 = 0;
        for (double t = 0.0; t < 0.2; t += 0.025) dev0 = std::max (dev0, std::abs (zcHz (a, t, t + 0.025) - 220.0));
        for (double t = 1.0; t < 1.45; t += 0.025) dev1 = std::max (dev1, std::abs (zcHz (a, t, t + 0.025) - 220.0));
        check (dev0 < 0.4 * dev1 && dev1 > 8.0, "LFO FADE IN: poikkeama alussa " + std::to_string (dev0) + " Hz, lopussa " + std::to_string (dev1) + " Hz");
        q.lfo[0].fade = 0.0f;
        // VIA MOD WHEEL: pyörä 0 = ei vibratoa
        q.mat[0].via = tk::msWheel; e.setParams (q); e.modWheel (0.0);
        a = play (e, 57, 0.6, fs); e.allNotesOff (true);
        double dv = 0; for (double t = 0.05; t < 0.55; t += 0.025) dv = std::max (dv, std::abs (zcHz (a, t, t + 0.025) - 220.0));
        e.modWheel (1.0);
        auto a2 = play (e, 57, 0.6, fs); e.allNotesOff (true);
        double dv2 = 0; for (double t = 0.05; t < 0.55; t += 0.025) dv2 = std::max (dv2, std::abs (zcHz (a2, t, t + 0.025) - 220.0));
        check (dv < 1.0 && dv2 > 8.0, "VIA MOD WHEEL: pyörä 0 -> " + std::to_string (dv) + " Hz, pyörä 1 -> " + std::to_string (dv2) + " Hz");
        q.mat[0] = {}; e.modWheel (0.0);
        // STEP SEQ -> AMP: askeleet -1 / +1 vuorotellen, 8 askelta / s
        q.lfo[1].type = tk::ltSteps; q.lfo[1].rate = 8.0f; q.lfo[1].steps = 2; q.lfo[1].retrig = true;
        e.steps (1).setStep (0, -1.0); e.steps (1).setStep (1, 1.0);
        q.mat[1] = { tk::msLfo2, tk::mdAmp, tk::msOff, 1.0f };
        e.setParams (q);
        a = play (e, 57, 1.0, fs); e.allNotesOff (true);
        const double r0 = rmsW (a, 0.02, 0.11), r1 = rmsW (a, 0.145, 0.235), r2 = rmsW (a, 0.27, 0.36);
        check (r0 < 0.01 && r1 > 0.6 && r2 < 0.01, "STEP SEQ -> AMP: askeleet " + std::to_string (r0) + " / " + std::to_string (r1) + " / " + std::to_string (r2));
        q.lfo[1].glide = 0.5f; e.setParams (q);
        a = play (e, 57, 0.5, fs); e.allNotesOff (true);
        const double g0 = rmsW (a, 0.150, 0.160), g1 = rmsW (a, 0.215, 0.245);
        check (g0 > 0.15 && g0 < 0.75 * g1, "STEP SEQ GLIDE: askeleen alussa " + std::to_string (g0) + ", lopussa " + std::to_string (g1));
        q.mat[1] = {}; q.lfo[1] = {};
        // MACRO 1 -> CUTOFF -100 %: Moog sulkeutuu
        q.mat[2] = { tk::msMacro1, tk::mdCutoff, tk::msOff, -1.0f };
        q.macro[0] = 0.0f; e.setParams (q);
        a = play (e, 57, 0.4, fs); e.allNotesOff (true);
        const double c0 = rmsW (a, 0.1, 0.4);
        q.macro[0] = 1.0f; e.setParams (q);
        a = play (e, 57, 0.4, fs); e.allNotesOff (true);
        const double c1 = rmsW (a, 0.1, 0.4);
        check (c0 > 0.2 && c1 < 0.05 * c0, "MACRO 1 -> CUTOFF: " + std::to_string (c0) + " -> " + std::to_string (c1));
        q.mat[2] = {}; q.macro[0] = 0.0f;
        // ENV 1 BOUNCE: iskut tihenevät (ACCEL +) ja ääni loppuu itsestään kosketinta pidettäessä
        q.env[0].type = tk::etBounce; q.env[0].adsr = { 0.04f, 0.3f, 0.75f, 0.2f }; q.env[0].x1 = 0.75f; q.env[0].x2 = 0.0f;
        e.setParams (q);
        a = play (e, 57, 2.5, fs);
        std::vector<double> peaks; double prev = 0; bool rising = true;
        for (double t = 0.0; t < 2.0; t += 0.004)
        {
            const double v = rmsW (a, t, t + 0.004);
            if (rising && v < prev * 0.9 && prev > 0.02) { peaks.push_back (t); rising = false; }
            else if (! rising && v > prev * 1.1) rising = true;
            prev = v;
        }
        const bool tighter = peaks.size() >= 4 && (peaks[3] - peaks[2]) < (peaks[1] - peaks[0]);
        check (tighter && e.activeVoices() == 0, "ENV 1 BOUNCE: " + std::to_string (peaks.size()) + " iskua, välit " + (peaks.size() >= 4 ? std::to_string (peaks[1] - peaks[0]) + " -> " + std::to_string (peaks[3] - peaks[2]) : std::string ("?")) + " s, ääniä lopussa " + std::to_string (e.activeVoices()));
        e.allNotesOff (true);
        // ENV 1 CHAIN + LOOP: soi pitkään
        q.env[0].type = tk::etChain; q.env[0].adsr = { 0.01f, 0.2f, 0.3f, 0.2f }; q.env[0].x1 = 0.5f; q.env[0].x2 = 0.5f; q.env[0].loop = true;
        e.setParams (q);
        a = play (e, 57, 3.0, fs); e.allNotesOff (true);
        check (rmsW (a, 2.5, 3.0) > 0.03 && rmsW (a, 0.0, 0.3) > 0.05, "ENV 1 CHAIN LOOP: soi 2,5 s:n jälkeen (" + std::to_string (rmsW (a, 2.5, 3.0)) + ")");
        q.env[0] = {};
        // START <- VELOCITY 50 %: nousevan samplen alku hypätään yli
        e.setSample (ramp.get());
        q.mat[3] = { tk::msVel, tk::mdStart, tk::msOff, 0.5f }; e.setParams (q);
        a = play (e, 57, 0.2, fs); e.allNotesOff (true);
        q.mat[3] = {}; e.setParams (q);
        auto b = play (e, 57, 0.2, fs); e.allNotesOff (true);
        check (rmsW (a, 0.01, 0.1) > 0.15 && rmsW (b, 0.01, 0.1) < 0.02, "START <- VELOCITY: alku " + std::to_string (rmsW (b, 0.01, 0.1)) + " -> " + std::to_string (rmsW (a, 0.01, 0.1)));
        // LFO SYNC 1/4: vaihe isännän positiosta (120 BPM, ppq 0,25)
        e.setTransport (120.0, 0.25, true);
        q.lfo[2].type = tk::ltSawUp; q.lfo[2].sync = 5; e.setParams (q);
        float tmp[32] {}; float tmp2[32] {};
        e.render (tmp, tmp2, 16);
        check (std::abs (e.lfoPhase (2) - (0.25 + 16.0 / fs * 2.0)) < 1e-4, "LFO SYNC 1/4: vaihe " + std::to_string (e.lfoPhase (2)) + " (odotus 0,2507)");
    }
    // ===================== LFO-tyypit ja ADSR LOOP suoraan
    {
        bool allOk = true; std::string bad;
        for (int t = 0; t < tk::ltCount; ++t)
        {
            tk::Lfo l; l.prepare (fs, 11); tk::LfoP p; p.type = t; p.rate = 3.0f; p.x1 = 0.6f; p.x2 = 0.3f; p.steps = 8;
            kfx::Askeleet sq; sq.randomize (5);
            double mn = 9, mx = -9, sum = 0, sum2 = 0; int cnt = 0; bool fin = true;
            for (int i = 0; i < (int) (4.0 * fs) / 16; ++i)
            {
                const double v = l.run (p, 3.0, 16, sq);
                fin &= std::isfinite (v); mn = std::min (mn, v); mx = std::max (mx, v); sum += v; sum2 += v * v; ++cnt;
            }
            const double sd = std::sqrt (std::max (0.0, sum2 / cnt - (sum / cnt) * (sum / cnt)));
            if (! fin || mn < -1.0001 || mx > 1.0001 || sd < 0.05) { allOk = false; bad += std::string (" ") + std::to_string (t) + "(sd " + std::to_string (sd) + ")"; }
        }
        check (allOk, "LFO-tyypit (13): rajoissa ja liikkuvat" + bad);
        tk::EnvGen g; g.prepare (fs); tk::EnvP ep; ep.adsr = { 0.05f, 0.05f, 0.0f, 0.2f }; ep.loop = true; g.setup (ep); g.on();
        int cycles = 0; double pv = 0; bool up = true;
        for (int i = 0; i < (int) fs; ++i) { const double v = g.tick(); if (up && v < pv) { ++cycles; up = false; } else if (! up && v > pv) up = true; pv = v; }
        check (cycles >= 6 && cycles <= 12, "ENV ADSR LOOP: " + std::to_string (cycles) + " kierrosta sekunnissa");
    }
    // ===================== EFEKTIT
    {
        bool allOk = true; std::string info;
        const int n = (int) (2.0 * fs);
        for (int t = 1; t < tk::fxCount; ++t)
        {
            auto u = tk::makeFx (t, fs, 3);
            if (! u) { allOk = false; info += " " + std::to_string (t) + "(null)"; continue; }
            tk::FxP p; p.type = t; p.a = 0.6f; p.b = 0.6f; p.c = 0.6f; p.mix = 0.5f;
            tk::FxCtx c; c.bpm = 120.0; c.ppq = 0.0;
            u->set (p, c);
            std::vector<float> L ((size_t) n), R ((size_t) n);
            for (int i = 0; i < n / 4; ++i) L[(size_t) i] = R[(size_t) i] = (float) (0.3 * std::sin (2 * tk::kPi * 220.0 * i / fs) * std::sin (2 * tk::kPi * 3.0 * i / fs));
            const std::vector<float> in = L;
            for (int i = 0; i < n; i += 256) { const int m = std::min (256, n - i); c.ppq = i / fs * 2.0; u->set (p, c); u->process (L.data() + i, R.data() + i, m, c); }
            double pk = 0, diff = 0, tail = 0; bool fin = true;
            for (int i = 0; i < n; ++i)
            {
                fin &= std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]);
                pk = std::max (pk, (double) std::abs (L[(size_t) i]));
                diff += std::abs (L[(size_t) i] - in[(size_t) i]);
                if (i > n / 4 + (int) (0.1 * fs)) tail = std::max (tail, (double) std::abs (L[(size_t) i]));
            }
            const bool needTail = t == tk::fxDelay || t == tk::fxTape || t == tk::fxGrainDelay || (t >= tk::fxRoom && t <= tk::fxSpectral);
            const bool ok = fin && pk < 3.0 && diff > 1.0 && (! needTail || tail > 1e-3);
            if (! ok) { allOk = false; info += " " + std::string (tk::fxTypeNames()[(size_t) t]) + "(pk " + std::to_string (pk) + " diff " + std::to_string (diff) + " tail " + std::to_string (tail) + ")"; }
        }
        check (allOk, "efektit (17): soivat, rajoissa, kaiuilla häntä" + info);
        // EQ LOW +12 dB nostaa bassoa
        auto eq = tk::makeFx (tk::fxEq, fs); tk::FxP ep; ep.type = tk::fxEq; ep.a = 1.0f; ep.b = 0.5f; ep.c = 0.5f; eq->set (ep, {});
        std::vector<float> L ((size_t) fs), R ((size_t) fs);
        for (int i = 0; i < (int) fs; ++i) L[(size_t) i] = R[(size_t) i] = (float) (0.1 * std::sin (2 * tk::kPi * 50.0 * i / fs));
        eq->process (L.data(), R.data(), (int) fs, {});
        double pk = 0; for (int i = (int) (0.5 * fs); i < (int) fs; ++i) pk = std::max (pk, (double) std::abs (L[(size_t) i]));
        check (pk > 0.3 && pk < 0.45, "EQ LOW +12 dB: 50 Hz 0,1 -> " + std::to_string (pk));
        // matriisi: MACRO 2 -> FX 3 MIX (globaali kohde)
        auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); tk::Params q; q.macro[1] = 0.5f; q.mat[0] = { tk::msMacro2, tk::mdFx3Mix, tk::msOff, 0.8f };
        q.mat[1] = { tk::msVel, tk::mdFx1A, tk::msOff, 1.0f };   // äänikohtainen lähde: ei vaikutusta efektiin
        e.setParams (q);
        double fm[tk::kFxSlots * 2]; e.fxMods (fm);
        check (std::abs (fm[5] - 0.4) < 1e-6 && fm[0] == 0.0, "MACRO 2 -> FX 3 MIX: +" + std::to_string (fm[5]) + ", VELOCITY -> FX 1 A ohitetaan");
    }
    // ===================== v0.2.0: C64 DIGI, CYCLIC, POLY / KEEP HITS, SLICE, EDIT
    {
        const double sr = 48000.0;
        // tikkaat: 8580 tasavälein, 6581 ei; molemmat 4 bittiä = 16 tasoa
        const auto& lv = c64::Levels::get();
        double dev[2] {}; std::set<float> uniq;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 16; ++k) dev[c] = std::max (dev[c], std::abs (lv.t[(size_t) c][4][(size_t) k] - (2.0 * k / 15.0 - 1.0)));
        for (int k = 0; k < 16; ++k) uniq.insert (lv.t[0][4][(size_t) k]);
        check (dev[1] < 1e-5 && dev[0] > 0.02 && uniq.size() == 16, "DIGI-tikkaat: poikkeama tasavälistä 8580 " + std::to_string (dev[1]) + ", 6581 " + std::to_string (dev[0]));
        std::vector<float> sL ((size_t) (2 * sr));
        for (size_t i = 0; i < sL.size(); ++i) sL[i] = (float) (0.5 * std::sin (2 * tk::kPi * 220.0 * (double) i / sr));
        auto sn = tk::build (sL, sL, 1, sr, "sine", off, 220.0);
        auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); e.setSample (sn.get());
        tk::Params q; q.cutoff = 20000.0f; q.velAmp = 0.0f; q.mode = tk::emDigi; q.autoRoot = false; q.root = 57; q.digi.rate = 8000; q.digi.hiss = 0; q.digi.bad = 0;
        auto band = [&] (const std::vector<float>& x, double hz) { double re = 0, im = 0; const int a = (int) (0.2 * fs), N = 24000; for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * tk::kPi * i / N), t = 2 * tk::kPi * hz * i / fs; re += x[(size_t) (a + i)] * w * std::cos (t); im += x[(size_t) (a + i)] * w * std::sin (t); } return 4.0 * std::sqrt (re * re + im * im) / N; };
        e.setParams (q); auto a = play (e, 57, 1.0, fs); e.allNotesOff (true);
        auto b = play (e, 69, 1.0, fs); e.allNotesOff (true);
        const double f0 = band (a, 220), img = band (a, 8000 - 220), img2 = band (b, 16000 - 440), no = band (b, 8000 - 440);
        check (f0 > 0.35 && f0 < 0.65 && img > 0.004 && img2 > 0.003 && no < 0.3 * img2, "DIGI KEY: perussävel " + std::to_string (f0) + ", peilikuva 7780 Hz " + std::to_string (img) + "; oktaavi ylös 15560 Hz " + std::to_string (img2) + " (7560 Hz " + std::to_string (no) + ")");
        q.digi.keyClock = false; e.setParams (q); b = play (e, 69, 1.0, fs); e.allNotesOff (true);
        check (band (b, 440) > 0.35 && band (b, 7560) > 0.01, "DIGI FIXED: sävel nousee, peilikuva pysyy 8 kHz:n tahdissa (" + std::to_string (band (b, 7560)) + ")");
        q.digi.keyClock = true;
        bool ok = true; std::string info;
        for (int ch = 0; ch < c64::chCount; ++ch) for (int bits : { 1, 4, 8 }) for (int note : { 21, 57, 105 })
        {
            q.digi.chip = ch; q.digi.bits = bits; q.digi.bad = 1.0; q.digi.hiss = 1.0; q.digi.crunch = 1.0; e.setParams (q);
            auto x = play (e, note, 0.3, fs); e.allNotesOff (true); double pk = 0; bool fin = true; for (auto v : x) { fin &= std::isfinite (v); pk = std::max (pk, (double) std::abs (v)); }
            if (! fin || pk > 1.6 || pk < 0.02) { ok = false; info += " " + std::to_string (ch) + "/" + std::to_string (bits) + "/" + std::to_string (note) + "=" + std::to_string (pk); }
        }
        check (ok, "DIGI: kaikki piirit, 1-8 bittiä, 7 oktaavia: rajoissa" + info);
        q.digi = {}; q.digi.hiss = 0; q.digi.bad = 0; e.setParams (q); a = play (e, 57, 0.5, fs); e.allNotesOff (true);
        q.digi.bad = 0.5; e.setParams (q); b = play (e, 57, 0.5, fs); e.allNotesOff (true);
        double df = 0, en = 0; for (size_t i = 0; i < a.size(); ++i) { df += (a[i] - b[i]) * (a[i] - b[i]); en += a[i] * a[i]; }
        const double bd = 10 * std::log10 (df / en);
        check (bd > -50 && bd < -10, "DIGI BADLINES: ero puhtaaseen " + std::to_string (bd) + " dB");

        // rumpuluuppi: 8 iskua 0,25 s:n välein, vuorotellen matala ja kohina
        std::vector<float> D ((size_t) (2 * sr)); uint32_t rs = 7;
        for (size_t i = 0; i < D.size(); ++i)
        {
            const double t = std::fmod (i / sr, 0.25); const int h = (int) (i / sr / 0.25);
            rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; const double nz = (rs >> 8) / 8388608.0 - 1.0;
            D[i] = (float) (h % 2 == 0 ? 0.8 * std::sin (2 * tk::kPi * (50 * t + 4.0 * (1 - std::exp (-t * 30)))) * std::exp (-t * 18) : 0.6 * nz * std::exp (-t * 30));
        }
        auto dr = tk::build (D, D, 1, sr, "drums", off, 0.0);
        bool at = dr->onsets.size() == 8; for (size_t i = 0; i < dr->onsets.size() && at; ++i) at = std::abs (dr->onsets[i] / sr - 0.25 * (double) i) < 0.004;
        std::string os; for (size_t i = 0; i < dr->onsets.size(); ++i) os += " " + std::to_string (dr->onsets[i] / sr) + "(" + std::to_string (dr->onsetStr[i]).substr (0, 4) + ")";
        check (at, "iskujen haku: " + std::to_string (dr->onsets.size()) + " / 8:" + os);
        // sama luuppi ilman vihjettä: sävel saattaa löytyä bassorummusta, mutta AUTO ei saa pitää sitä melodiana
        auto dr2 = tk::build (D, D, 1, sr, "drums", off); auto vio = violinish (44100.0, 2.0, off); auto cho = [&] { std::vector<float> c ((size_t) sr); for (size_t i = 0; i < c.size(); ++i) for (double hz : { 220.0, 277.18, 329.63 }) c[i] += (float) (0.2 * std::sin (2 * tk::kPi * hz * (double) i / sr)); return tk::build (c, c, 1, sr, "c", off); }();
        check (! dr2->melodic() && vio->melodic() && ! cho->melodic(), "AUTO: rummut " + std::to_string (dr2->voiced) + " (juuri " + std::to_string (dr2->rootHz) + " Hz), viulu " + std::to_string (vio->voiced) + ", sointu " + std::to_string (cho->voiced) + " (juuri " + std::to_string (cho->rootHz) + " Hz)");
        // POLY: SPEED 50 % + KEEP HITS: iskut 0,5 s:n välein, jokainen kerran, alku yhtä terävä
        tk::Params z; z.cutoff = 20000.0f; z.velAmp = 0.0f; z.keytrack = 0.0f; z.filterType = 0; z.mode = tk::emStretch; z.stAlgo = tk::saPoly; z.speed = 0.5f; z.root = 60;
        auto hits = [&] (const std::vector<float>& x) { auto t = tk::build (x, x, 1, fs, "o", off, 0.0); std::vector<double> v; for (size_t i = 0; i < t->onsets.size(); ++i) if (t->onsetStr[i] > 0.35f) v.push_back (t->onsets[i] / fs); return v; };
        for (float sp : { 0.5f, 0.25f, 0.8f })
        {
            z.speed = sp; z.stHits = true; e.setSample (dr.get()); e.setParams (z); a = play (e, 60, 2.0 / sp + 0.3, fs); e.allNotesOff (true);
            const auto h1 = hits (a); double worst = 0; std::string hs; for (auto t : h1) hs += " " + std::to_string (t).substr (0, 5); for (size_t i = 0; i < h1.size() && i < 8; ++i) worst = std::max (worst, std::abs (h1[i] - 0.25 * (double) i / sp));
            z.stHits = false; e.setParams (z); b = play (e, 60, 2.0 / sp + 0.3, fs); e.allNotesOff (true);
            check (h1.size() == 8 && worst < 0.015, "POLY KEEP HITS SPEED " + std::to_string (sp) + ": " + std::to_string (h1.size()) + " iskua" + hs + " (ilman: " + std::to_string (hits (b).size()) + "), ajoitusvirhe enintään " + std::to_string (worst * 1000) + " ms");
        }
        // POLY soinnulla: tason huojunta pienempi kuin sokeilla rakeilla olisi (mittari: 10 ms:n RMS:n hajonta)
        std::vector<float> C ((size_t) (2 * sr)); for (size_t i = 0; i < C.size(); ++i) for (double hz : { 220.0, 277.18, 329.63 }) C[i] += (float) (0.2 * std::sin (2 * tk::kPi * hz * (double) i / sr));
        auto cs = tk::build (C, C, 1, sr, "chord", off, 0.0);
        z.speed = 0.5f; z.stHits = true; e.setSample (cs.get()); e.setParams (z); a = play (e, 60, 2.0, fs); e.allNotesOff (true);
        check (endOf (a) > 1.9 && band (a, 220) > 0.14 && band (a, 277.18) > 0.14 && band (a, 329.63) > 0.14, "POLY sointu: osasävelet " + std::to_string (band (a, 220)) + " " + std::to_string (band (a, 277.18)) + " " + std::to_string (band (a, 329.63)) + " (0,2)");
        z.speed = 1.0f; e.setParams (z); a = play (e, 60, 1.0, fs); e.allNotesOff (true);
        z.mode = tk::emClassic; e.setParams (z); b = play (e, 60, 1.0, fs); e.allNotesOff (true);   // sama suodin molemmissa
        double er = 0, eo = 0; for (int i = 4800; i < 40000; ++i) { er += std::pow (a[(size_t) i] - b[(size_t) i], 2); eo += b[(size_t) i] * b[(size_t) i]; }
        check (10 * std::log10 (er / eo) < -30, "POLY SPEED 100 %: sama kuin alkuperäinen (" + std::to_string (10 * std::log10 (er / eo)) + " dB)");
        // CYCLIC: kesto kaksinkertainen, TUNED BUZZ
        z.mode = tk::emCyclic; z.speed = 0.5f; e.setSample (dr.get()); e.setParams (z); a = play (e, 60, 5.0, fs); e.allNotesOff (true);
        check (std::abs (hits (a).empty() ? 0 : endOf (a) - 3.6) < 0.4, "CYCLIC SPEED 50 %: soi " + std::to_string (endOf (a)) + " s asti (viimeinen isku 3,5 s)");
        // SLICE
        z.mode = tk::emClassic; z.speed = 1; z.sliceMode = tk::slHits; e.setParams (z);
        a = play (e, 36 + 3, 1.0, fs); e.allNotesOff (true); b = play (e, 36 + 8, 0.5, fs); e.allNotesOff (true);
        z.sliceMode = tk::slOff; z.start = (float) dr->onsets[3] / dr->length; e.setParams (z); const auto ref = play (e, 60, 0.25, fs); e.allNotesOff (true); z.start = 0.0f;
        double sErr = 0, sE = 0; for (int i = 480; i < 9600; ++i) { const double w = ref[(size_t) i]; sErr += std::pow (a[(size_t) i] - w, 2); sE += w * w; }
        double out = 0; for (auto v : b) out = std::max (out, (double) std::abs (v));
        check (10 * std::log10 (sErr / sE) < -30 && endOf (a) < 0.26 && out == 0.0, "SLICE HITS: 4. kosketin = 4. isku (" + std::to_string (10 * std::log10 (sErr / sE)) + " dB), kesto " + std::to_string (endOf (a)) + " s, viimeisen palan yli hiljaa");
        z.sliceMode = tk::slGrid; z.sliceGrid = 5; std::array<double, tk::kMaxSlices + 1> so {};
        check (tk::slices (z, *dr, 0, dr->length, so) == 64 && so[64] == dr->length, "SLICE GRID 64");
        z.sliceMode = tk::slOff;
        // POLY-kuorma: 16 ääntä yhtä aikaa alkavilla rakeilla, pahin 128 näytteen lohko
        z.mode = tk::emStretch; z.stAlgo = tk::saPoly; z.speed = 0.4f; z.keytrack = 1.0f; e.setSample (dr.get()); e.setParams (z);
        for (int i = 0; i < 16; ++i) e.noteOn (50 + i, 1.0f);
        double worst = 0, sum = 0; int cnt = 0; float bl[128], br[128];
        for (int i = 0; i < 700; ++i) { std::fill (bl, bl + 128, 0.0f); std::fill (br, br + 128, 0.0f); const auto t0 = std::chrono::steady_clock::now(); e.render (bl, br, 128); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); worst = std::max (worst, ms); sum += ms; ++cnt; }
        std::printf ("        POLY 16 ääntä: keskimäärin %.2f ms, pahin %.2f ms / 2.67 ms:n lohko\n", sum / cnt, worst); e.allNotesOff (true);
        for (int md : { (int) tk::emClassic, (int) tk::emCyclic, (int) tk::emDigi }) { z.mode = md; e.setParams (z); for (int i = 0; i < 16; ++i) e.noteOn (50 + i, 1.0f);
        worst = sum = 0; cnt = 0; for (int i = 0; i < 300; ++i) { const auto t0 = std::chrono::steady_clock::now(); e.render (bl, br, 128); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); worst = std::max (worst, ms); sum += ms; ++cnt; }
        std::printf ("        %s 16 ääntä: keskimäärin %.2f ms, pahin %.2f ms\n", tk::modeNames()[(size_t) md], sum / cnt, worst); e.allNotesOff (true); }
        // EDIT
        auto L = C, R = C; tk::edit::extreme (L, R, sr, 8.0);
        double e1 = 0, e2 = 0, lr = 0; for (size_t i = 0; i < L.size(); ++i) { e1 += L[i] * L[i]; e2 += R[i] * R[i]; lr += L[i] * R[i]; }
        check (std::abs ((double) L.size() / C.size() - 8.0) < 0.01 && tk::edit::peakOf (L, R) < 1.0f && std::abs (lr / std::sqrt (e1 * e2)) < 0.6, "EDIT äärivenytys x8: pituus " + std::to_string (L.size() / sr) + " s, huippu " + std::to_string (tk::edit::peakOf (L, R)) + ", kanavien korrelaatio " + std::to_string (lr / std::sqrt (e1 * e2)));
        L = C; R = C; tk::edit::seamless (L, R); double step = 0; for (size_t i = 1; i < L.size(); ++i) step = std::max (step, (double) std::abs (L[i] - L[i - 1]));
        check (std::abs (L.front() - L.back()) <= 1.5 * step, "EDIT saumaton looppi: sauman hyppy " + std::to_string (std::abs (L.front() - L.back())) + " (suurin askel " + std::to_string (step) + ")");
        L.assign (9600, 0.0f); std::fill (L.begin() + 2000, L.begin() + 5000, 0.5f); R = L; tk::edit::trim (L, R, sr);
        check (L.size() > 3000 && L.size() < 3400, "EDIT TRIM: " + std::to_string (L.size()) + " näytettä");
    }
    // ===================== v0.3.0: korjatut bugit (jokainen mitattu rikki v0.2.0:ssa)
    {
        auto sine = [&] (double hz, double sec, double am = 0.5) { std::vector<float> x ((size_t) (sec * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (am * std::sin (2 * tk::kPi * hz * (double) i / fs)); return x; };
        auto rms = [&] (const std::vector<float>& x, double t0, double t1) { double e = 0; int c = 0; for (int i = (int) (t0 * fs); i < (int) (t1 * fs) && i < (int) x.size(); ++i) { e += x[(size_t) i] * x[(size_t) i]; ++c; } return std::sqrt (e / std::max (1, c)); };
        auto pk = [&] (const std::vector<float>& x) { double m = 0; for (auto v : x) m = std::max (m, (double) std::abs (v)); return m; };
        const auto sx = sine (220, 2); auto sn = tk::build (sx, sx, 1, fs, "s", off, 220.0);
        auto eng = std::make_unique<tk::Engine>(); auto& e = *eng; e.prepare (fs); e.setSample (sn.get());
        tk::Params b; b.cutoff = 20000; b.velAmp = 0; b.autoRoot = false; b.root = 57;
        auto go = [&] (const tk::Params& q, int note, double sec, double rel = 1e9) { e.allNotesOff (true); e.setParams (q); auto y = play (e, note, sec, fs, rel); return y; };
        const std::string M[] = { "CLASSIC", "STRETCH", "GRAIN", "", "", "DIGI", "CYCLIC" };
        for (int m : { 1, 2, 6 })
        {
            auto q = b; q.mode = m; q.reverse = true; const double r1 = rms (go (q, 57, 1.0), 0.1, 0.9);
            q.reverse = false; q.speed = -1; const double r2 = rms (go (q, 57, 1.0), 0.1, 0.9);
            check (r1 > 0.2 && r2 > 0.2, M[m] + ": REVERSE " + std::to_string (r1) + " ja SPEED -100 % " + std::to_string (r2) + " soivat");
            auto z = sx; for (size_t i = 24000; i < z.size(); ++i) z[i] *= 0.1f;
            auto t = tk::build (z, z, 1, fs, "s", off, 220.0); e.setSample (t.get()); q.speed = 1; q.loopMode = tk::lpForward; q.loopStart = 0.5f; q.loopEnd = 0.75f;
            check (rms (go (q, 57, 0.5), 0.05, 0.4) > 0.2, M[m] + ": loopin eteen jäävä alku kuuluu"); e.setSample (sn.get());
        }
        {   // REVERSE venytysmoottorissa = oikeasti takaperin: nouseva sample laskee
            auto z = sx; for (size_t i = 0; i < z.size(); ++i) z[i] *= (float) i / (float) z.size();
            auto t = tk::build (z, z, 1, fs, "s", off, 220.0); e.setSample (t.get()); auto q = b; q.mode = tk::emStretch; q.stAlgo = tk::saPoly; q.reverse = true; q.speed = 0.5f;
            auto y = go (q, 57, 4.2); check (rms (y, 0.2, 0.6) > 2.0 * rms (y, 3.0, 3.4) && endOf (y) > 3.6, "POLY REVERSE 50 %: laskee ja kestää " + std::to_string (endOf (y)) + " s"); e.setSample (sn.get());
        }
        auto levels = [&] (const std::vector<float>& y) { double lo = 9, hi = 0; for (double t = 0.1; t < 2.8; t += 0.01) { const double r = rms (y, t, t + 0.01); lo = std::min (lo, r); hi = std::max (hi, r); } return 20 * std::log10 (hi / lo); };
        { auto q = b; q.loopMode = 1; q.loopStart = 0; q.loopEnd = 0.5f; q.xfade = 0.2f; const double d1 = levels (go (q, 57, 3)); q.loopStart = 0.25f; q.loopEnd = 0.75f; const double d2 = levels (go (q, 57, 3));
          check (d1 < 1.0 && d2 < 1.0, "XFADE: sauman tasovaihtelu " + std::to_string (d1) + " dB (LOOP START 0), " + std::to_string (d2) + " dB (samanvaiheinen)"); }
        { auto q = b; q.reso = 1; q.cutoff = 1500; q.env[0].adsr.r = 0.05f; auto y = go (q, 57, 1.0, 0.5); size_t last = 0; for (size_t i = 0; i < y.size(); ++i) if (y[i] != 0) last = i;
          check (rms (y, last / fs - 0.005, last / fs) < 1e-3, "itsevärähtelevä suodin vaimenee releasessa, ei katkea"); }
        { auto q = b; q.polyphony = 1; e.allNotesOff (true); e.setParams (q); float l[64], r[64]; for (int n : { 57, 60, 64, 67 }) { e.noteOn (n, 1); for (int i = 0; i < 8; ++i) e.render (l, r, 64); } for (int i = 0; i < 100; ++i) e.render (l, r, 64);
          check (e.activeVoices() == 1, "MONO: neljä nopeaa nuottia, soi " + std::to_string (e.activeVoices())); }
        { std::vector<float> z ((size_t) (2 * fs)); uint32_t rs = 5; for (auto& v : z) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; v = (float) ((rs >> 8) / 16777216.0 - 0.5); } auto t = tk::build (z, z, 1, fs, "n", off, 0.0); e.setSample (t.get());
          auto q = b; q.root = 60; q.mode = tk::emGrain; q.grSpray = 0.3f; q.speed = 0; q.scan = 0.4f; q.grSize = 1.0f; q.grDensity = 20; const double r1 = rms (go (q, 57, 4), 2, 4); q.grDensity = 200; const double r2 = rms (go (q, 57, 4), 2, 4);
          check (r2 > 0.8 * r1, "GRAIN DENSITY 200 / SIZE 1 s ei hiljene: " + std::to_string (r1) + " -> " + std::to_string (r2)); e.setSample (sn.get()); }
        {
            std::vector<float> z ((size_t) (2 * fs)); for (size_t i = 0; i < z.size(); ++i) for (int h = 1; h < 30; ++h) z[i] += (float) (0.2 / h * std::sin (2 * tk::kPi * 220 * h * (double) i / fs));
            auto t = tk::build (z, z, 1, fs, "s", off, 220.0); e.setSample (t.get()); auto q = b; q.mode = tk::emStretch; auto y = go (q, 88, 1.0);
            const int N = 16384; std::vector<std::complex<float>> X ((size_t) N); for (int i = 0; i < N; ++i) X[(size_t) i] = (float) (y[(size_t) (24000 + i)] * (0.42 - 0.5 * std::cos (2 * tk::kPi * i / N) + 0.08 * std::cos (4 * tk::kPi * i / N))); tk::fft (X.data(), N, false);
            double ha = 0, ot = 0; const double f0 = 220 * std::exp2 (31 / 12.0); for (int k = 8; k < N / 2; ++k) { const double f = k * fs / N, u = f / f0; (std::abs (u - std::round (u)) * f0 < 4 * fs / N && u > 0.5 ? ha : ot) += std::norm (X[(size_t) k]); }
            check (10 * std::log10 (ot / ha) < -45, "MELODIC +31 st: rahina " + std::to_string (10 * std::log10 (ot / ha)) + " dB (oli -21)"); e.setSample (sn.get());
        }
        { std::vector<float> z (48000); for (int i = 0; i < 4800; ++i) z[(size_t) i] = (float) (0.9 * std::exp (-i / 100.0)); auto t = tk::build (z, z, 1, fs, "k", off, 0.0); e.setSample (t.get()); auto q = b; q.root = 60; q.env[0].adsr.a = 0.0005f; const double h = pk (go (q, 60, 0.1)); check (h > 0.75, "terävä alku säilyy: " + std::to_string (h) + " / 0,9 (oli 0,33)"); e.setSample (sn.get()); }
        { std::vector<float> z ((size_t) (2 * fs)); for (size_t i = (size_t) fs; i < z.size(); ++i) z[i] = 0.8f * (float) std::sin ((double) i * 0.3); auto t = tk::build (z, z, 1, fs, "k", off, 0.0); e.setSample (t.get()); double w = 0;
          for (int m : { 0, 1, 2, 5, 6 }) { auto q = b; q.root = 60; q.sliceMode = tk::slGrid; q.sliceGrid = 0; q.stAlgo = tk::saPoly; q.mode = m; q.digi.hiss = 0; w = std::max (w, pk (go (q, 36, 1.6))); } check (w < 0.06, "SLICE: seuraava pala ei vuoda (" + std::to_string (w) + ")"); e.setSample (sn.get()); }

        // ===================== v0.3.0: ideat
        { auto q = b; q.mode = tk::emGrain; q.end = 0.1f; q.grFb = 0.95f; q.grDensity = 40; q.grSize = 0.12f; auto y = go (q, 57, 8.0, 7.0); const double a = rms (y, 0.05, 0.2), c = rms (y, 5, 6); double worst = pk (y);
          q.grFb = 0.4f; auto y2 = go (q, 57, 8.0); check (c > 0.5 * a && worst <= 1.6 && endOf (y) < 7.6 && endOf (y2) < 6.0, "FEEDBACK 95 %: 0,2 s:n sample soi 6 s:n kohdalla (" + std::to_string (c) + "), huippu " + std::to_string (worst) + "; 40 % hiipuu " + std::to_string (endOf (y2)) + " s:ssa");
          q.grFb = 1.0f; q.grFbPitch = 12; y = go (q, 57, 3.0); double up = 0; for (double hz : { 440.0, 880.0, 1760.0, 3520.0, 7040.0 }) up += band_ (y, hz, 0.5, fs); check (up > 0.03 && up > 3 * band_ (y, 220, 0.5, fs), "FB PITCH +12: oktaavit ylöspäin " + std::to_string (up) + ", 220 Hz " + std::to_string (band_ (y, 220, 0.5, fs))); }
        { const auto bx = sine (330, 2); auto B = tk::build (bx, bx, 1, fs, "b", off, 0.0); auto A0 = tk::build (sx, sx, 1, fs, "a", off, 0.0); e.setSample (A0.get()); e.setSampleB (B.get()); auto q = b; q.root = 60; q.mode = tk::emMorph; q.speed = 0; q.scan = 0.5f; q.blur = 0; std::string t; bool ok = true;
          for (float m : { 0.0f, 0.5f, 1.0f }) { q.morph = m; auto y = go (q, 60, 1.5); const double fa = band_ (y, 220, 0.5, fs), fb = band_ (y, 330, 0.5, fs); t += " " + std::to_string (fa).substr (0, 5) + "/" + std::to_string (fb).substr (0, 5); ok &= m == 0 ? fa > 0.3 && fb < 0.01 : m == 1 ? fb > 0.3 && fa < 0.01 : fa > 0.1 && fb > 0.1; }
          check (ok, "MORPH BLEND 0 / 50 / 100 % (220 / 330 Hz):" + t);
          auto B2 = tk::build (bx, bx, 1, fs, "b", off, 330.0); e.setSample (sn.get()); e.setSampleB (B2.get()); q.root = 57; q.morph = 1; auto y = go (q, 57, 1.5); check (band_ (y, 220, 0.5, fs) > 0.3, "MORPH virittää B:n A:n säveleen");
          for (int ty = 1; ty < tk::moCount; ++ty) { q.morphType = ty; y = go (q, 57, 1.0); check (pk (y) > 0.1 && pk (y) < 1.6, std::string ("MORPH ") + tk::morphNames()[(size_t) ty] + ": huippu " + std::to_string (pk (y))); } e.setSampleB (nullptr); }
        { auto q = b; q.mode = tk::emStretch; q.stAlgo = tk::saPoly; q.warpOn = true; q.warp.n = 1; q.warp.pos[0] = 0.5f; q.warp.spd[0] = 0.5f; q.warp.spd[1] = 2.0f; const double d1 = endOf (go (q, 57, 4)); q.fit = 4; e.setTransport (120, 0, false); const double d2 = endOf (go (q, 57, 6)); q.warpOn = false; const double d3 = endOf (go (q, 57, 6)); q.fit = 2; const double d4 = endOf (go (q, 57, 6));
          check (std::abs (d1 - 2.5) < 0.08 && std::abs (d2 - 4) < 0.08 && std::abs (d3 - 4) < 0.08 && std::abs (d4 - 1) < 0.08, "WARP 50 % / 200 %: " + std::to_string (d1) + " s (2,5); FIT 2 tahtia " + std::to_string (d2) + " ja ilman WARPia " + std::to_string (d3) + " s (4), 2 iskua " + std::to_string (d4) + " s (1)"); }
        {   // kuvio: palat 0..3 = 200, 400, 800, 1600 Hz, järjestys 3, tauko, 1, jatkuu; 120 BPM, 1/8
            std::vector<float> z ((size_t) (2 * fs)); for (size_t i = 0; i < z.size(); ++i) z[i] = (float) (0.5 * std::sin (2 * tk::kPi * 200 * (1 << (i * 4 / z.size())) * (double) i / fs));
            auto t = tk::build (z, z, 1, fs, "p", off, 0.0); e.setSample (t.get()); auto q = b; q.root = 60; q.sliceMode = tk::slGrid; q.sliceGrid = 1; q.seqOn = true; q.seqRate = 6; q.seqSteps = 4;
            e.setSeqStep (0, 3, false); e.setSeqStep (1, tk::Engine::kRest, false); e.setSeqStep (2, 1, true); e.setSeqStep (3, tk::Engine::kTie, false);
            e.setTransport (120, 0, false); auto y = go (q, 36, 2.2, 1.9); auto f = [&] (double hz, double at) { double re = 0, im = 0; for (int i = 0; i < 4800; ++i) { const double w = 2 * tk::kPi * hz * i / fs, x = y[(size_t) (at * fs) + (size_t) i]; re += x * std::cos (w); im += x * std::sin (w); } return std::sqrt (re * re + im * im) / 2400; };
            check (f (1600, 0.1) > 0.3 && rms (y, 0.32, 0.48) < 0.01 && f (400, 0.6) > 0.3 && f (400, 0.8) > 0.3 && f (1600, 1.1) > 0.3 && rms (y, 2.15, 2.2) < 0.02, "SLICE PATTERN: pala, tauko, takaperin, jatkuu, kierros alusta, vapautus hiljentää");
            // isännän tahdissa: aloitus ppq 0,3 -> seuraava askel 0,5 (0,1 s)
            e.allNotesOff (true); e.setParams (q); std::vector<float> L ((size_t) (0.5 * fs)), R (L.size()); e.noteOn (36, 1); for (int i = 0; i < (int) L.size(); i += 480) { e.setTransport (120, 0.3 + 0.02 * (i / 480), true); if (i == 0) { e.allNotesOff (true); e.noteOn (36, 1); } e.render (L.data() + i, R.data() + i, 480); }
            size_t first = 0; while (first < L.size() && std::abs (L[first]) < 0.01f) ++first; e.setTransport (120, 0, false);
            check (std::abs (first / fs - 0.6) < 0.01 || std::abs (first / fs - 0.35) < 0.01, "SLICE PATTERN isännän tahdissa: ensimmäinen ääni " + std::to_string (first / fs) + " s (askel 1 on tauko, askel 2 alkaa 0,35 s)"); e.setSample (sn.get());
        }
        {   // KEEP FORMANT: kaksi säveltä 1 kHz:n formantilla, oktaavi ylös
            std::vector<float> z ((size_t) (2 * fs)); for (size_t i = 0; i < z.size(); ++i) for (double f0 : { 110.0, 138.6 }) for (int h = 1; h < 40; ++h) { const double f = f0 * h; z[i] += (float) (0.05 * std::exp (-std::pow ((f - 1000) / 350, 2)) * std::sin (2 * tk::kPi * f * (double) i / fs + h)); }
            auto t = tk::build (z, z, 1, fs, "f", off, 0.0); e.setSample (t.get()); auto q = b; q.root = 60; q.mode = tk::emStretch; q.stAlgo = tk::saPoly;
            const double c0 = centroid (go (q, 60, 1), 0.4), c1 = centroid (go (q, 72, 1), 0.4); q.stForm = true; auto y0 = go (q, 60, 1); const double c2 = centroid (go (q, 72, 1), 0.4); auto g = q; g.stForm = false; auto y1 = go (g, 60, 1);
            double er = 0, en = 0; for (int i = 9600; i < 40000; ++i) { er += std::pow (y0[(size_t) i] - y1[(size_t) i], 2); en += y1[(size_t) i] * y1[(size_t) i]; }
            check (c1 > 1.7 * c0 && c2 < 1.25 * c0 && 10 * std::log10 (er / en) < -20, "KEEP FORMANT +12 st: väri " + std::to_string (c0) + " Hz -> " + std::to_string (c2) + " (ilman " + std::to_string (c1) + "), juurisävelellä muuttumaton (" + std::to_string (10 * std::log10 (er / en)) + " dB)");
            for (int i = 0; i < 16; ++i) { e.noteOn (50 + i, 1); } double worst = 0, sum = 0; float l[128], r[128]; for (int i = 0; i < 300; ++i) { const auto t0 = std::chrono::steady_clock::now(); e.render (l, r, 128); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); worst = std::max (worst, ms); sum += ms; } std::printf ("        KEEP FORMANT 16 ääntä: keskimäärin %.2f ms, pahin %.2f ms / 2.67 ms\n", sum / 300, worst); e.setSample (sn.get());
        }
        { auto q = b; q.mode = tk::emDigi; q.digi.hiss = 0; q.digi.chip = c64::chDelta; auto y = go (q, 57, 1); check (band_ (y, 220, 0.3, fs) > 0.3, "DIGI DELTA soi (" + std::to_string (band_ (y, 220, 0.3, fs)) + ")");
          q.digi.chip = 0; q.root = 45; q.keytrack = 0; q.digiTone = 0.6f; y = go (q, 69, 1); check (band_ (y, 440, 0.3, fs) > 0.05 && band_ (y, 660, 0.3, fs) > 0.01, "SID TONE 440 Hz + samplen (220 Hz) heiluttamat sivunauhat " + std::to_string (band_ (y, 660, 0.3, fs))); }
        {   // spektrimuokkaus: sävel + naksut
            std::vector<float> z = sine (440, 2, 0.3); for (int k = 1; k < 8; ++k) for (int i = 0; i < 40; ++i) z[(size_t) (k * 12000 + i)] += 0.8f * (i % 2 ? -1.0f : 1.0f);
            auto L = z, R = z; tk::edit::spectralEdit (L, R, tk::edit::Spec::keepTone); auto P = z, Q = z; tk::edit::spectralEdit (P, Q, tk::edit::Spec::keepHits);
            auto near = [&] (const std::vector<float>& x) { double m = 0; for (int k = 1; k < 8; ++k) for (int i = 0; i < 40; ++i) m = std::max (m, (double) std::abs (x[(size_t) (k * 12000 + i)])); return m; };
            check (near (L) < 0.45 && band_ (L, 440, 0.6, fs) > 0.25 && near (P) > 0.55 && band_ (P, 440, 0.6, fs) < 0.05, "KEEP TONE: naksut " + std::to_string (near (z)) + " -> " + std::to_string (near (L)) + "; KEEP HITS: sävel " + std::to_string (band_ (P, 440, 0.6, fs)));
            for (auto op : { tk::edit::Spec::gate, tk::edit::Spec::blur }) { L = z; R = z; tk::edit::spectralEdit (L, R, op); bool fin = true; for (auto v : L) fin &= std::isfinite (v); check (fin && L.size() == z.size() && pk (L) > 0.1 && pk (L) < 1.2, op == tk::edit::Spec::gate ? "SPECTRAL GATE" : "SPECTRAL BLUR"); }
        }
    }
    // ===================== v0.4.0
    {
        auto sine = [&] (double hz, double sec, double am = 0.5) { std::vector<float> x ((size_t) (sec * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (am * std::sin (2 * tk::kPi * hz * (double) i / fs)); return x; };
        auto eng = std::make_unique<tk::Engine>(); auto& e = *eng; e.prepare (fs);
        tk::Params b; b.cutoff = 18000; b.velAmp = 0; b.autoRoot = false; b.root = 57;
        auto both = [&] (const tk::Params& q, int note, double sec, std::vector<float>& R) { e.allNotesOff (true); e.setParams (q); std::vector<float> L ((size_t) (sec * fs)); R.assign (L.size(), 0.0f); e.noteOn (note, 1.0f); for (size_t i = 0; i + 64 <= L.size(); i += 64) e.render (L.data() + i, R.data() + i, 64); return L; };
        std::vector<float> R;
        {   // yli 60 s:n sample: spektrimoottorit löytävät lopunkin (oli: 60 s:n kohta jäi soimaan)
            std::vector<float> x ((size_t) (90 * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (2 * tk::kPi * (i < 60 * fs ? 220.0 : 880.0) * (double) i / fs));
            auto t = tk::build (x, x, 1, fs, "long", off, 220.0); e.setSample (t.get()); bool ok = true; std::string info;
            for (int m : { (int) tk::emFreeze, (int) tk::emResynth, (int) tk::emMorph }) { auto q = b; q.mode = m; q.speed = 0; q.start = 0.85f; q.blur = 0; auto y = both (q, 57, 1.0, R); const double lo = band_ (y, 220, 0.4, fs), hi = band_ (y, 880, 0.4, fs); ok &= hi > 0.3 && lo < 0.02; info += " " + std::to_string (hi).substr (0, 5); }
            check (ok && t->spec->hop == 2 * tk::kSpecHop && t->spec->frames < 5000, "90 s:n sample, kohta 76 s: FREEZE / RESYNTH / MORPH soittavat 880 Hz:" + info);
        }
        {   // stereo säilyy FREEZEssä ja MORPHissa: vasemmalla 220 Hz, oikealla 660 Hz
            const auto l = sine (220, 2), r = sine (660, 2); auto t = tk::build (l, r, 2, fs, "st", off, 0.0); auto mono = tk::build (l, l, 1, fs, "m", off, 0.0); e.setSample (t.get());
            auto q = b; q.root = 60; q.mode = tk::emFreeze; q.speed = 0; q.scan = 0.5f; q.blur = 0; auto L = both (q, 60, 1.0, R);
            const double ll = band_ (L, 220, 0.4, fs), lr = band_ (L, 660, 0.4, fs), rl = band_ (R, 220, 0.4, fs), rr = band_ (R, 660, 0.4, fs);
            check (ll > 0.35 && ll < 0.65 && rr > 0.35 && rr < 0.65 && lr < 0.03 && rl < 0.03, "FREEZE stereo: vasen 220 Hz " + std::to_string (ll) + " (660: " + std::to_string (lr) + "), oikea 660 Hz " + std::to_string (rr) + " (220: " + std::to_string (rl) + ")");
            e.setSampleB (mono.get()); q.mode = tk::emMorph; q.morph = 1; L = both (q, 60, 1.0, R);
            check (std::abs (band_ (L, 220, 0.4, fs) - band_ (R, 220, 0.4, fs)) < 0.03 && band_ (L, 220, 0.4, fs) > 0.3, "MORPH 100 % mono-B:hen: keskellä");
            e.setSample (mono.get()); e.setSampleB (nullptr); q.mode = tk::emFreeze; q.filterOn = false; L = both (q, 60, 1.0, R); double d = 0; for (size_t i = 0; i < L.size(); ++i) d = std::max (d, (double) std::abs (L[i] - R[i]));
            check (d < 1e-5 && band_ (L, 220, 0.4, fs) > 0.4, "FREEZE mono-samplella: kanavien ero " + std::to_string (d) + ", taso " + std::to_string (band_ (L, 220, 0.4, fs)));
        }
        {   // FILTER OFF: ääni läpi sellaisenaan (oletus-Moog 18 kHz:ssä vaimensi 8 kHz:ää lähes 4 dB)
            const auto x = sine (8000, 1); auto t = tk::build (x, x, 1, fs, "hf", off, 0.0); e.setSample (t.get()); auto q = b; q.root = 60;
            const double on = band_ (both (q, 60, 0.9, R), 8000, 0.3, fs); q.filterOn = false; const double offv = band_ (both (q, 60, 0.9, R), 8000, 0.3, fs);
            check (std::abs (offv - 0.5) < 0.01 && on < 0.9 * offv, "FILTER OFF: 8 kHz " + std::to_string (offv) + " / 0,5 (ON: " + std::to_string (on) + ")");
        }
        {   // FB FILTER: kierros tummuu
            std::vector<float> z ((size_t) (0.5 * fs)); uint32_t rs = 9; for (auto& v : z) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; v = (float) ((rs >> 8) / 16777216.0 - 0.5); }
            auto t = tk::build (z, z, 1, fs, "n", off, 0.0); e.setSample (t.get()); auto q = b; q.root = 60; q.mode = tk::emGrain; q.grFb = 0.9f; q.grDensity = 40; q.grSize = 0.1f; q.cutoff = 700; q.fkey = 0;
            auto hf = [&] (const std::vector<float>& y, double t0) { double e2 = 0; double x1 = 0; for (int i = (int) (t0 * fs); i < (int) ((t0 + 0.5) * fs); ++i) { const double h = y[(size_t) i] - x1; x1 = y[(size_t) i]; e2 += h * h; } return std::sqrt (e2 / (0.5 * fs)); };
            auto y1 = both (q, 60, 5.0, R); q.fbFilter = true; auto y2 = both (q, 60, 5.0, R); double pk = 0; for (auto v : y2) pk = std::max (pk, (double) std::abs (v));
            const double c1 = centroid (y1, 4.0), c2 = centroid (y2, 4.0); check (c2 < 0.75 * c1 && hf (y2, 4.0) > 1e-5 && pk < 1.6, "FB FILTER: painopiste 4 s:n kohdalla " + std::to_string (c1) + " -> " + std::to_string (c2) + " Hz" + ", huippu " + std::to_string (pk));
            // suotimen oma vaimennus (SEM noin -10 dB) ei saa tappaa kierrosta
            q.filterType = kh::Suodin::tSem; q.cutoff = 900; q.reso = 0.75f; auto y3 = both (q, 60, 6.0, R); double e5 = 0; for (int i = (int) (5 * fs); i < (int) (6 * fs); ++i) e5 += y3[(size_t) i] * y3[(size_t) i];
            check (std::sqrt (e5 / fs) > 0.01, "FB FILTER + SEM-resonanssi: soi yhä 5 s:n kohdalla (" + std::to_string (std::sqrt (e5 / fs)) + ")");
        }
    }
    {   // jokainen kirjaston suodintyyppi moottorin läpi: soi, pysyy äärellisenä ja rajoissa (v0.3.1: Kuikka LP)
        tk::FlattenOpts fo; auto v = violinish (44100.0, 2.0, fo);
        bool all = true; std::string bad; double kuikka = 0;
        for (int t = 0; t < kh::Suodin::tCount; ++t)
        {
            auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); e.setSample (v.get());
            tk::Params p; p.filterType = t; p.cutoff = 900.0f; p.reso = 0.8f; p.drive = 0.3f; p.luonne = 1.0f; p.fkey = 1.0f; e.setParams (p);
            const auto y = play (e, 57, 1.0, fs, 0.7);
            double pk = 0; bool fin = true; for (float s : y) { fin = fin && std::isfinite (s); pk = std::max (pk, (double) std::abs (s)); }
            if (! fin || pk < 0.003 || pk > 4.0) { all = false; bad += std::string (" ") + kh::Suodin::name (t) + "(" + std::to_string (pk) + ")"; }
            if (t == kh::Suodin::tKuikka) kuikka = pk;
        }
        check (all && std::string (kh::Suodin::name (kh::Suodin::tCount - 1)) == "Kuikka LP", "suotimet (" + std::to_string ((int) kh::Suodin::tCount) + "): soivat ja pysyvät rajoissa, Kuikka LP huippu " + std::to_string (kuikka) + bad);
    }
    // ===================== v0.5.0: AMIGA
    {
        const double sr = 48000.0; std::vector<float> x ((size_t) (2 * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (2 * tk::kPi * 220.0 * (double) i / sr));
        auto sn = tk::build (x, x, 1, sr, "sine", tk::FlattenOpts {}, 220.0); auto eP = std::make_unique<tk::Engine>(); auto& e = *eP; e.prepare (fs); e.setSample (sn.get());
        tk::Params q; q.filterOn = false; q.velAmp = 0.0f; q.mode = tk::emAmiga; q.autoRoot = false; q.root = 57; q.am.rate = 8000; q.am.model = amiga::mA1200;
        auto band = [&] (const std::vector<float>& y, double hz) { double re = 0, im = 0; const int a = (int) (0.2 * fs), N = 24000; for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * tk::kPi * i / N), t = 2 * tk::kPi * hz * i / fs; re += y[(size_t) (a + i)] * w * std::cos (t); im += y[(size_t) (a + i)] * w * std::sin (t); } return 4.0 * std::sqrt (re * re + im * im) / N; };
        auto go = [&] (int n) { e.allNotesOff (true); e.setParams (q); return play (e, n, 1.0, fs); };
        auto a = go (57), b = go (69); const double f = band (a, 220), im1 = band (a, 7780), im2 = band (b, 15560);
        check (f > 0.4 && f < 0.6 && im1 > 0.005 && im2 > 0.003 && band (b, 7560) < 0.3 * im2, "AMIGA: perussävel " + std::to_string (f) + ", peilikuva seuraa säveltä " + std::to_string (im1) + " / " + std::to_string (im2));
        q.am.model = amiga::mA500; const double w = band (go (57), 7780); q.am.led = true; const double l = band (go (57), 7780);
        check (w < 0.65 * im1 && w > 0.4 * im1 && l < 0.25 * w, "AMIGA: A500 vaimentaa 7,8 kHz " + std::to_string (20 * std::log10 (w / im1)) + " dB, LED vielä " + std::to_string (20 * std::log10 (l / w)) + " dB");
        std::vector<float> z ((size_t) sr, 0.0f); z[100] = 0.9f; auto sz = tk::build (z, z, 1, sr, "z", tk::FlattenOpts {}, 220.0); e.setSample (sz.get()); auto h = go (57); double tail = 0; for (size_t i = (size_t) (0.5 * fs); i < h.size(); ++i) tail = std::max (tail, (double) std::abs (h[i])); check (tail < 1e-5, "AMIGA: hiljaisuus on hiljaa (" + std::to_string (tail) + ")");
        e.setSample (sn.get()); bool ok = true; for (int m : { 0, 1 }) for (int bits : { 1, 4, 8 }) for (int n : { 21, 57, 105 }) for (float hot : { 0.0f, 1.0f }) { q.am.model = m; q.am.bits = bits; q.am.hot = hot; q.am.rate = 2000 + 8000 * m; auto y = go (n); double pk = 0; for (auto v : y) { ok &= std::isfinite (v); pk = std::max (pk, (double) std::abs (v)); } if (pk > 1.6 || pk < 0.02) { ok = false; std::printf ("  %d %d %d %g: %g\n", m, bits, n, hot, pk); } }
        check (ok, "AMIGA: mallit, bitit ja 7 oktaavia rajoissa");
        // samplen oma stereo säilyy, MONO yhdistää: ei kovaa stereota kummassakaan
        std::vector<float> R = x; for (auto& v : R) v *= 0.5f; auto st = tk::build (x, R, 2, sr, "st", tk::FlattenOpts {}, 220.0); e.setSample (st.get()); q = {}; q.filterOn = false; q.mode = tk::emAmiga; q.autoRoot = false; q.root = 57; double el[2] {}, er[2] {};
        for (int mono = 0; mono < 2; ++mono) { q.am.mono = mono; e.allNotesOff (true); e.setParams (q); e.noteOn (57, 1.0f); std::vector<float> u (24000), v (24000); for (int i = 0; i < 24000; i += 240) e.render (&u[(size_t) i], &v[(size_t) i], 240); for (size_t i = 4000; i < 24000; ++i) { el[mono] += u[i] * u[i]; er[mono] += v[i] * v[i]; } }
        check (std::abs (std::sqrt (er[0] / el[0]) - 0.5) < 0.03 && std::abs (er[1] / el[1] - 1.0) < 1e-6, "AMIGA: SAMPLE pitää samplen stereon, MONO keskellä");
    }
    std::printf ("%d virhettä\n", fails);
    return fails;
}
