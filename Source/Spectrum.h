#pragma once
// Taikina: FREEZE- ja RESYNTH-moottorien analyysi ja synteesi (ei JUCEa, C++17).
//
// Analyysi (latausvaiheessa, koko sample; yli 60 s:n samplessa kehyksiä harvemmin): STFT N = 2048, hyppy 512, Hann. Jokaisesta kehyksestä talteen
//   - voimakkuusspektri (mono, 1025 bin) FREEZEä varten
//   - 64 voimakkainta huippua (taajuus parabolisella tarkennuksella, voimakkuus) RESYNTHiä varten
//
// FREEZE: lukukohdan kehys (kahden kehyksen välillä liukuen) soitetaan uudelleen omilla vaiheilla: jokainen
//   bin etenee omalla taajuudellaan (yhtenäinen, "jäätynyt" sävy), SHIMMER sekoittaa vaiheita satunnaisesti
//   (huojuva, kuoromainen). BLUR = ajallinen pehmennys (spektri muuttuu hitaasti, kun lukukohta liikkuu).
//   Sävelsiirto: binien taajuudet skaalataan (resampling spektrissä); kosketin soittaa kuten muissa moottoreissa.
//   Ulostulo: IFFT, Hann, limitys 75 %, viive 2048 näytettä.
// RESYNTH (Panharmonium-henkinen): N voimakkainta huippua ohjaavat N oskillaattoria (valittava aallonmuoto).
//   Oskillaattori i seuraa i:nneksi voimakkainta huippua; GLIDE liu'uttaa taajuuden, BLUR voimakkuuden.
//   STRETCH venyttää osasävelten välejä (harmoninen -> kellomainen), SLICE pitää analyysin paikallaan
//   (ms, 0 = jatkuva) ja tekee rytmisiä spektrin vaihdoksia.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

namespace tk
{
constexpr int kSpecN = 2048, kSpecHop = 512, kSpecBins = kSpecN / 2 + 1, kPeaks = 64;

// radix-2 FFT paikallaan (n = 2^k, enintään 32768); inverse ilman 1/n-skaalausta. Kertoimet taulukosta: nopeampi ja
// tarkempi kuin juoksevasti kertomalla. Taulukko luodaan ennen äänisäiettä (Engine::prepare).
struct FftTable
{
    static constexpr int N = 32768;
    std::vector<std::complex<float>> w;
    FftTable() : w ((size_t) N / 2) { for (int i = 0; i < N / 2; ++i) { const double a = -2.0 * 3.14159265358979323846 * i / N; w[(size_t) i] = { (float) std::cos (a), (float) std::sin (a) }; } }
    static const FftTable& get() { static const FftTable t; return t; }
};
inline void fft (std::complex<float>* a, int n, bool inverse)
{
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    const auto* W = FftTable::get().w.data();
    const float sg = inverse ? -1.0f : 1.0f;
    for (int len = 2; len <= n; len <<= 1)
    {
        const int st = FftTable::N / len, h = len / 2;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < h; ++k)
            {
                const float wr = W[k * st].real(), wi = sg * W[k * st].imag();
                const float br = a[i + k + h].real(), bi = a[i + k + h].imag();
                const float vr = br * wr - bi * wi, vi = br * wi + bi * wr;
                const float ur = a[i + k].real(), ui = a[i + k].imag();
                a[i + k] = { ur + vr, ui + vi }; a[i + k + h] = { ur - vr, ui - vi };
            }
    }
}

struct Spectral
{
    int frames = 0, hop = kSpecHop;    // hop: kehysten väli lähteen näytteinä (yli 60 s:n samplessa kSpecHopin monikerta, muisti pysyy samana)
    double rate = 48000.0;
    std::vector<uint8_t> bal;          // stereo: vasemman kanavan osuus tehosta 0..255 (frames * kSpecBins); tyhjä = mono
    std::vector<float> mag;            // frames * kSpecBins
    std::vector<float> pkHz, pkAmp;    // frames * kPeaks (voimakkuusjärjestyksessä, puuttuvat = 0)
    const uint8_t* balance (int f) const { return bal.empty() ? nullptr : bal.data() + (size_t) std::clamp (f, 0, frames - 1) * kSpecBins; }
    const float* frame (int f) const { return mag.data() + (size_t) std::clamp (f, 0, frames - 1) * kSpecBins; }
};

