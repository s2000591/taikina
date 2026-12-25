#pragma once
// Taikina: samplen muokkaukset (EDIT-valikko), ei JUCEa. Kaikki tehdään viestisäikeessä alkuperäiseen dataan,
// ja lopputulos rakennetaan uudelleen (Sample.h build). Kaikki huiput pysyvät alle 1:n, jos ne olivat sitä ennenkin.
#include <algorithm>
#include <array>
#include <atomic>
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
    double xy = 0, xx = 1e-12, yy = 1e-12;   // samanvaiheinen sauma ei saa pullistua
    for (int i = 0; i < x; ++i) { const double u = L[(size_t) i] + R[(size_t) i], v = L[(size_t) (m + i)] + R[(size_t) (m + i)]; xy += u * v; xx += u * u; yy += v * v; }
    const double c = std::clamp (xy / std::sqrt (xx * yy), -0.6, 1.0);
    for (auto* b : { &L, &R })
    {
        for (int i = 0; i < x; ++i)
        {
            const double t = (double) i / x, ga = std::sin (t * 1.5707963), gb = std::cos (t * 1.5707963);
            (*b)[(size_t) i] = (float) (((*b)[(size_t) i] * ga + (*b)[(size_t) (m + i)] * gb) / std::sqrt (1.0 + 2.0 * c * ga * gb));
        }
        b->resize ((size_t) m);
    }
    const float p = peakOf (L, R); if (p > 0.99f) normalize (L, R, 0.98f);
}
// Spektrimuokkaukset: STFT 2048 / 512, molemmat kanavat samalla maskilla (stereokuva säilyy).
//   keepTone / keepHits  mediaanisuodatus: sävelet ovat spektrissä vaakaviivoja, iskut pystyviivoja (Fitzgeraldin menetelmä)
//   gate                 jokainen taajuus omana porttinaan: kohinapohja ja kaikuhäntä pois
//   blur                 voimakkuudet pehmenevät ajassa ja vaiheet sekoittuvat: sumea, unenomainen
enum class Spec { keepTone, keepHits, gate, blur };
inline void spectralEdit (Buf& L, Buf& R, Spec op, uint32_t seed = 1, const std::atomic<bool>* cancel = nullptr)
{
    const int n = (int) L.size(), N = 2048, H = 512, B = N / 2 + 1; if (n < N) return;
    const int F = (n + N) / H + 1;
    const float p0 = peakOf (L, R);
    std::vector<std::complex<float>> X ((size_t) N);
    std::vector<float> win ((size_t) N), M ((size_t) F * B), G ((size_t) F * B, 1.0f);
    for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (6.283185307179586 * i / N));
    auto load = [&] (int f) { for (int i = 0; i < N; ++i) { const int j = f * H - N + H + i; const bool in = j >= 0 && j < n; X[(size_t) i] = in ? std::complex<float> (L[(size_t) j] * win[(size_t) i], R[(size_t) j] * win[(size_t) i]) : std::complex<float>(); } fft (X.data(), N, false); };
    for (int f = 0; f < F; ++f)
    {
        load (f);
        for (int b = 0; b < B; ++b)   // L + jR samassa muunnoksessa: |L|^2 + |R|^2 peilibinien avulla
        { const auto a = X[(size_t) b], c = std::conj (X[(size_t) ((N - b) % N)]); M[(size_t) (f * B + b)] = std::sqrt (0.25f * (std::norm (a + c) + std::norm (a - c))); }
    }
    auto at = [&] (int f, int b) { return M[(size_t) (std::clamp (f, 0, F - 1) * B + std::clamp (b, 0, B - 1))]; };
    if (op == Spec::keepTone || op == Spec::keepHits)
    {
        constexpr int K = 17; std::array<float, K> h, v;
        for (int f = 0; f < F; ++f) for (int b = 0; b < B; ++b)
        {
            if (b == 0 && cancel != nullptr && cancel->load()) return;   // ikkuna suljettiin kesken
            for (int k = 0; k < K; ++k) { h[(size_t) k] = at (f + k - K / 2, b); v[(size_t) k] = at (f, b + k - K / 2); }
            std::nth_element (h.begin(), h.begin() + K / 2, h.end()); std::nth_element (v.begin(), v.begin() + K / 2, v.end());
            const float a = h[K / 2] * h[K / 2], c = v[K / 2] * v[K / 2], t = (op == Spec::keepTone ? a : c) / (a + c + 1e-20f);
            G[(size_t) (f * B + b)] = t * t * (3.0f - 2.0f * t);
        }
    }
    else if (op == Spec::gate)
    {
        std::vector<float> row ((size_t) F), pk ((size_t) B);
        float top = 0;
        for (int b = 0; b < B; ++b) { for (int f = 0; f < F; ++f) row[(size_t) f] = at (f, b); std::nth_element (row.begin(), row.begin() + F * 95 / 100, row.end()); pk[(size_t) b] = row[(size_t) (F * 95 / 100)]; top = std::max (top, pk[(size_t) b]); }
        for (int b = 0; b < B; ++b)
        {
            const float th = std::max (0.12f * pk[(size_t) b], 0.002f * top); float g = 0;
            for (int f = 0; f < F; ++f) { const float x = at (f, b) / (th + 1e-20f), w = std::min (1.0f, x * x * x); g = w > g ? w : g + (w - g) * 0.4f; G[(size_t) (f * B + b)] = g; }
        }
    }
    else
    {
        for (int b = 0; b < B; ++b)   // molempiin suuntiin, noin 100 ms
        {
            float y = 0; for (int f = 0; f < F; ++f) { y += (at (f, b) - y) * 0.12f; G[(size_t) (f * B + b)] = y; }
            y = 0; for (int f = F - 1; f >= 0; --f) { y += (G[(size_t) (f * B + b)] - y) * 0.12f; G[(size_t) (f * B + b)] = y; }
        }
    }
    uint32_t rs = seed * 2654435761u | 1u; auto rnd = [&] { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) * (1.0f / 16777216.0f); };
    double e0 = 0; for (int i = 0; i < n; ++i) e0 += (double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i];
    Buf oL ((size_t) n, 0.0f), oR ((size_t) n, 0.0f);
    for (int f = 0; f < F; ++f)
    {
        load (f);
        for (int b = 0; b < B; ++b)
        {
            const int m = (N - b) % N; auto a = X[(size_t) b], c = X[(size_t) m];
            if (op == Spec::blur)
            {
                const float g = std::min (50.0f, G[(size_t) (f * B + b)] / (at (f, b) + 1e-9f));
                const float ph = b > 0 && b < N / 2 ? 6.2831853f * rnd() : 0.0f; const std::complex<float> q = std::polar (g, ph);
                X[(size_t) b] = a * q; if (m != b) X[(size_t) m] = c * std::conj (q);
            }
            else { const float g = G[(size_t) (f * B + b)]; X[(size_t) b] = a * g; if (m != b) X[(size_t) m] = c * g; }
        }
        fft (X.data(), N, true);
        const float k = 1.0f / (1.5f * (float) N);   // Hann^2, limitys 75 %: summa 1,5
        for (int i = 0; i < N; ++i) { const int j = f * H - N + H + i; if (j >= 0 && j < n) { oL[(size_t) j] += X[(size_t) i].real() * win[(size_t) i] * k; oR[(size_t) j] += X[(size_t) i].imag() * win[(size_t) i] * k; } }
    }
    L = std::move (oL); R = std::move (oR);
    if (op == Spec::blur)
    {
        double e1 = 1e-20; for (int i = 0; i < n; ++i) e1 += (double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i];
        const float g = (float) std::sqrt (e0 / e1); for (auto& v : L) v *= g; for (auto& v : R) v *= g;
    }
    if (const float p = peakOf (L, R); p > std::max (p0, 0.98f)) normalize (L, R, std::max (p0, 0.98f));
}
// Äärivenytys (Paulstretchin idea: isot ikkunat, voimakkuudet säilyvät, vaiheet satunnaisia -> tasainen ambient-matto).
// Kanavilla omat vaiheet: mono levenee stereoksi. Taso palautetaan alkuperäisen RMS:ään.
inline void extreme (Buf& L, Buf& R, double rate, double factor, uint32_t seed = 1, double maxSec = 180.0, const std::atomic<bool>* cancel = nullptr)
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
            if (cancel != nullptr && cancel->load()) return;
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
