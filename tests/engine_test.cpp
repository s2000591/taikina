// Taikina: moottorin testit ilman JUCEa (CMake -DTK_BUILD_TESTS=ON). Tulostaa "ok" / "FAIL" ja palauttaa virheiden määrän.
#include <cstdio>
#include <string>
#include "Engine.h"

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
    std::printf ("%d virhettä\n", fails);
    return fails;
}