inline std::shared_ptr<Spectral> analyzeSpectrum (const std::vector<float>& L, const std::vector<float>& R, int n, double rate, bool stereo = false)
{
    auto sp = std::make_shared<Spectral>();
    sp->rate = rate;
    const int len = n;
    if (len < kSpecN / 4) return sp;
    sp->hop = kSpecHop * std::max (1, (int) std::ceil (len / (60.0 * rate)));
    const int H = sp->hop;
    sp->frames = len / H + 1;
    if (stereo) sp->bal.assign ((size_t) sp->frames * kSpecBins, 128);
    sp->mag.assign ((size_t) sp->frames * kSpecBins, 0.0f);
    sp->pkHz.assign ((size_t) sp->frames * kPeaks, 0.0f); sp->pkAmp.assign ((size_t) sp->frames * kPeaks, 0.0f);
    std::vector<std::complex<float>> buf (kSpecN);
    std::vector<float> win (kSpecN);
    for (int i = 0; i < kSpecN; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / kSpecN));
    const float norm = 4.0f / kSpecN;   // siniaalto A -> huippu A (Hann: summa N/2, yksipuolinen x2)
    std::vector<std::pair<float, int>> cand;
    for (int f = 0; f < sp->frames; ++f)
    {
        const int c = f * H;   // kehyksen keskikohta
        for (int i = 0; i < kSpecN; ++i)
        {
            const int j = c - kSpecN / 2 + i;
            const bool in = j >= 0 && j < len;
            if (stereo) buf[(size_t) i] = in ? std::complex<float> (L[(size_t) j] * win[(size_t) i], R[(size_t) j] * win[(size_t) i]) : std::complex<float>();
            else buf[(size_t) i] = { in ? 0.5f * (L[(size_t) j] + R[(size_t) j]) * win[(size_t) i] : 0.0f, 0.0f };
        }
        fft (buf.data(), kSpecN, false);
        float* m = sp->mag.data() + (size_t) f * kSpecBins;
        if (! stereo) for (int k = 0; k < kSpecBins; ++k) m[k] = std::abs (buf[(size_t) k]) * norm;
        else   // L + jR yhdellä muunnoksella: kanavien spektrit peilibinien avulla. Voimakkuus = kanavien RMS, bal = vasemman osuus.
        {
            uint8_t* bl = sp->bal.data() + (size_t) f * kSpecBins;
            for (int k = 0; k < kSpecBins; ++k)
            {
                const auto a = buf[(size_t) k], c = std::conj (buf[(size_t) ((kSpecN - k) % kSpecN)]);
                const float pl = 0.25f * std::norm (a + c), pr = 0.25f * std::norm (a - c);
                m[k] = std::sqrt (0.5f * (pl + pr)) * norm;
                bl[k] = (uint8_t) std::lround (255.0f * pl / (pl + pr + 1e-20f));
            }
        }
        // huiput: paikalliset maksimit, parabolinen tarkennus (log-voimakkuus)
        cand.clear();
        for (int k = 2; k < kSpecBins - 2; ++k)
            if (m[k] > m[k - 1] && m[k] >= m[k + 1] && m[k] > 1e-5f) cand.push_back ({ m[k], k });
        const int take = std::min ((int) cand.size(), kPeaks);
        std::partial_sort (cand.begin(), cand.begin() + take, cand.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        for (int i = 0; i < take; ++i)
        {
            const int k = cand[(size_t) i].second;
            const double a = std::log (m[k - 1] + 1e-9), b = std::log (m[k] + 1e-9), g = std::log (m[k + 1] + 1e-9);
            const double den = a - 2.0 * b + g, d = std::abs (den) > 1e-12 ? 0.5 * (a - g) / den : 0.0;
            sp->pkHz[(size_t) f * kPeaks + (size_t) i] = (float) ((k + std::clamp (d, -0.5, 0.5)) * rate / kSpecN);
            sp->pkAmp[(size_t) f * kPeaks + (size_t) i] = (float) std::exp (b - 0.25 * (a - g) * d);
        }
    }
    return sp;
}

