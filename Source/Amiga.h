#pragma once
// Amiga-tyylinen toisto (ei JUCEa, ei emulaattorikoodia). Mitä mallinnetaan:
//   - LEVYKE: sample tallennetaan matalalla näytetaajuudella ja 8 bitillä (1-8).
//   - PAULA: sävel tehdään lukemalla samoja näytteitä nopeammin tai hitaammin, eikä mitään pehmennetä välissä. Arvo pysyy
//     seuraavaan asti, joten matalat sävelet rahisevat ja peilikuvat seuraavat säveltä.
//   - A500: kiinteä alipäästö (noin 4,9 kHz, 6 dB). A1200: ei käytännössä kuuluvaa alipäästöä.
//   - LED-suodin: 12 dB Butterworth noin 3,3 kHz:ssä, päälle ja pois kuten virtavalon mukana.
// Kovaa stereota (kanavat äärilaidoissa) ei tehdä tarkoituksella: sample soi omassa stereossaan tai monona.
#include <algorithm>
#include <cmath>
#include "C64Digi.h"

namespace amiga
{
enum Model { mA500 = 0, mA1200, mCount };
struct AmigaParams { double rate = 16574.0; int bits = 8, model = mA500; bool led = false, mono = false; double hot = 0.0; };

class Paula
{
public:
    void reset (uint32_t seed) { digi.reset (seed); for (int c = 0; c < 2; ++c) { rc[c] = 0.0; z1[c] = z2[c] = 0.0; } }
    template <class Read> void tick (const AmigaParams& p, double ratio, double fs, Read&& read, double& l, double& r)
    {
        c64::DigiParams d; d.chip = c64::chPaula; d.rate = p.rate; d.bits = p.bits; d.keyClock = true; d.bad = 0.0; d.hiss = 0.0;
        const bool mono = p.mono;
        digi.tick (d, ratio, fs, [&] (double t, double per, double& a, double& b) { read (t, per, a, b); if (mono) a = b = 0.5 * (a + b); }, l, r);
        if (fs != rate) prepare (fs);
        double x[2] { l, r };
        for (int c = 0; c < 2; ++c)
        {
            if (p.model == mA500) { rc[c] += (x[c] - rc[c]) * kRc; x[c] = rc[c]; }
            // LED: suodin pyörii aina, joten kytkentä ei naksahda tyhjästä tilasta
            const double y = b0 * x[c] + z1[c]; z1[c] = 2.0 * b0 * x[c] - a1 * y + z2[c]; z2[c] = b0 * x[c] - a2 * y;
            if (p.led) x[c] = y;
        }
        l = x[0]; r = x[1];
    }
private:
    void prepare (double fs)
    {
        rate = fs; kRc = 1.0 - std::exp (-6.283185307 * 4900.0 / fs);
        const double K = std::tan (3.14159265359 * std::min (3275.0, 0.45 * fs) / fs), n = 1.0 / (1.0 + std::sqrt (2.0) * K + K * K);
        b0 = K * K * n; a1 = 2.0 * (K * K - 1.0) * n; a2 = (1.0 - std::sqrt (2.0) * K + K * K) * n;
    }
    c64::Digi digi; double rate = 0.0, kRc = 1.0, b0 = 1.0, a1 = 0.0, a2 = 0.0, rc[2] {}, z1[2] {}, z2[2] {};
};
// Paljonko sample veisi levyltä (880 kt): tavuja, 8 bittiä näytettä kohden
inline double diskBytes (double seconds, double rate, bool mono, int channels) { return seconds * rate * (mono ? 1 : std::max (1, channels)); }
constexpr double kDisk = 901120.0;
} // namespace amiga
