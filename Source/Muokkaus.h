#pragma once
// Taikina: samplen muokkaukset (EDIT-valikko), ei JUCEa. Kaikki tehdään viestisäikeessä alkuperäiseen dataan,
// ja lopputulos rakennetaan uudelleen (Sample.h build). Kaikki huiput pysyvät alle 1:n, jos ne olivat sitä ennenkin.
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>
#include "Spectrum.h"

namespace tk::edit
{
using Buf = std::vector<float>;
inline float peakOf (const Buf& L, const Buf& R) { float p = 0; for (auto v : L) p = std::max (p, std::abs (v)); for (auto v : R) p = std::max (p, std::abs (v)); return p; }

inline void normalize (Buf& L, Buf& R, float to = 0.98f)
{
    const float p = peakOf (L, R); if (p < 1e-7f) return;
    for (auto& v : L) v *= to / p;
    for (auto& v : R) v *= to / p;
}
inline void crop (Buf& L, Buf& R, int a, int b)
{
    a = std::clamp (a, 0, (int) L.size()); b = std::clamp (b, a, (int) L.size());
    L = Buf (L.begin() + a, L.begin() + b); R = Buf (R.begin() + a, R.begin() + b);
}
inline void reverse (Buf& L, Buf& R) { std::reverse (L.begin(), L.end()); std::reverse (R.begin(), R.end()); }
inline void fade (Buf& L, Buf& R, int in, int out)
{
    const int n = (int) L.size(); in = std::min (in, n); out = std::min (out, n);
    for (int i = 0; i < in; ++i) { const float g = (float) i / in; L[(size_t) i] *= g; R[(size_t) i] *= g; }
    for (int i = 0; i < out; ++i) { const float g = (float) i / out; L[(size_t) (n - 1 - i)] *= g; R[(size_t) (n - 1 - i)] *= g; }
}
// hiljaisuus pois alusta ja lopusta (raja huipusta), 1 ms ennen ja 5 ms jälkeen jää
inline void trim (Buf& L, Buf& R, double rate, double db = -60.0)
{
    const int n = (int) L.size(); const float th = peakOf (L, R) * (float) std::pow (10.0, db / 20.0);
    int a = 0, b = n;
    while (a < n && std::abs (L[(size_t) a]) <= th && std::abs (R[(size_t) a]) <= th) ++a;
    while (b > a && std::abs (L[(size_t) b - 1]) <= th && std::abs (R[(size_t) b - 1]) <= th) --b;
    if (a >= b) return;
    crop (L, R, std::max (0, a - (int) (0.001 * rate)), std::min (n, b + (int) (0.005 * rate)));
}
// koko sample saumattomaksi loopiksi: lopun pala ristihäivytetään alkuun (tehovakio), pituus lyhenee x:n verran
inline void seamless (Buf& L, Buf& R, double part = 0.25)
{
    const int n = (int) L.size(), x = (int) (n * std::clamp (part, 0.01, 0.5)); if (n < 64) return;
    const int m = n - x;
    for (auto* b : { &L, &R })
    {
        for (int i = 0; i < x; ++i)
        {
            const double t = (double) i / x;
            (*b)[(size_t) i] = (float) ((*b)[(size_t) i] * std::sin (t * 1.5707963) + (*b)[(size_t) (m + i)] * std::cos (t * 1.5707963));
        }
        b->resize ((size_t) m);
    }
    const float p = peakOf (L, R); if (p > 0.99f) normalize (L, R, 0.98f);
}
// Äärivenytys (Paulstretchin idea: isot ikkunat, voimakkuudet säilyvät, vaiheet satunnaisia -> tasainen ambient-matto).
// Kanavilla omat vaiheet: mono levenee stereoksi. Taso palautetaan alkuperäisen RMS:ään.
inline void extreme (Buf& L, Buf& R, double rate, double factor, uint32_t seed = 1, double maxSec = 180.0)
{
    const int n = (int) L.size(); if (n < 256) return;
    const int N = rate > 60000.0 ? 32768 : 16384, H = N / 4;
    const int outLen = (int) std::min (maxSec * rate, n * factor);
    uint32_t rs = seed * 2654435761u | 1u;
    auto rnd = [&] { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) * (1.0f / 16777216.0f); };
    std::vector<float> win ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (6.283185307179586 * i / N));
    std::vector<std::complex<float>> f ((size_t) N);
    for (auto* b : { &L, &R })
    {
        double e0 = 0; for (auto v : *b) e0 += (double) v * v;
        Buf out ((size_t) (outLen + N), 0.0f);
        for (int o = 0; o < outLen + N / 2; o += H)
        {
            const int c = (int) ((double) o / factor);   // ikkunan keskikohta lähteessä
            for (int i = 0; i < N; ++i) { const int j = c - N / 2 + i; f[(size_t) i] = { j >= 0 && j < n ? (*b)[(size_t) j] * win[(size_t) i] : 0.0f, 0.0f }; }
            fft (f.data(), N, false);
            f[0] = 0.0f; f[(size_t) N / 2] = 0.0f;
            for (int k = 1; k < N / 2; ++k) { f[(size_t) k] = std::polar (std::abs (f[(size_t) k]), 6.2831853f * rnd()); f[(size_t) (N - k)] = std::conj (f[(size_t) k]); }
            fft (f.data(), N, true);
            for (int i = 0; i < N; ++i) { const int j = o - N / 2 + i; if (j >= 0 && j < outLen) out[(size_t) j] += f[(size_t) i].real() * win[(size_t) i]; }
        }
        out.resize ((size_t) outLen);
        double e1 = 0; for (auto v : out) e1 += (double) v * v;
        const double g = e1 > 0 ? std::sqrt ((e0 / n) / (e1 / outLen)) : 0.0;
        for (auto& v : out) v = (float) (v * g);
        *b = std::move (out);
    }
    if (peakOf (L, R) > 0.98f) normalize (L, R, 0.98f);
    fade (L, R, (int) (0.01 * rate), (int) (0.05 * rate));
}
} // namespace tk::edit
