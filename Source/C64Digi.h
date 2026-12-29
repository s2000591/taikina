#pragma once
// C64-tyylinen "digi": sample toistetaan SIDin äänenvoimakkuusrekisterin ($D418) tapaan (ei JUCEa, ei riippuvuuksia).
//
// Oma malli, ei emulaattorikoodia (reSIDfp on GPL, joten sitä ei käytetä täällä). Mitä mallinnetaan:
//   - NÄYTTEET kirjoitetaan harvakseltaan (2-22 kHz) ja arvo pysyy seuraavaan kirjoitukseen: porrasaalto ja sen
//     peilikuvat. Porras integroidaan tarkasti ulostulonäytteen yli, joten kirjoitushetki voi olla näytteiden välissä.
//   - BITIT: 4 bittiä = 16 tasoa (1-8 valittavissa).
//   - 6581: R-2R-tikkaat, joissa vastussuhde on noin 2,2 ja päätevastus puuttuu -> tasot eivät ole tasavälein.
//     8580: oikeat, tasaväliset tikkaat mutta heikompi signaali eli enemmän kohinaa.
//   - PWM: vaihtoehtoinen digi-tekniikka: jokainen näyte on yksi pulssi, jonka leveys on näytteen arvo. Kirjoitustahti
//     kuuluu vinkunana (vaimennettu 12 %:iin, muuten se peittäisi samplen).
//   - DELTA: 1 bitti näytettä kohden: jokainen kirjoitus siirtää tasoa askeleen ylös tai alas. BITS määrää askeleen (pieni
//     askel ei ehdi mukaan nopeisiin ääniin: pehmeä, suriseva).
//   - BADLINES: videopiiri pysäyttää prosessorin joka 8. juovalla (PAL: 63 kelloa / juova, 312 juovaa, 43 kelloa), ja
//     sille osuva kirjoitus myöhästyy. 50 % = noin oikea määrä, 100 % = liioiteltu (kuin ruutu täynnä spritejä).
//   - Lähtö: 16 Hz ylipäästö ja 16 kHz alipäästö.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace c64
{
enum Chip { ch6581 = 0, ch8580, chPwm, chClean, chDelta, chCount, chPaula = 16 };   // chPaula: Amiga.h, ei CHIP-listassa

struct DigiParams { double rate = 8000.0; int bits = 4, chip = ch6581; bool keyClock = true; double crunch = 0.0, bad = 0.5, hiss = 0.1; };

// n-bittisen R-2R-tikkaan lähtö (0..1), leg = pystyvastus / vaakavastus, terminated = päätevastus paikallaan
inline double ladder (int code, int bits, double leg, bool terminated)
{
    double v = 0.0, r = terminated ? leg : 1e12;   // Thevenin-lähde vähiten merkitsevästä bitistä ylöspäin
    for (int b = 0; b < bits; ++b)
    {
        const double vb = (code >> b) & 1 ? 1.0 : 0.0;
        v = (v * leg + vb * r) / (r + leg);
        r = r * leg / (r + leg);
        if (b + 1 < bits) r += 1.0;
    }
    return v;
}

// tasot -1..1 kaikille bittimäärille ja piireille
struct Levels
{
    std::array<std::array<std::array<float, 256>, 9>, 2> t {};
    Levels()
    {
        for (int c = 0; c < 2; ++c)
            for (int b = 1; b <= 8; ++b)
            {
                const int n = 1 << b; const double leg = c == 0 ? 2.2 : 2.0; const bool term = c != 0;
                const double top = ladder (n - 1, b, leg, term);
                for (int k = 0; k < n; ++k) t[(size_t) c][(size_t) b][(size_t) k] = (float) (2.0 * ladder (k, b, leg, term) / top - 1.0);
            }
    }
    static const Levels& get() { static const Levels l; return l; }
};

class Digi
{
public:
    void reset (uint32_t seed)
    {
        next = 0.0; pendT = -1.0; cycles = 0.0; rs = seed | 1u; started = false;
        for (int c = 0; c < 2; ++c) { held[c] = pend[c] = 0.0; hp[c] = lp[c] = dl[c] = 0.0; }
    }
    double volume() const { return 0.25 * (held[0] + held[1]) + 0.5; }   // rekisterin arvo nyt 0..1: sama rekisteri säätää myös SIDin äänien voimakkuutta
    // Yksi ulostulonäyte. ratio = sävelsuhde, read (t, step, l, r) = lähteen arvo (-1..1, normalisoitu) hetkellä
    // t (0..1 tämän näytteen sisällä), step = lähteen näytteitä kirjoitusten välillä / ratio-yksikössä (suodatusta varten).
    template <class Read> void tick (const DigiParams& p, double ratio, double fs, Read&& read, double& l, double& r)
    {
        const double wr = std::clamp (p.keyClock ? p.rate * ratio : p.rate, 50.0, 12.0 * fs);
        const double per = fs / wr;             // kirjoitusväli ulostulonäytteinä
        const double cyc = 985248.0 / fs;       // PAL-kelloja / ulostulonäyte
        const bool pwm = p.chip == chPwm;
        double acc[2] { 0.0, 0.0 }, t = 0.0;
        while (t < 1.0)
        {
            // seuraava tapahtuma: uusi näyte, myöhästynyt kirjoitus tai pulssin lasku
            double e = std::min (1.0, next);
            int what = next < 1.0 ? 1 : 0;
            if (pendT >= 0.0 && pendT <= e && pendT < 1.0) { e = pendT; what = 2; }
            e = std::max (e, t);
            integrate (acc, t, e, pwm);
            t = e;
            if (what == 0) break;
            if (what == 1)
            {
                double a = 0.0, b = 0.0;
                read (std::min (next, 1.0), per, a, b);
                if (p.chip == chDelta)
                {
                    const double st = std::pow (2.0, -0.5 * std::clamp (p.bits, 1, 8));
                    pend[0] = dl[0] = std::clamp (dl[0] + (a >= dl[0] ? st : -st), -1.0, 1.0); pend[1] = dl[1] = std::clamp (dl[1] + (b >= dl[1] ? st : -st), -1.0, 1.0);
                }
                else { pend[0] = quant (a, p); pend[1] = quant (b, p); }
                if (pendT < 0.0) pendT = next + delay (cycles + next * cyc, p.bad) / cyc;   // edellinen vielä odottaa: arvo korvautuu
                next += per;
            }
            else
            {
                held[0] = pend[0]; held[1] = pend[1]; start = pendT; width = per; pendT = -1.0; started = true;
            }
        }
        next -= 1.0; start -= 1.0; if (pendT >= 0.0) pendT = std::max (0.0, pendT - 1.0);
        cycles += cyc; if (cycles >= 63.0 * 312.0) cycles -= 63.0 * 312.0;
        const double n = p.hiss * p.hiss * (p.chip == ch8580 ? 0.12 : p.chip == chClean || p.chip == chPaula ? 0.0 : 0.04);
        const double kh = 6.2832 * 16.0 / fs, kl = p.chip == chClean || p.chip == chPaula ? 1.0 : 1.0 - std::exp (-6.2832 * 16000.0 / fs);
        for (int c = 0; c < 2; ++c)
        {
            double x = acc[c] + n * rnd();
            hp[c] += (x - hp[c]) * kh; x -= hp[c];
            lp[c] += (x - lp[c]) * kl; acc[c] = lp[c];
        }
        l = acc[0]; r = acc[1];
    }
    static double delay (double cycle, double amount)   // kelloja; amount 0,5 = 43 kelloa joka 8. juovalla
    {
        if (amount <= 0.0) return 0.0;
        cycle = std::fmod (cycle, 63.0 * 312.0);
        const double q = cycle - 51.0 * 63.0;
        if (q < 0.0 || q >= 200.0 * 63.0) return 0.0;   // reunus: ei varastettuja kelloja
        const double stolen = amount <= 0.5 ? 86.0 * amount : 43.0 + (amount - 0.5) * 300.0;
        const double in = std::fmod (q, 504.0);
        return in < stolen ? stolen - in : 0.0;
    }
    static double quant (double x, const DigiParams& p)
    {
        const int b = std::clamp (p.bits, 1, 8), n = 1 << b;
        x = std::clamp (x, -1.0, 1.0);
        if (p.chip == chPaula) { const double h = n / 2; return std::clamp (std::round (x * h), -h, h - 1.0) / h; }   // etumerkillinen: hiljaisuus on tasan 0
        const int k = std::clamp ((int) std::floor ((x * 0.5 + 0.5) * n), 0, n - 1);
        if (p.chip == chPwm || p.chip == chClean) return 2.0 * (k + 0.5) / n - 1.0;
        const auto& t = Levels::get().t[p.chip == ch6581 ? 0 : 1][(size_t) b];
        return t[(size_t) k] - 0.5 * (t[(size_t) (n / 2)] + t[(size_t) (n / 2 - 1)]);   // lepotaso nollaan: ei tömähdystä alussa
    }

private:
    void integrate (double* acc, double a, double b, bool pwm)
    {
        if (b <= a || ! started) return;
        for (int c = 0; c < 2; ++c)
        {
            double v = held[c] * (b - a);
            if (pwm)
            {
                const double f = start + width * (held[c] * 0.5 + 0.5);   // pulssin lasku
                const double hi = std::clamp (f - a, 0.0, b - a);
                v = 0.88 * v + 0.12 * (hi - (b - a - hi));
            }
            acc[c] += v;
        }
    }
    double rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) * (1.0 / 8388608.0) - 1.0; }
    double next = 0.0, pendT = -1.0, cycles = 0.0, start = 0.0, width = 1.0;
    double held[2] {}, pend[2] {}, hp[2] {}, lp[2] {}, dl[2] {};
    uint32_t rs = 1; bool started = false;
};
} // namespace c64
