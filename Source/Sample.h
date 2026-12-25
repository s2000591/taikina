#pragma once
// Taikina: samplen data ja latausvaiheen käsittely (ei JUCEa, C++17).
//
// Sample on muuttumaton, kun se on julkaistu äänisäikeelle: kaikki raskas (verhon poisto, analyysi, loopin haku)
// tehdään viestisäikeessä tai taustasäikeessä uuteen Sample-olioon, joka vaihdetaan osoittimella.
//
//   alkuperäinen (orig)  ->  FLATTEN (valinnainen)  ->  soitettava (ch)
//
// FLATTEN poistaa samplen oman voimakkuusverhon: RMS-verho (ikkuna vähintään 4 perusjaksoa, vähintään 20 ms),
// pehmennetään molempiin suuntiin, signaali jaetaan sillä. AMOUNT 0..1 (gain^amount), KEEP ATTACK säilyttää alun
// (ms, 20 ms:n liukuma), vahvistus enintään +30 dB (hiljaisuutta ei nosteta kohinaksi; alle -60 dB:n kohdat
// eivät nouse). Lopuksi RMS palautetaan alkuperäiseksi, joten taso ei hyppää kytkettäessä.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "Sampler.h"   // kirjasto: ksamp::analyze (sävelkorkeus)
#include "Spectrum.h"

