// Taikina: moottorin testit ilman JUCEa (CMake -DTK_BUILD_TESTS=ON). Tulostaa "ok" / "FAIL" ja palauttaa virheiden määrän.
#include <cstdio>
#include <string>
#include "Engine.h"
#include "Efektit.h"
#include "ParamDefs.h"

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
    tk::Engine e; e.prepare (fs); e.setSample (f.get());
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
        tk::Engine e2; e2.prepare (fs); e2.setSample (st.get());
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
        tk::Engine e3; e3.prepare (fs); e3.setSample (st.get());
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
        tk::Engine e; e.prepare (fs); e.setSample (sn.get());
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
        tk::Engine e; e.prepare (fs); tk::Params q; q.macro[1] = 0.5f; q.mat[0] = { tk::msMacro2, tk::mdFx3Mix, tk::msOff, 0.8f };
        q.mat[1] = { tk::msVel, tk::mdFx1A, tk::msOff, 1.0f };   // äänikohtainen lähde: ei vaikutusta efektiin
        e.setParams (q);
        double fm[tk::kFxSlots * 2]; e.fxMods (fm);
        check (std::abs (fm[5] - 0.4) < 1e-6 && fm[0] == 0.0, "MACRO 2 -> FX 3 MIX: +" + std::to_string (fm[5]) + ", VELOCITY -> FX 1 A ohitetaan");
    }
    std::printf ("%d virhettä\n", fails);
    return fails;
}