// sini taulukosta (4096 pistettä, lineaarinen interpolointi)
inline float fastSin (double ph)   // ph 0..1
{
    struct T { float v[4097]; T() { for (int i = 0; i <= 4096; ++i) v[i] = (float) std::sin (2.0 * 3.14159265358979323846 * i / 4096.0); } };
    static const T t;
    const double x = (ph - std::floor (ph)) * 4096.0; const int i = (int) x; const float f = (float) (x - i);
    return t.v[i] + (t.v[i + 1] - t.v[i]) * f;
}

// spektrin verho: liukuva keskiarvo ±half binin yli (formantit ilman yksittäisiä osasäveliä)
inline void smoothSpectrum (const float* in, float* out, int half)
{
    double sum = 0; int n = 0;
    for (int b = 0; b < half && b < kSpecBins; ++b) { sum += in[b]; ++n; }
    for (int b = 0; b < kSpecBins; ++b)
    {
        if (b + half < kSpecBins) { sum += in[b + half]; ++n; }
        if (b - half - 1 >= 0) { sum -= in[b - half - 1]; --n; }
        out[b] = (float) std::max (0.0, sum / std::max (1, n));
    }
}

// ---------------------------------------------------------------------------
// FREEZE-äänen tila
struct FreezeState
{
    std::array<std::complex<float>, kSpecN> buf {};
    std::array<float, kSpecBins> cur {}, phase {}, peakPh {};
    std::array<float, kSpecN + kSpecHop> out {}, outR {};   // limitys-summa
    int outPos = kSpecHop; bool first = true;
    uint32_t rng = 1;
    void reset (uint32_t seed) { out.fill (0.0f); outR.fill (0.0f); cur.fill (0.0f); outPos = kSpecHop; first = true; rng = seed | 1u; for (auto& p : phase) p = 0.0f; for (auto& p : peakPh) p = 0.0f; }
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng >> 8) * (1.0f / 16777216.0f); }
    // Kehyksen voimakkuudet ulostulon bineissä: frameF = liukuva kehys, ratio = sävelsuhde (ulostulo / lähde)
    static void spectrumAt (const Spectral& sp, double frameF, double ratio, double fs, float* o)
    {
        const int f0 = (int) std::floor (frameF); const float t = (float) (frameF - f0);
        const float* A = sp.frame (f0); const float* B = sp.frame (f0 + 1);
        const double step = fs / sp.rate / ratio;   // ulostulon bini -> lähteen bini
        for (int b = 0; b < kSpecBins; ++b)
        {
            const double x = b * step;
            o[b] = 0.0f;
            if (x >= kSpecBins - 1) continue;
            const int i = (int) x; const float u = (float) (x - i);
            const float a = A[i] + (A[i + 1] - A[i]) * u, c = B[i] + (B[i + 1] - B[i]) * u;
            o[b] = a + (c - a) * t;
        }
    }
    // stereokuva kohdassa frameF: vasemman osuus tehosta 0..1 ulostulon bineissä (false = mono-sample)
    static bool balanceAt (const Spectral& sp, double frameF, double ratio, double fs, float* o)
    {
        const uint8_t* B = sp.balance ((int) std::lround (frameF));
        if (B == nullptr) return false;
        const double step = fs / sp.rate / ratio;
        for (int b = 0; b < kSpecBins; ++b) { const int i = (int) (b * step + 0.5); o[b] = i < kSpecBins ? B[i] * (1.0f / 255.0f) : 0.5f; }
        return true;
    }
    // uusi hyppy: tavoitespektri (kSpecBins), blur 0..1, shimmer 0..1, bal = vasemman osuus (nullptr = mono)
    void hop (const float* target, double blur, double shimmer, const float* bal = nullptr)
    {
        const float k = first ? 1.0f : (float) (1.0 - std::clamp (blur, 0.0, 0.999));
        first = false;
        for (int b = 0; b < kSpecBins; ++b) cur[(size_t) b] += (target[b] - cur[(size_t) b]) * k;
        // Vaiheet: huippulukittu (identity phase locking). Jokainen huippu etenee oman, binien väliin tarkennetun
        // taajuutensa mukaan (parabolinen tarkennus), ja sen vaikutusalueen binit (laaksosta laaksoon) seuraavat
        // huippua vaihe-erolla pi per bin (Hann-ikkunan sivubinit). Näin sävel on oikea eikä binien keskitaajuus.
        // SHIMMER lisää huipun vaiheeseen satunnaisuutta (huojuva, kuoromainen).
        int b = 1;
        while (b < kSpecBins - 1)
        {
            // seuraava huippu ja sen alue
            int pk = b; while (pk < kSpecBins - 1 && cur[(size_t) pk + 1] > cur[(size_t) pk]) ++pk;
            int end = pk; while (end < kSpecBins - 1 && cur[(size_t) end + 1] <= cur[(size_t) end]) ++end;
            double fb = pk;
            if (pk > 0 && pk < kSpecBins - 1)
            {
                const double a = std::log (cur[(size_t) pk - 1] + 1e-12f), c0 = std::log (cur[(size_t) pk] + 1e-12f), g = std::log (cur[(size_t) pk + 1] + 1e-12f);
                const double den = a - 2.0 * c0 + g;
                if (std::abs (den) > 1e-12) fb += std::clamp (0.5 * (a - g) / den, -0.5, 0.5);
            }
            float& pp = peakPh[(size_t) pk];
            pp = (float) std::fmod (pp + 0.5 * 3.14159265358979323846 * fb + shimmer * 6.2831853 * (rnd() - 0.5f), 6.2831853);
            for (int j = b; j <= end; ++j) phase[(size_t) j] = pp + (float) (3.14159265358979323846 * (j - pk));
            // seuraava huippu jatkaa vaiheesta, jonka sen bin sai tässä (pehmeä siirtyminen, kun huippu liikkuu binistä toiseen)
            b = end + 1;
        }
        // huippujen vaiheet talteen bin-kohtaisesti (huippu voi siirtyä naapuribiniin seuraavassa hypyssä)
        for (int j = 0; j < kSpecBins; ++j) peakPh[(size_t) j] = phase[(size_t) j];
        // Vasen kanava reaaliosaan ja oikea imaginaariosaan: yksi käänteismuunnos tuottaa molemmat. Kanavilla on samat
        // vaiheet (mono-yhteensopiva), vain voimakkuudet eroavat.
        for (int b = 0; b < kSpecBins; ++b)
        {
            const bool edge = b == 0 || b == kSpecN / 2;
            const auto x = edge ? std::complex<float> (cur[(size_t) b] * std::cos (phase[(size_t) b]), 0.0f) : std::polar (cur[(size_t) b], phase[(size_t) b]);
            const float sh = bal != nullptr ? std::clamp (bal[b], 0.0f, 1.0f) : 0.5f;
            const std::complex<float> pan (std::sqrt (2.0f * sh), std::sqrt (2.0f * (1.0f - sh)));
            buf[(size_t) b] = x * pan;
            if (! edge) buf[(size_t) (kSpecN - b)] = std::conj (x) * pan;
        }
        fft (buf.data(), kSpecN, true);
        // siirretään ulostuloa hypyn verran, lisätään uusi ikkunoitu kehys (Hann, 75 %: summa 1,5 x Hann^... skaalaus alla)
        std::copy (out.begin() + kSpecHop, out.end(), out.begin()); std::copy (outR.begin() + kSpecHop, outR.end(), outR.begin());
        std::fill (out.end() - kSpecHop, out.end(), 0.0f); std::fill (outR.end() - kSpecHop, outR.end(), 0.0f);
        const float g = 0.185f;   // taso kuten alkuperäinen (mitattu testissä huippulukituilla vaiheilla; Hann 75 %: summa 2)
        for (int i = 0; i < kSpecN; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (6.2831853f * i / kSpecN);
            out[(size_t) i] += buf[(size_t) i].real() * w * g; outR[(size_t) i] += buf[(size_t) i].imag() * w * g;
        }
        outPos = 0;
    }
    bool needHop() const { return outPos >= kSpecHop; }
    void next (double& l, double& r) { l = out[(size_t) outPos]; r = outR[(size_t) outPos]; ++outPos; }
};

// RESYNTH-äänen tila: oskillaattorit
struct ResynthState
{
    std::array<double, kPeaks> ph {}, hz {}, amp {}, tHz {}, tAmp {};
    double sliceLeft = 0.0;
    void reset() { ph.fill (0.0); hz.fill (0.0); amp.fill (0.0); tHz.fill (0.0); tAmp.fill (0.0); sliceLeft = 0.0; }
};
} // namespace tk