namespace tk
{
constexpr double kPi = 3.14159265358979323846;

struct Sample
{
    std::vector<float> ch[2];      // soitettava (FLATTEN tehty, jos päällä); mono: ch[1] = ch[0]
    int length = 0, channels = 1;
    double rate = 48000.0;
    double rootHz = 0.0;           // tunnistettu perussävel (0 = ei sävelkorkeutta)
    float rootNote = 60.0f;        // tunnistettu nuotti (desimaalina, sentit mukana)
    float peak = 0.0f;
    std::string name;
    // aaltomuodon kuva (käyttöliittymä): huiput 1024 palassa
    std::vector<float> overview;
    // STRETCH: perusjaksojen merkit (näytteinä, murto-osan tarkkuudella, nousevat), vain sävelkorkeiselle samplelle
    std::vector<double> marks;
    double voiced = 0.0;           // osuus energiasta, jossa peräkkäiset jaksot ovat samanlaisia (0..1): alle 0,6 = ei yksiääninen (rummut, soinnut)
    bool melodic() const { return ! marks.empty() && voiced >= 0.6; }
    // iskut (STRETCHin KEEP HITS, SLICE HITS): alkukohdat nousevassa järjestyksessä ja voimakkuudet 0..1
    std::vector<int> onsets; std::vector<float> onsetStr;
    // FREEZE / RESYNTH / MORPH: spektrianalyysi (koko sample; pitkässä samplessa harvempi hyppy)
    std::shared_ptr<Spectral> spec;
    // lähin merkki kohtaan pos (indeksi marks-taulukkoon)
    int markNear (double pos) const
    {
        if (marks.empty()) return -1;
        auto it = std::lower_bound (marks.begin(), marks.end(), pos);
        int i = (int) (it - marks.begin());
        if (i >= (int) marks.size()) i = (int) marks.size() - 1;
        if (i > 0 && std::abs (marks[(size_t) i - 1] - pos) < std::abs (marks[(size_t) i] - pos)) --i;
        return i;
    }
    double periodAt (int i) const
    {
        if (marks.size() < 2) return rootHz > 0 ? rate / rootHz : 0.0;
        i = std::clamp (i, 0, (int) marks.size() - 2);
        return marks[(size_t) i + 1] - marks[(size_t) i];
    }
    float at (int c, int i) const { return (i < 0 || i >= length) ? 0.0f : ch[c][(size_t) i]; }
};

struct FlattenOpts { bool on = false; double amount = 1.0, keepAttackMs = 0.0; };

// RMS-verho näytteittäin (mono), ikkuna w näytettä, pehmennys molempiin suuntiin
inline std::vector<float> rmsEnvelope (const std::vector<float>& L, const std::vector<float>& R, int n, int w)
{
    std::vector<double> sq ((size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i) { const double m = 0.5 * ((double) L[(size_t) i] + (double) R[(size_t) i]); sq[(size_t) i + 1] = sq[(size_t) i] + m * m; }
    std::vector<float> e ((size_t) n);
    const int h = std::max (1, w / 2);
    for (int i = 0; i < n; ++i)
    {
        const int a = std::max (0, i - h), b = std::min (n, i + h);
        e[(size_t) i] = (float) std::sqrt (std::max (0.0, (sq[(size_t) b] - sq[(size_t) a]) / std::max (1, b - a)));
    }
    // kaksisuuntainen yksinapainen pehmennys (ei vaihesiirtoa)
    const double a = std::exp (-1.0 / std::max (1.0, 0.5 * w));
    double y = e.empty() ? 0.0 : e[0];
    for (int i = 0; i < n; ++i) { y = e[(size_t) i] + a * (y - e[(size_t) i]); e[(size_t) i] = (float) y; }
    for (int i = n - 1; i >= 0; --i) { y = e[(size_t) i] + a * (y - e[(size_t) i]); e[(size_t) i] = (float) y; }
    return e;
}

inline void flatten (std::vector<float>& L, std::vector<float>& R, int n, double rate, double rootHz, const FlattenOpts& o)
{
    if (! o.on || n < 16 || o.amount <= 0.0) return;
    const double period = rootHz > 20.0 ? rate / rootHz : 0.0;
    const int w = (int) std::max (0.02 * rate, 4.0 * period);
    const auto env = rmsEnvelope (L, R, n, w);
    double e0 = 0; for (int i = 0; i < n; ++i) e0 += (double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i];
    const double rms0 = std::sqrt (e0 / (2.0 * n));
    float pk = 0; for (auto v : env) pk = std::max (pk, v);
    if (pk <= 1e-9f) return;
    const double target = pk, floorLv = pk * 0.001;   // -60 dB huipusta: tätä hiljaisempaa ei nosteta
    const double maxG = std::pow (10.0, 30.0 / 20.0);
    const int att = (int) (o.keepAttackMs * 0.001 * rate), ramp = std::max (1, (int) (0.02 * rate));
    for (int i = 0; i < n; ++i)
    {
        const double e = env[(size_t) i];
        double g = e > floorLv ? std::min (maxG, target / e) : std::min (maxG, target / floorLv) * (e / floorLv);   // hiljaisuus hiipuu nollaan
        g = std::pow (std::max (1e-9, g), o.amount);
        if (i < att + ramp && o.keepAttackMs > 0.0)
        {
            const double k = i < att ? 0.0 : (double) (i - att) / ramp;   // alku ennallaan, sitten liukuma
            g = 1.0 + (g - 1.0) * k;
        }
        L[(size_t) i] = (float) (L[(size_t) i] * g); R[(size_t) i] = (float) (R[(size_t) i] * g);
    }
    double e1 = 0; for (int i = 0; i < n; ++i) e1 += (double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i];
    const double rms1 = std::sqrt (e1 / (2.0 * n));
    if (rms1 > 1e-9)
    {
        double k = rms0 / rms1;
        float p = 0; for (int i = 0; i < n; ++i) p = std::max ({ p, std::abs (L[(size_t) i]), std::abs (R[(size_t) i]) });
        if (p * k > 0.99) k = 0.99 / p;   // ei leikkausta
        for (int i = 0; i < n; ++i) { L[(size_t) i] = (float) (L[(size_t) i] * k); R[(size_t) i] = (float) (R[(size_t) i] * k); }
    }
}

// Perusjaksojen merkit (PSOLA): ensimmäinen merkki = itseisarvon huippu ensimmäisen jakson sisällä, seuraava haetaan
// edellisestä jakson päähän (0,8 ... 1,25 x edellinen jakso) parhaalla normalisoidulla korrelaatiolla edellisen jakson
// kanssa. Huippu tarkennetaan näytteiden väliin. Seuraa vibratoa ja liukuja (jakso rajataan 0,5 ... 2 x perusjakso). Hiljaisissa kohdissa merkit jatkuvat
// tasavälein (ei hyppyjä).
inline std::vector<double> pitchMarks (const std::vector<float>& L, const std::vector<float>& R, int n, double rate, double rootHz, double* voiced = nullptr)
{
    double eAll = 1e-12, eGood = 0.0;
    std::vector<double> m;
    if (rootHz < 25.0 || n < 64 || n > (int) (660.0 * rate)) return m;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = 0.5f * (L[(size_t) i] + R[(size_t) i]);
    const double P0 = rate / rootHz;
    int t = 0; { float best = -1; for (int i = 0; i < (int) P0 && i < n; ++i) if (std::abs (x[(size_t) i]) > best) { best = std::abs (x[(size_t) i]); t = i; } }
    double P = P0, T = t;   // T = tarkka merkki, t = sen lähin näyte. Kokonaisluvut veisivät 880 Hz:n sävelestä jopa 35 senttiä.
    m.reserve ((size_t) (n / P0) + 16);
    while (t < n)
    {
        m.push_back (T);
        const int w = (int) std::lround (P);
        const int lo = t + (int) (0.8 * P), hi = t + (int) (1.25 * P);
        if (hi + w >= n) break;
        double xx = 0; for (int k = 0; k < w; ++k) xx += (double) x[(size_t) (t + k)] * x[(size_t) (t + k)];
        int bestC = t + w; double bestS = -2.0, prevS = -2.0, before = -2.0, after = -2.0; bool wantAfter = false;
        if (xx > 1e-9)
            for (int c = lo; c <= hi; ++c)
            {
                double xy = 0, yy = 0;
                for (int k = 0; k < w; ++k) { const double a = x[(size_t) (t + k)], b = x[(size_t) (c + k)]; xy += a * b; yy += b * b; }
                const double sc = yy > 1e-12 ? xy / std::sqrt (xx * yy) : -1.0;
                if (wantAfter) { after = sc; wantAfter = false; }
                if (sc > bestS) { bestS = sc; bestC = c; before = prevS; after = -2.0; wantAfter = true; }
                prevS = sc;
            }
        eAll += xx; if (bestS > 0.85) eGood += xx;
        double fine = 0.0;   // korrelaatiohuipun parabolinen tarkennus
        if (before > -1.5 && after > -1.5) { const double den = before - 2.0 * bestS + after; if (den < -1e-12) fine = std::clamp (0.5 * (before - after) / den, -0.5, 0.5); }
        const double np = std::clamp (bestC - t + fine, 0.5 * P0, 2.0 * P0);
        if (bestS > 0.5) P = np;   // epäselvä kohta: jakso ennallaan
        T += P;
        t = (int) std::lround (T);
    }
    if (voiced != nullptr) *voiced = eGood / eAll;
    return m;
}

// Iskujen haku: kahden kaistan (alle 200 Hz ja esikorostettu yläpää) energian nousu desibeleinä edellisen 30 ms:n
// keskiarvoon nähden, paikalliset huiput, vähintään 50 ms:n väli. Alkukohta tarkennetaan näytteen tarkkuudella ja
// siirretään 1 ms aikaisemmaksi (soiton 2 ms:n reunahäivytys ei syö iskua).
inline void findOnsets (Sample& s)
{
    s.onsets.clear(); s.onsetStr.clear();
    const int H = std::max (32, (int) (0.005 * s.rate)), n = s.length, F = n / H;
    if (F < 4) return;
    std::vector<double> lo ((size_t) F), hi ((size_t) F), all ((size_t) F);
    const double k = 1.0 - std::exp (-6.283185 * 200.0 / s.rate);
    double y = 0, x1 = 0, top = 0;
    for (int f = 0; f < F; ++f)
    {
        double a = 0, b = 0, c = 0;
        for (int i = f * H; i < (f + 1) * H; ++i)
        {
            const double x = 0.5 * ((double) s.ch[0][(size_t) i] + s.ch[1][(size_t) i]);
            y += (x - y) * k; const double h = x - 0.95 * x1; x1 = x;
            a += y * y; b += h * h; c += x * x;
        }
        lo[(size_t) f] = a / H; hi[(size_t) f] = b / H; all[(size_t) f] = c / H; top = std::max (top, c / H);
    }
    if (top < 1e-9) return;
    const double fl = top * 1e-4;   // -40 dB: tätä hiljaisempia nousuja ei lasketa
    std::vector<double> d ((size_t) F, 0.0);
    for (int f = 0; f < F; ++f)
    {
        double pl = 0, ph = 0; for (int j = 1; j <= 6; ++j) if (f - j >= 0) { pl += lo[(size_t) (f - j)] / 6; ph += hi[(size_t) (f - j)] / 6; }
        const double rl = 10.0 * std::log10 ((lo[(size_t) f] + fl) / (pl + fl)), rh = 10.0 * std::log10 ((hi[(size_t) f] + 0.1 * fl) / (ph + 0.1 * fl));
        d[(size_t) f] = std::max (0.0, std::max (rl, rh));
    }
    int last = -1000000;
    for (int f = 0; f < F; ++f)
    {
        const double v = d[(size_t) f];
        if (v < 3.0 || (f > 0 && d[(size_t) f - 1] > v) || (f + 1 < F && d[(size_t) f + 1] >= v)) continue;
        // tarkennus: ensimmäinen näyte, joka ylittää neljänneksen tämän ja seuraavan kehyksen huipusta
        const int a = std::max (0, (f - 1) * H), b = std::min (n, (f + 2) * H);
        float before = 0, pk = 0;
        for (int i = std::max (0, a - H); i < a; ++i) before = std::max (before, std::abs (s.ch[0][(size_t) i] + s.ch[1][(size_t) i]));
        for (int i = a; i < b; ++i) pk = std::max (pk, std::abs (s.ch[0][(size_t) i] + s.ch[1][(size_t) i]));
        const float th = std::max (0.25f * pk, std::min (1.1f * before, 0.9f * pk));
        int at = a; while (at < b && std::abs (s.ch[0][(size_t) at] + s.ch[1][(size_t) at]) < th) ++at;
        at = std::max (0, at - (int) (0.001 * s.rate));
        const float str = (float) std::clamp ((v - 3.0) / 21.0, 0.0, 1.0);
        if (at - last < (int) (0.05 * s.rate))
        {
            if (! s.onsets.empty() && str > s.onsetStr.back()) s.onsetStr.back() = str;
            continue;
        }
        s.onsets.push_back (at); s.onsetStr.push_back (str); last = at;
    }
}

// Rakentaa soitettavan samplen alkuperäisestä (kanavat, näytetaajuus): analyysi, FLATTEN, yleiskuva.
// rootHzHint > 0: käytetään (analyysi tehty jo aiemmin), muuten analysoidaan.
inline std::shared_ptr<Sample> build (const std::vector<float>& inL, const std::vector<float>& inR, int channels, double rate,
                                      const std::string& name, const FlattenOpts& fo, double rootHzHint = -1.0)
{
    auto s = std::make_shared<Sample>();
    s->length = (int) inL.size(); s->channels = channels; s->rate = rate; s->name = name;
    s->ch[0] = inL; s->ch[1] = channels > 1 ? inR : inL;
    if (rootHzHint >= 0.0) s->rootHz = rootHzHint;
    else
    {
        ksamp::SampleData a; a.channels = channels; a.length = s->length; a.rate = rate;
        a.ch[0] = inL; if (channels > 1) a.ch[1] = inR;
        ksamp::analyze (a);
        s->rootHz = a.rootHz;
    }
    s->rootNote = s->rootHz > 20.0 ? (float) (69.0 + 12.0 * std::log2 (s->rootHz / 440.0)) : 60.0f;
    flatten (s->ch[0], s->ch[1], s->length, rate, s->rootHz, fo);
    float pk = 0; for (int c = 0; c < 2; ++c) for (auto v : s->ch[c]) pk = std::max (pk, std::abs (v));
    s->peak = pk;
    s->marks = pitchMarks (s->ch[0], s->ch[1], s->length, rate, s->rootHz, &s->voiced);
    findOnsets (*s);
    s->spec = analyzeSpectrum (s->ch[0], s->ch[1], s->length, rate, channels > 1);
    s->overview.assign (1024, 0.0f);
    for (int i = 0; i < s->length; ++i)
    {
        auto& o = s->overview[(size_t) ((int64_t) i * 1024 / std::max (1, s->length))];
        o = std::max ({ o, std::abs (s->ch[0][(size_t) i]), std::abs (s->ch[1][(size_t) i]) });
    }
    return s;
}

// ---------------------------------------------------------------------------
// AUTO LOOP: annetuista kohdista (näytteinä) haetaan lähimmät, joissa aaltomuoto jatkuu samassa vaiheessa.
// Pisteytys: normalisoitu ristikorrelaatio loppukohdan edeltävän ikkunan ja alkukohdan edeltävän ikkunan välillä
// (sama kuin "mitä soi juuri ennen hyppyä" vs. "mitä soisi samassa kohdassa alun edessä"), sekä tasojen ero.
// Sävelkorkeiselle samplelle pituus pyöristetään kokonaisiin perusjaksoihin ennen tarkennusta.
struct LoopPoints { int start = 0, end = 0; double score = 0.0; };

inline LoopPoints findLoop (const Sample& s, int start, int end)
{
    LoopPoints r { start, end, 0.0 };
    const int n = s.length;
    if (n < 256 || end - start < 64) return r;
    auto mono = [&] (int i) { return (i < 0 || i >= n) ? 0.0 : 0.5 * ((double) s.ch[0][(size_t) i] + (double) s.ch[1][(size_t) i]); };
    const double period = s.rootHz > 20.0 ? s.rate / s.rootHz : 0.0;
    const int w = std::clamp ((int) (period > 0 ? 3.0 * period : 0.01 * s.rate), 64, 4096);
    // pituus kokonaisiin jaksoihin
    if (period > 0.0)
    {
        const double k = std::max (1.0, std::round ((end - start) / period));
        end = std::min (n - 1, start + (int) std::lround (k * period));
    }
    auto score = [&] (int a, int b)
    {
        double xy = 0, xx = 0, yy = 0;
        for (int i = 1; i <= w; ++i) { const double x = mono (b - i), y = mono (a - i); xy += x * y; xx += x * x; yy += y * y; }
        if (xx < 1e-12 || yy < 1e-12) return -1.0;
        const double corr = xy / std::sqrt (xx * yy);
        const double lv = std::abs (10.0 * std::log10 (xx / yy));   // tasoero dB
        return corr - 0.02 * lv;
    };
    const int rad = std::clamp ((int) (period > 0 ? 2.0 * period : 0.005 * s.rate), 32, 2048);
    double best = -1e9; int bs = start, be = end;
    auto tryAt = [&] (int a, int b) { if (a < w || b >= n || b - a < 64) return; const double sc = score (a, b); if (sc > best) { best = sc; bs = a; be = b; } };
    // 1) loppukohta (alku kiinni), 2) alkukohta (loppu kiinni), 3) molemmat tarkasti
    for (int de = -rad; de <= rad; de += 2) tryAt (start, end + de);
    { const int b = be; for (int ds = -rad / 2; ds <= rad / 2; ds += 2) tryAt (start + ds, b); }
    { const int a0 = bs, b0 = be; for (int ds = -3; ds <= 3; ++ds) for (int de = -3; de <= 3; ++de) tryAt (a0 + ds, b0 + de); }
    r.start = bs; r.end = be; r.score = best;
    return r;
}
} // namespace tk
