#pragma once
// Parametrien määrittelyt yhdessä paikassa (ei JUCEa): tunniste, nimi, alue, oletus, näyttömuoto, ohje ja asetus
// moottorin Params-rakenteeseen. Plugin rakentaa näistä APVTS-layoutin; testit käyttävät samoja määrittelyjä.
// HUOM: tunnisteita ei saa muuttaa (tallennetut projektit), uudet valinnat aina listojen loppuun.
#include <cmath>
#include <string>
#include <vector>
#include "Engine.h"

namespace tk
{
enum Fmt { fmPct, fmBi, fmHz, fmSec, fmSt, fmCents, fmDb, fmInt, fmChoice, fmBool, fmNote };
using Setter = void (*) (Params&, float);
using Names = std::vector<const char*>;

struct Def
{
    const char* id;
    const char* section;
    const char* name;
    float lo, hi, def;
    float centre;          // arvo säätimen keskellä (0 = lineaarinen)
    Fmt fmt;
    const Names* choices;  // fmChoice
    Setter set;
    const char* help;
    bool offline = false;  // muutos rakentaa samplen uudelleen (FLATTEN), ei äänisäikeen arvo
};

inline int toI (float v) { return (int) std::lround (v); }

inline const Names& modeNames() { static const Names n { "CLASSIC", "STRETCH", "GRAIN", "FREEZE", "RESYNTH" }; return n; }
inline const Names& interpNames() { static const Names n { "NORMAL", "HQ", "VINTAGE" }; return n; }
inline const Names& loopNames() { static const Names n { "OFF", "FORWARD", "PING-PONG" }; return n; }
inline const Names& filterNames()
{
    static const Names n = [] { Names v; for (int i = 0; i < kh::Suodin::tCount; ++i) v.push_back (kh::Suodin::name (i)); return v; }();
    return n;
}
inline const Names& waveNames() { static const Names n { "SINE", "TRI", "SAW", "SQUARE" }; return n; }
inline const Names& offOnNames() { static const Names n { "OFF", "ON" }; return n; }

inline const std::vector<Def>& defs()
{
    static const std::vector<Def> d = {
        // --- SAMPLE
        { "mode", "SAMPLE", "MODE", 0, emCount - 1, 0, 0, fmChoice, &modeNames(), [] (Params& p, float v) { p.mode = toI (v); },
          "Soittotapa. CLASSIC = tavallinen uudelleensamplaus (sävel ja nopeus yhdessä). STRETCH = sävel ja aika erikseen (formantit säilyvät). GRAIN = rakeiden pilvi. FREEZE ja RESYNTH: spektrin jäädytys ja oskillaattoripankki." },
        { "interp", "SAMPLE", "QUALITY", 0, inCount - 1, 1, 0, fmChoice, &interpNames(), [] (Params& p, float v) { p.interp = toI (v); },
          "Interpolointi. HQ = ikkunoitu sinc (ei laskostumista ylös viritettäessä), NORMAL = Hermite, VINTAGE = ei interpolointia (SP-1200 / Amiga -aliasointi tarkoituksella)." },
        { "tune", "SAMPLE", "TUNE", -48, 48, 0, 0, fmSt, nullptr, [] (Params& p, float v) { p.tune = v; }, "Viritys puolisävelinä." },
        { "fine", "SAMPLE", "FINE", -100, 100, 0, 0, fmCents, nullptr, [] (Params& p, float v) { p.fine = v; }, "Hienoviritys sentteinä." },
        { "autoRoot", "SAMPLE", "AUTO ROOT", 0, 1, 1, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.autoRoot = v > 0.5f; },
          "ON = samplen perussävel tunnistetaan (YIN), ja kosketin soittaa oikeaa säveltä. OFF = ROOT-nuotti soittaa samplen alkuperäisellä korkeudella." },
        { "root", "SAMPLE", "ROOT", 0, 127, 60, 0, fmNote, nullptr, [] (Params& p, float v) { p.root = toI (v); }, "Nuotti, joka soittaa samplen alkuperäisellä korkeudella (kun AUTO ROOT on OFF)." },
        { "keytrack", "SAMPLE", "KEYTRACK", 0, 1, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.keytrack = v; },
          "Koskettimen vaikutus sävelkorkeuteen: 100 % = kromaattinen, 0 % = sama sävel joka koskettimella." },
        { "start", "SAMPLE", "START", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.start = v; }, "Soiton alkukohta samplessa. Voi myös vetää aaltomuodosta." },
        { "end", "SAMPLE", "END", 0, 1, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.end = v; }, "Soiton loppukohta samplessa." },
        { "reverse", "SAMPLE", "REVERSE", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.reverse = v > 0.5f; }, "Takaperin soitto (END -> START)." },
        // --- LOOP
        { "loopMode", "LOOP", "LOOP", 0, lpCount - 1, 0, 0, fmChoice, &loopNames(), [] (Params& p, float v) { p.loopMode = toI (v); },
          "Looppi: FORWARD = loopin alusta uudelleen (XFADE pehmentää sauman), PING-PONG = edestakaisin (ei saumaa)." },
        { "loopStart", "LOOP", "LOOP START", 0, 1, 0.25f, 0, fmPct, nullptr, [] (Params& p, float v) { p.loopStart = v; }, "Loopin alku. AUTO LOOP hakee lähimmän saumattoman kohdan." },
        { "loopEnd", "LOOP", "LOOP END", 0, 1, 0.75f, 0, fmPct, nullptr, [] (Params& p, float v) { p.loopEnd = v; }, "Loopin loppu." },
        { "xfade", "LOOP", "XFADE", 0, 0.5f, 0.1f, 0, fmPct, nullptr, [] (Params& p, float v) { p.xfade = v; },
          "Ristihäivytys loopin saumassa (osuus loopin pituudesta). AUTO LOOPin jälkeen pienikin riittää; ilman sitä 20-40 % tasoittaa vaihtelevan äänen." },
        // --- FLATTEN (rakentaa samplen uudelleen)
        { "flatOn", "FLATTEN", "FLATTEN", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params&, float) {},
          "Verhon poisto: samplen oma voimakkuusverho tasoitetaan, jolloin ENV 1 (ja muut verhot) muotoilevat äänen alusta asti. Valinnainen (oletus OFF). Tehdään latausvaiheessa koko samplelle.", true },
        { "flatAmt", "FLATTEN", "AMOUNT", 0, 1, 1, 0, fmPct, nullptr, [] (Params&, float) {}, "Kuinka paljon verhoa tasoitetaan (100 % = täysin tasainen).", true },
        { "flatAtk", "FLATTEN", "KEEP ATTACK", 0, 500, 0, 80, fmSec, nullptr, [] (Params&, float) {},
          "Alku säilyy ennallaan näin monta millisekuntia (esim. jousen raapaisu, kitaran näppäys), sitten tasoitus alkaa 20 ms:n liukumalla.", true },
        // --- ENGINE (moottorikohtaiset; näkyvät valitun moottorin mukaan)
        { "scan", "ENGINE", "SCAN", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.scan = v; },
          "Lukukohdan siirto samplessa (osuus pituudesta). Lisätään soittokohtaan: moduloitava kuin wavetable. STRETCH, GRAIN, FREEZE, RESYNTH." },
        { "speed", "ENGINE", "SPEED", -2, 2, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.speed = v; },
          "Ajan kulku samplessa sävelestä riippumatta: 100 % = alkuperäinen nopeus, 50 % = kaksi kertaa pidempi, 0 % = paikallaan (jäädytetty kohta), negatiivinen = takaperin." },
        { "formant", "ENGINE", "FORMANT", -24, 24, 0, 0, fmSt, nullptr, [] (Params& p, float v) { p.formant = v; },
          "STRETCH: äänen värin (formanttien) siirto sävelestä erikseen. 0 = luonnollinen (vokaali ei muutu pikkuoravaksi), + = pienempi kaikukoppa, − = suurempi. Toimii sävelkorkeisella samplella." },
        { "blur", "ENGINE", "BLUR", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.blur = v; },
          "FREEZE: spektri muuttuu hitaasti, kun lukukohta liikkuu (sumea, unenomainen). RESYNTH: osasävelten voimakkuuden pehmennys." },
        { "shimmer", "ENGINE", "SHIMMER", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.shimmer = v; },
          "FREEZE: osasävelten vaiheisiin satunnaisuutta: 0 = tasainen, puhdas jäätynyt sävy, isompi = huojuva, kuoromainen, kohisevampi." },
        { "rsPartials", "ENGINE", "PARTIALS", 1, 64, 24, 0, fmInt, nullptr, [] (Params& p, float v) { p.rsPartials = toI (v); },
          "RESYNTH: oskillaattorien määrä = voimakkaimmat osasävelet (Panharmoniumissa 1-33). Pieni määrä = urkumainen, lasinen; suuri = lähempänä alkuperäistä." },
        { "rsWave", "ENGINE", "WAVE", 0, 3, 0, 0, fmChoice, &waveNames(), [] (Params& p, float v) { p.rsWave = toI (v); },
          "RESYNTH: oskillaattorien aallonmuoto. SINE = puhdas uudelleensynteesi, TRI / SAW / SQUARE = karkea, syntikkamainen spektri." },
        { "rsGlide", "ENGINE", "GLIDE", 0, 2, 0.05f, 0.2f, fmSec, nullptr, [] (Params& p, float v) { p.rsGlide = v; },
          "RESYNTH: osasävelten liuku uuteen taajuuteen, kun spektri vaihtuu (moniääninen glide)." },
        { "rsStretch", "ENGINE", "STRETCH", -1, 1, 0, 0, fmBi, nullptr, [] (Params& p, float v) { p.rsStretch = v; },
          "RESYNTH: osasävelten välien venytys perussävelestä: 0 = harmoninen, + = kellomainen, − = puristettu." },
        { "rsSlice", "ENGINE", "SLICE", 0, 2, 0, 0.25f, fmSec, nullptr, [] (Params& p, float v) { p.rsSlice = v; },
          "RESYNTH: analyysi päivitetään vain näin usein (0 = jatkuvasti). Pitkä slice ja liikkuva lukukohta = rytmisiä sointujen vaihdoksia." },
        { "grSize", "ENGINE", "SIZE", 0.003f, 1.0f, 0.08f, 0.08f, fmSec, nullptr, [] (Params& p, float v) { p.grSize = v; }, "Rakeen pituus." },
        { "grDensity", "ENGINE", "DENSITY", 0.5f, 200, 30, 20, fmInt, nullptr, [] (Params& p, float v) { p.grDensity = v; }, "Rakeita sekunnissa (äänissä erikseen)." },
        { "grSpray", "ENGINE", "SPRAY", 0, 2, 0.02f, 0.2f, fmSec, nullptr, [] (Params& p, float v) { p.grSpray = v; }, "Rakeiden paikan hajonta lukukohdan ympärillä." },
        { "grPitchRnd", "ENGINE", "PITCH RND", 0, 1200, 0, 100, fmCents, nullptr, [] (Params& p, float v) { p.grPitchRnd = v; }, "Rakeiden sävelen satunnaisuus (sentteinä, 1200 = oktaavi)." },
        { "grPanRnd", "ENGINE", "PAN RND", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.grPanRnd = v; }, "Rakeiden panoroinnin satunnaisuus (stereoleveys)." },
        { "grReverse", "ENGINE", "REVERSE", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.grReverse = v; }, "Takaperin soivien rakeiden osuus." },
        // --- FILTER
        { "ftype", "FILTER", "TYPE", 0, kh::Suodin::tCount - 1, 1, 0, fmChoice, &filterNames(), [] (Params& p, float v) { p.filterType = toI (v); },
          "Suodintyyppi kirjastosta: kaikki samat kuin Juniperissa ja MRG LPF/a." },
        { "cutoff", "FILTER", "CUTOFF", 20, 20000, 18000, 1000, fmHz, nullptr, [] (Params& p, float v) { p.cutoff = v; }, "Rajataajuus." },
        { "reso", "FILTER", "RESO", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.reso = v; }, "Resonanssi." },
        { "drive", "FILTER", "DRIVE", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.drive = v; }, "Suotimen yliohjaus." },
        { "luonne", "FILTER", "CHARACTER", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.luonne = v; },
          "Luonne: SEM = LP-lovi-HP, Z-plane = morph, Villapaita = acid, Avaruusradio = mutina. Muilla tyypeillä ei vaikutusta." },
        { "fkey", "FILTER", "KEY", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.fkey = v; }, "Rajataajuus seuraa kosketinta (100 % = kromaattisesti, C4 keskellä)." },
        { "fenv", "FILTER", "ENV 2", -1, 1, 0, 0, fmBi, nullptr, [] (Params& p, float v) { p.fenv = v; }, "ENV 2:n vaikutus rajataajuuteen (±10 oktaavia)." },
        { "fvel", "FILTER", "VELOCITY", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.fvel = v; }, "Velocityn vaikutus rajataajuuteen." },
        // --- ENV 1 (VCA) ja ENV 2 (suodin)
        { "a1", "ENV 1 (AMP)", "ATTACK", 0.0005f, 10, 0.002f, 0.3f, fmSec, nullptr, [] (Params& p, float v) { p.env1.a = v; }, "VCA:n attack." },
        { "d1", "ENV 1 (AMP)", "DECAY", 0.005f, 20, 0.3f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env1.d = v; }, "VCA:n decay." },
        { "s1", "ENV 1 (AMP)", "SUSTAIN", 0, 1, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.env1.s = v; }, "VCA:n sustain." },
        { "r1", "ENV 1 (AMP)", "RELEASE", 0.005f, 20, 0.25f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env1.r = v; }, "VCA:n release." },
        { "a2", "ENV 2 (FILTER)", "ATTACK", 0.0005f, 10, 0.005f, 0.3f, fmSec, nullptr, [] (Params& p, float v) { p.env2.a = v; }, "Suodinverhon attack." },
        { "d2", "ENV 2 (FILTER)", "DECAY", 0.005f, 20, 0.4f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env2.d = v; }, "Suodinverhon decay." },
        { "s2", "ENV 2 (FILTER)", "SUSTAIN", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.env2.s = v; }, "Suodinverhon sustain." },
        { "r2", "ENV 2 (FILTER)", "RELEASE", 0.005f, 20, 0.3f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env2.r = v; }, "Suodinverhon release." },
        // --- OUTPUT
        { "level", "OUTPUT", "LEVEL", -48, 12, 0, 0, fmDb, nullptr, [] (Params& p, float v) { p.level = v; }, "Äänenvoimakkuus." },
        { "pan", "OUTPUT", "PAN", -1, 1, 0, 0, fmBi, nullptr, [] (Params& p, float v) { p.pan = v; }, "Panorointi." },
        { "velAmp", "OUTPUT", "VELOCITY", 0, 1, 0.7f, 0, fmPct, nullptr, [] (Params& p, float v) { p.velAmp = v; }, "Velocityn vaikutus voimakkuuteen." },
        { "poly", "OUTPUT", "VOICES", 1, 16, 16, 0, fmInt, nullptr, [] (Params& p, float v) { p.polyphony = toI (v); }, "Äänien enimmäismäärä (1 = mono)." },
    };
    return d;
}
inline int defIndex (const std::string& id) { const auto& d = defs(); for (size_t i = 0; i < d.size(); ++i) if (id == d[i].id) return (int) i; return -1; }
} // namespace tk
