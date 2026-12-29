#pragma once
// Parametrien määrittelyt yhdessä paikassa (ei JUCEa): tunniste, nimi, alue, oletus, näyttömuoto, ohje ja asetus
// moottorin Params-rakenteeseen. Plugin rakentaa näistä APVTS-layoutin; testit käyttävät samoja määrittelyjä.
// HUOM: tunnisteita ei saa muuttaa (tallennetut projektit), uudet valinnat aina listojen loppuun.
#include <cmath>
#include <string>
#include <cstdio>
#include <deque>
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

inline const Names& modeNames() { static const Names n { "CLASSIC", "STRETCH", "GRAIN", "FREEZE", "RESYNTH", "C64 DIGI", "CYCLIC", "MORPH", "AMIGA" }; return n; }
inline const Names& amigaNames() { static const Names n { "A500", "A1200" }; return n; }
inline const Names& amStereoNames() { static const Names n { "SAMPLE", "MONO" }; return n; }
inline const Names& morphNames() { static const Names n { "BLEND", "MULTIPLY", "VOCODE" }; return n; }
inline const Names& fitNames() { static const Names n { "OFF", "1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS" }; return n; }
inline const Names& stAlgoNames() { static const Names n { "AUTO", "MELODIC", "POLY" }; return n; }
inline const Names& digiChipNames() { static const Names n { "6581", "8580", "PWM", "CLEAN", "DELTA" }; return n; }
inline const Names& digiClockNames() { static const Names n { "KEY", "FIXED" }; return n; }
inline const Names& sliceNames() { static const Names n { "OFF", "HITS", "GRID" }; return n; }
inline const Names& gridNames() { static const Names n { "2", "4", "8", "16", "32", "64" }; return n; }
inline const Names& slicePlayNames() { static const Names n { "SLICE", "TO END" }; return n; }
inline const Names& interpNames() { static const Names n { "NORMAL", "HQ", "VINTAGE" }; return n; }
inline const Names& loopNames() { static const Names n { "OFF", "FORWARD", "PING-PONG" }; return n; }
inline const Names& filterNames()
{
    static const Names n = [] { Names v; for (int i = 0; i < kh::Suodin::tCount; ++i) v.push_back (kh::Suodin::name (i)); return v; }();
    return n;
}
inline const Names& waveNames() { static const Names n { "SINE", "TRI", "SAW", "SQUARE" }; return n; }
inline const Names& offOnNames() { static const Names n { "OFF", "ON" }; return n; }
inline const Names& envTypeNames() { static const Names n { "ADSR", "BOUNCE", "CHAIN" }; return n; }
inline const Names& lfoTypeNames() { static const Names n { "SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "S&H", "DRIFT", "STEP SEQ", "BOUNCE", "PENDULUM", "LORENZ", "RUNGLER", "3-BODY" }; return n; }
inline const Names& syncNames() { static const Names n { "OFF", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/2 T", "1/4 T", "1/8 T", "1/16 T", "1/4 D", "1/8 D", "1/16 D" }; return n; }
inline const Names& srcNames() { static const Names n { "-", "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "LFO 3", "VELOCITY", "NOTE", "MOD WHEEL", "AFTERTOUCH", "RANDOM", "MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4" }; return n; }
inline const Names& dstNames() { static const Names n { "-", "PITCH", "SCAN", "SPEED", "FORMANT", "START", "CUTOFF", "RESO", "DRIVE", "CHARACTER", "AMP", "PAN",
                                                        "GRAIN SIZE", "DENSITY", "SPRAY", "GRAIN PITCH RND", "BLUR", "SHIMMER", "PARTIALS", "STRETCH",
                                                        "FX 1 A", "FX 1 MIX", "FX 2 A", "FX 2 MIX", "FX 3 A", "FX 3 MIX", "FX 4 A", "FX 4 MIX", "DIGI RATE", "DIGI BITS", "CYCLE", "MORPH", "FEEDBACK" }; return n; }
inline const Names& fxTypeNames() { static const Names n { "OFF", "DRIVE", "CHORUS", "ENSEMBLE", "FLANGER", "DELAY", "TAPE DELAY", "GRAIN DELAY", "ROOM", "HALL", "PLATE",
                                                           "BLOOM", "BLACK HOLE", "SPECTRAL", "COMPRESSOR", "EQ", "FREQ SHIFT", "TRANCEGATE" }; return n; }

// --- generoidut parametrit (verhot 2-3 lisäosat, LFO:t, matriisi, makrot): asettimet templateina (funktio-osoittimet)
template <int K, int F> void setEnv (Params& p, float v)
{
    auto& e = p.env[(size_t) K];
    switch (F) { case 0: e.type = toI (v); break; case 1: e.adsr.a = v; break; case 2: e.adsr.d = v; break; case 3: e.adsr.s = v; break;
                 case 4: e.adsr.r = v; break; case 5: e.x1 = v; break; case 6: e.x2 = v; break; default: e.loop = v > 0.5f; break; }
}
template <int K, int F> void setLfo (Params& p, float v)
{
    auto& l = p.lfo[(size_t) K];
    switch (F) { case 0: l.type = toI (v); break; case 1: l.rate = v; break; case 2: l.sync = toI (v); break; case 3: l.retrig = v > 0.5f; break;
                 case 4: l.fade = v; break; case 5: l.x1 = v; break; case 6: l.x2 = v; break; case 7: l.steps = toI (v); break; default: l.glide = v; break; }
}
template <int K, int F> void setRow (Params& p, float v)
{
    auto& m = p.mat[(size_t) K];
    switch (F) { case 0: m.src = toI (v); break; case 1: m.amt = v; break; case 2: m.dst = toI (v); break; default: m.via = toI (v); break; }
}
template <int K> void setMacro (Params& p, float v) { p.macro[(size_t) K] = v; }
template <int K, int F> void setFx (Params& p, float v)
{
    auto& f = p.fx[(size_t) K];
    switch (F) { case 0: f.type = toI (v); break; case 1: f.a = v; break; case 2: f.b = v; break; case 3: f.c = v; break; default: f.mix = v; break; }
}

inline const char* keepStr (const std::string& x) { static std::deque<std::string> store; store.push_back (x); return store.back().c_str(); }

inline std::string idx1 (int k) { return std::to_string (k + 1); }
template <int K> void addEnv (std::vector<Def>& d)
{
    const std::string n = idx1 (K), sec = "ENV " + n;
    const char* S = keepStr (sec);
    d.push_back ({ keepStr ("e" + n + "type"), S, "TYPE", 0, etCount - 1, 0, 0, fmChoice, &envTypeNames(), &setEnv<K, 0>,
                   "Verhon tyyppi. ADSR = tavallinen (LOOP: attack-decay toistuu kosketinta pidettäessä). BOUNCE = isku ja sen kaiut kuin pomppiva pallo (PING = iskun pituus, GAP = kaikujen väli, FADE = kaiun taso edelliseen nähden, ACCEL = välit lyhenevät / pitenevät, JITTER = ajoituksen hajonta). CHAIN = neljä ketjutettua decayta (TIME, THRESHOLD = milloin seuraava herää, SKEW, TILT; LOOP = kiertää). BOUNCE ja CHAIN vaimenevat päästettäessä RELEASE-ajassa." });
    if (K == 2)
    {
        d.push_back ({ "a3", S, "ATTACK", 0.0005f, 10, 0.01f, 0.3f, fmSec, nullptr, &setEnv<K, 1>, "Attack (BOUNCE: iskun pituus)." });
        d.push_back ({ "d3", S, "DECAY", 0.005f, 20, 0.5f, 1.0f, fmSec, nullptr, &setEnv<K, 2>, "Decay (BOUNCE: kaikujen väli, CHAIN: ensimmäisen vaiheen aika)." });
        d.push_back ({ "s3", S, "SUSTAIN", 0, 1, 0.5f, 0, fmPct, nullptr, &setEnv<K, 3>, "Sustain (BOUNCE: kaiun taso, CHAIN: kynnys)." });
        d.push_back ({ "r3", S, "RELEASE", 0.005f, 20, 0.5f, 1.0f, fmSec, nullptr, &setEnv<K, 4>, "Release." });
    }
    d.push_back ({ keepStr ("e" + n + "x1"), S, "SHAPE 1", 0, 1, 0.5f, 0, fmPct, nullptr, &setEnv<K, 5>, "BOUNCE: ACCEL (kaikuvälit lyhenevät +, pitenevät -). CHAIN: SKEW (myöhemmät vaiheet nopeampia / hitaampia)." });
    d.push_back ({ keepStr ("e" + n + "x2"), S, "SHAPE 2", 0, 1, K == 0 ? 0.0f : 0.5f, 0, fmPct, nullptr, &setEnv<K, 6>, "BOUNCE: JITTER (ajoituksen hajonta). CHAIN: TILT (alku- vai loppupään vaiheet voimakkaammin)." });
    d.push_back ({ keepStr ("e" + n + "loop"), S, "LOOP", 0, 1, 0, 0, fmChoice, &offOnNames(), &setEnv<K, 7>, "Verho toistuu niin kauan kuin kosketin on alhaalla." });
}
template <int K> void addLfo (std::vector<Def>& d)
{
    const std::string n = idx1 (K);
    const char* S = keepStr ("LFO " + n);
    d.push_back ({ keepStr ("l" + n + "type"), S, "TYPE", 0, ltCount - 1, 0, 0, fmChoice, &lfoTypeNames(), &setLfo<K, 0>,
                   "LFO:n tyyppi. Perusaallot, S&H (satunnainen porras), DRIFT (pehmeä vaeltava satunnainen), STEP SEQ (piirrettävä 1-32 askeleen kuvio), BOUNCE (pomppiva pallo joka jakson alussa), kaaos: PENDULUM (kaksoisheiluri), LORENZ, RUNGLER (Benjolinin siirtorekisteri), 3-BODY (kolmen kappaleen ongelma). LFO:t ovat yhteisiä kaikille äänille." });
    d.push_back ({ keepStr ("l" + n + "rate"), S, "RATE", 0.01f, 50, 2, 2, fmHz, nullptr, &setLfo<K, 1>, "Nopeus (STEP SEQ: askelta sekunnissa, kaaos: nopeus). SYNC ohittaa." });
    d.push_back ({ keepStr ("l" + n + "sync"), S, "SYNC", 0, kSyncCount - 1, 0, 0, fmChoice, &syncNames(), &setLfo<K, 2>,
                   "Tahdistus isännän tempoon (jakson / STEP SEQ:ssä askeleen pituus). Soiton aikana vaihe lukitaan isännän positioon (paitsi RETRIG ON)." });
    d.push_back ({ keepStr ("l" + n + "retrig"), S, "RETRIG", 0, 1, 0, 0, fmChoice, &offOnNames(), &setLfo<K, 3>, "ON = LFO alkaa alusta, kun soitetaan nuotti eikä muita koskettimia ole alhaalla." });
    d.push_back ({ keepStr ("l" + n + "fade"), S, "FADE IN", 0, 10, 0, 1, fmSec, nullptr, &setLfo<K, 4>, "Äänikohtainen sisäänhäivytys: LFO:n vaikutus kasvaa nollasta tässä ajassa (vibrato alkaa vähitellen)." });
    d.push_back ({ keepStr ("l" + n + "x1"), S, "SHAPE 1", 0, 1, 0.5f, 0, fmPct, nullptr, &setLfo<K, 5>, "Tyypin mukaan: TRIANGLE symmetria, SQUARE pulssin leveys, S&H liukuma, DRIFT vaellus, BOUNCE kiihdytys, kaaos: kaaoksen määrä." });
    d.push_back ({ keepStr ("l" + n + "x2"), S, "SHAPE 2", 0, 1, 0, 0, fmPct, nullptr, &setLfo<K, 6>, "Tyypin mukaan: perusaalloissa vaihe, BOUNCE vaimennus, PENDULUM / LORENZ lähdön valinta, RUNGLER silmukka, 3-BODY sidos." });
    d.push_back ({ keepStr ("l" + n + "steps"), S, "STEPS", 1, kSteps, 16, 0, fmInt, nullptr, &setLfo<K, 7>, "STEP SEQ: askelten määrä." });
    d.push_back ({ keepStr ("l" + n + "glide"), S, "GLIDE", 0, 1, 0, 0, fmPct, nullptr, &setLfo<K, 8>, "STEP SEQ: liuku askeleesta toiseen (osuus askeleen pituudesta)." });
}
template <int K> void addRow (std::vector<Def>& d)
{
    const std::string n = idx1 (K);
    const char* S = keepStr ("MATRIX " + n);
    d.push_back ({ keepStr ("m" + n + "src"), S, "SOURCE", 0, msCount - 1, 0, 0, fmChoice, &srcNames(), &setRow<K, 0>, "Modulaatiolähde." });
    d.push_back ({ keepStr ("m" + n + "amt"), S, "AMOUNT", -1, 1, 0, 0, fmBi, nullptr, &setRow<K, 1>,
                   "Määrä. 100 %: PITCH ±24 st, SCAN koko sample, SPEED ±200 %, FORMANT ±24 st, START koko sample (nuotin alussa), CUTOFF ±8 oktaavia, AMP ±100 %, PAN koko alue, GRAIN SIZE ja DENSITY ±4 oktaavia, SPRAY 0,5 s, GRAIN PITCH RND 1200 c, PARTIALS ±64." });
    d.push_back ({ keepStr ("m" + n + "dst"), S, "TARGET", 0, mdCount - 1, 0, 0, fmChoice, &dstNames(), &setRow<K, 2>, "Kohde." });
    d.push_back ({ keepStr ("m" + n + "via"), S, "VIA", 0, msCount - 1, 0, 0, fmChoice, &srcNames(), &setRow<K, 3>, "Määrää skaalaava lähde (esim. MOD WHEEL: pyörä säätää LFO:n syvyyttä). - = ei skaalausta." });
}
template <int K> void addFx (std::vector<Def>& d)
{
    const std::string n = idx1 (K);
    const char* S = keepStr ("FX " + n);
    const FxP def = Params().fx[(size_t) K];
    d.push_back ({ keepStr ("fx" + n + "type"), S, "TYPE", 0, fxCount - 1, (float) def.type, 0, fmChoice, &fxTypeNames(), &setFx<K, 0>,
                   "Efekti tähän paikkaan (kirjastosta). Paikat ovat sarjassa 1 -> 4; järjestystä voi vaihtaa nuolilla. Isot kaiut varaavat muistia vasta valittaessa." });
    d.push_back ({ keepStr ("fx" + n + "a"), S, "A", 0, 1, def.a, 0, fmPct, nullptr, &setFx<K, 1>, "Efektin ensimmäinen säädin (nimi tyypin mukaan). Matriisin kohde FX A." });
    d.push_back ({ keepStr ("fx" + n + "b"), S, "B", 0, 1, def.b, 0, fmPct, nullptr, &setFx<K, 2>, "Efektin toinen säädin (nimi tyypin mukaan)." });
    d.push_back ({ keepStr ("fx" + n + "c"), S, "C", 0, 1, def.c, 0, fmPct, nullptr, &setFx<K, 3>, "Efektin kolmas säädin (nimi tyypin mukaan)." });
    d.push_back ({ keepStr ("fx" + n + "mix"), S, "MIX", 0, 1, def.mix, 0, fmPct, nullptr, &setFx<K, 4>, "Kuivan ja märän suhde. Matriisin kohde FX MIX." });
}
template <int K> void addMacro (std::vector<Def>& d)
{
    d.push_back ({ keepStr ("mac" + idx1 (K)), "MACROS", keepStr ("MACRO " + idx1 (K)), 0, 1, 0, 0, fmPct, nullptr, &setMacro<K>,
                   "Makro: matriisin lähde (MACRO 1-4). Automatisoitava; yksi makro voi ohjata montaa kohdetta." });
}

inline const std::vector<Def>& defs()
{
    static const std::vector<Def> all = [] { std::vector<Def> d = {
        // --- SAMPLE
        { "mode", "SAMPLE", "MODE", 0, emCount - 1, 0, 0, fmChoice, &modeNames(), [] (Params& p, float v) { p.mode = toI (v); },
          "Soittotapa. CLASSIC = tavallinen uudelleensamplaus (sävel ja nopeus yhdessä). STRETCH = sävel ja aika erikseen (formantit säilyvät). GRAIN = rakeiden pilvi. FREEZE ja RESYNTH: spektrin jäädytys ja oskillaattoripankki. C64 DIGI = 4-bittinen toisto kuin C64-peleissä. CYCLIC = vanhan samplerin metallinen aikavenytys. MORPH = sulautuu sample B:hen." },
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
        // --- SLICE
        { "sliceMode", "SLICE", "SLICE", 0, slCount - 1, 0, 0, fmChoice, &sliceNames(), [] (Params& p, float v) { p.sliceMode = toI (v); },
          "Sample paloina koskettimilla: HITS = palat alkavat iskuista, GRID = tasavälein. Alin pala on FIRST KEY -koskettimella. Kosketin ei muuta säveltä (TUNE muuttaa kaikkia). Toimii kaikilla moottoreilla." },
        { "sliceSens", "SLICE", "SENS", 0, 1, 0.6f, 0, fmPct, nullptr, [] (Params& p, float v) { p.sliceSens = v; }, "HITS: isompi = heikommatkin iskut saavat oman palan." },
        { "sliceGrid", "SLICE", "GRID", 0, 5, 3, 0, fmChoice, &gridNames(), [] (Params& p, float v) { p.sliceGrid = toI (v); }, "GRID: palojen määrä alueella S - E." },
        { "sliceKey", "SLICE", "FIRST KEY", 0, 96, 36, 0, fmNote, nullptr, [] (Params& p, float v) { p.sliceKey = toI (v); }, "Kosketin, joka soittaa ensimmäisen palan." },
        { "slicePlay", "SLICE", "PLAY", 0, 1, 0, 0, fmChoice, &slicePlayNames(), [] (Params& p, float v) { p.sliceOn = v > 0.5f; }, "SLICE = vain oma pala, TO END = palasta samplen loppuun." },
        { "sliceRnd", "SLICE", "SHUFFLE", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.sliceRnd = v; }, "Todennäköisyys, jolla kosketin soittaakin satunnaisen palan." },
        { "seqOn", "SLICE", "PATTERN", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.seqOn = v > 0.5f; },
          "ON = yksi kosketin soittaa paloja piirretyn kuvion mukaan, isännän tahdissa. FIRST KEY soittaa alkuperäisellä sävelellä, muut koskettimet siirtävät säveltä. Tarvitsee SLICEn (HITS tai GRID)." },
        { "seqRate", "SLICE", "STEP", 1, kSyncCount - 1, 7, 0, fmChoice, &syncNames(), [] (Params& p, float v) { p.seqRate = toI (v); }, "PATTERN: askeleen pituus." },
        { "seqSteps", "SLICE", "STEPS", 1, kSeqSteps, 16, 0, fmInt, nullptr, [] (Params& p, float v) { p.seqSteps = toI (v); }, "PATTERN: askelten määrä." },
        // --- ENGINE (moottorikohtaiset; näkyvät valitun moottorin mukaan)
        { "scan", "ENGINE", "SCAN", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.scan = v; },
          "Lukukohdan siirto samplessa (osuus pituudesta). Lisätään soittokohtaan: moduloitava kuin wavetable. STRETCH, GRAIN, FREEZE, RESYNTH." },
        { "speed", "ENGINE", "SPEED", -2, 2, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.speed = v; },
          "Ajan kulku samplessa sävelestä riippumatta: 100 % = alkuperäinen nopeus, 50 % = kaksi kertaa pidempi, 0 % = paikallaan (jäädytetty kohta), negatiivinen = takaperin." },
        { "fit", "ENGINE", "FIT", 0, 7, 0, 0, fmChoice, &fitNames(), [] (Params& p, float v) { p.fit = toI (v); },
          "Alue S - E kestää tasan valitun ajan isännän tempossa (4/4). SPEED kertoo sitä edelleen: 200 % = puolet ajasta." },
        { "warpOn", "ENGINE", "WARP", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.warpOn = v > 0.5f; },
          "ON = aaltomuodon merkkien välit kulkevat eri nopeuksilla. Tuplaklikkaus aaltomuodossa lisää tai poistaa merkin, merkkiä voi vetää sivulle ja väliä pystysuunnassa (nopeus)." },
        { "formant", "ENGINE", "FORMANT", -24, 24, 0, 0, fmSt, nullptr, [] (Params& p, float v) { p.formant = v; },
          "STRETCH: äänen värin (formanttien) siirto sävelestä erikseen. 0 = luonnollinen (vokaali ei muutu pikkuoravaksi), + = pienempi kaikukoppa, − = suurempi. POLYssa toimii, kun KEEP FORMANT on ON." },
        { "stAlgo", "ENGINE", "TYPE", 0, saCount - 1, 0, 0, fmChoice, &stAlgoNames(), [] (Params& p, float v) { p.stAlgo = toI (v); },
          "STRETCH: MELODIC = yksiääninen (laulu, viulu; FORMANT toimii), POLY = soinnut, rummut ja kokonaiset loopit. AUTO valitsee itse: MELODIC, jos sample on selvästi yksiääninen, muuten POLY." },
        { "stWindow", "ENGINE", "WINDOW", 0.01f, 0.3f, 0.06f, 0.06f, fmSec, nullptr, [] (Params& p, float v) { p.stWindow = v; },
          "STRETCH POLY: rakeen pituus. Lyhyt = tarkat rummut, pitkä = sileämmät soinnut ja matot." },
        { "stHits", "ENGINE", "KEEP HITS", 0, 1, 1, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.stHits = v > 0.5f; },
          "STRETCH POLY: iskut soivat alkuperäisellä nopeudella ja vain niiden välit venyvät. Kesto on silti tarkasti SPEEDin mukainen." },
        { "stForm", "ENGINE", "KEEP FORMANT", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.stForm = v > 0.5f; },
          "STRETCH POLY: äänen väri pysyy, vaikka sävel muuttuu (soinnut, kuorot, moniääninen laulu). FORMANT siirtää väriä. Vie enemmän tehoa." },
        { "morph", "ENGINE", "MORPH", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.morph = v; }, "MORPH: 0 % = tämä sample, 100 % = kokonaan TYPEn mukainen sekoitus sample B:n kanssa. Matriisin kohde MORPH." },
        { "morphType", "ENGINE", "TYPE", 0, moCount - 1, 0, 0, fmChoice, &morphNames(), [] (Params& p, float v) { p.morphType = toI (v); },
          "MORPH: BLEND = liuku samplesta toiseen, MULTIPLY = vain molempien yhteiset taajuudet, VOCODE = B soi tämän samplen \"puheella\" (esim. haukku padiksi: haukku tähän, pad B:hen)." },
        { "cyLen", "ENGINE", "CYCLE", 0.002f, 0.5f, 0.04f, 0.04f, fmSec, nullptr, [] (Params& p, float v) { p.cyLen = v; },
          "CYCLIC: toistuvan palan pituus. Lyhyt = sointuva surina, pitkä = kuuluva toisto. Matriisin kohde CYCLE." },
        { "cyFade", "ENGINE", "SMOOTH", 0, 1, 0.15f, 0, fmPct, nullptr, [] (Params& p, float v) { p.cyFade = v; }, "CYCLIC: palojen ristihäivytys. 0 % = kova, metallinen sauma." },
        { "cyKey", "ENGINE", "TUNED BUZZ", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.cyKey = v > 0.5f; },
          "CYCLIC: ON = palan pituus seuraa kosketinta, joten surinakin soi vireessä." },
        { "amRate", "ENGINE", "SAMPLE RATE", 2000, 28867, 16574, 12000, fmHz, nullptr, [] (Params& p, float v) { p.am.rate = v; },
          "AMIGA: millä taajuudella sample on tallennettu levykkeelle. 16574 Hz = trackerien C-3, 8287 Hz = C-2 (tummempi, rahisevampi, puolet pienempi). Matriisin kohde DIGI RATE." },
        { "amBits", "ENGINE", "BITS", 1, 8, 8, 0, fmInt, nullptr, [] (Params& p, float v) { p.am.bits = toI (v); }, "AMIGA: bittien määrä. Oikea kone = 8. Matriisin kohde DIGI BITS." },
        { "amModel", "ENGINE", "MODEL", 0, amiga::mCount - 1, 0, 0, fmChoice, &amigaNames(), [] (Params& p, float v) { p.am.model = toI (v); }, "AMIGA: A500 = kiinteä lämmin alipäästö (noin 5 kHz). A1200 = kirkas, kaikki rahina läpi." },
        { "amLed", "ENGINE", "LED FILTER", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.am.led = v > 0.5f; }, "AMIGA: virtavalon mukana kytkeytyvä 12 dB:n alipäästö noin 3,3 kHz:ssä." },
        { "amHot", "ENGINE", "HOT SAMPLING", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.am.hot = v; }, "AMIGA: sample digitoidaan liian kovalla, enintään +24 dB. Kova leikkaus kuuluu rummuissa." },
        { "amMono", "ENGINE", "STEREO", 0, 1, 0, 0, fmChoice, &amStereoNames(), [] (Params& p, float v) { p.am.mono = v > 0.5f; }, "AMIGA: SAMPLE = samplen oma stereo, MONO = yksi kanava kuten oikeasti levykkeellä. Kovaa vasen-oikea-stereota ei ole." },
        { "digiRate", "ENGINE", "RATE", 1000, 22050, 8000, 8000, fmHz, nullptr, [] (Params& p, float v) { p.digi.rate = v; },
          "C64 DIGI: näytetaajuus. Peleissä tyypillisesti 4-8 kHz. Pienempi = tummempi ja rähisevämpi. Matriisin kohde DIGI RATE." },
        { "digiBits", "ENGINE", "BITS", 1, 8, 4, 0, fmInt, nullptr, [] (Params& p, float v) { p.digi.bits = toI (v); }, "C64 DIGI: bittien määrä. 4 = $D418-rekisterin 16 tasoa, 1 = piipperi. Matriisin kohde DIGI BITS." },
        { "digiChip", "ENGINE", "CHIP", 0, c64::chCount - 1, 0, 0, fmChoice, &digiChipNames(), [] (Params& p, float v) { p.digi.chip = toI (v); },
          "C64 DIGI: 6581 = vanha piiri, epätasaiset tasot. 8580 = uudempi, tasaiset tasot ja enemmän kohinaa. PWM = pulssinleveystekniikka, näytetaajuus vinkuu mukana. CLEAN = pelkät bitit. DELTA = 1 bitti: taso nousee tai laskee askeleen, BITS määrää askeleen (iso = pehmeä ja suriseva)." },
        { "digiClock", "ENGINE", "CLOCK", 0, 1, 0, 0, fmChoice, &digiClockNames(), [] (Params& p, float v) { p.digi.keyClock = v < 0.5f; },
          "C64 DIGI: KEY = kosketin nopeuttaa kirjoitustahtia (rähinä seuraa säveltä). FIXED = tahti pysyy (rähinä pysyy paikallaan ja riitelee sävelen kanssa)." },
        { "digiCrunch", "ENGINE", "CRUNCH", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.digi.crunch = v; }, "C64 DIGI: taso ennen bittejä, enintään +24 dB. Isompi = leikkaantuu, mutta hiljaiset hännät saavat enemmän tasoja." },
        { "digiBad", "ENGINE", "BADLINES", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.digi.bad = v; },
          "C64 DIGI: kuvapiirin aiheuttama ajoitusrätinä. 0 % = kuva pois päältä, 50 % = noin oikea kone, 100 % = liioiteltu." },
        { "digiTone", "ENGINE", "SID TONE", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.digiTone = v; },
          "C64 DIGI: SIDin oma pulssiääni koskettimen sävelellä. Digi käyttää samaa voimakkuusrekisteriä, joten sample heiluttaa ääntä kuin peleissä." },
        { "digiHiss", "ENGINE", "HISS", 0, 1, 0.1f, 0, fmPct, nullptr, [] (Params& p, float v) { p.digi.hiss = v; }, "C64 DIGI: koneen kohina soivan äänen alla (CLEAN: ei kohinaa)." },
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
        { "grFb", "ENGINE", "FEEDBACK", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.grFb = v; },
          "GRAIN: pilvi syö omaa ulostuloaan. Yli noin 60 % se kasvaa itsestään ja jää soimaan, kunnes kosketin päästetään (pehmeä katto pitää tason kurissa). Matriisin kohde FEEDBACK." },
        { "grFbPitch", "ENGINE", "FB PITCH", -24, 24, 0, 0, fmSt, nullptr, [] (Params& p, float v) { p.grFbPitch = toI (v); },
          "GRAIN: sävelen siirto joka kierroksella. +12 = shimmer, joka kiipeää ylös, -12 = vajoaa, +7 = kvinttipino." },
        { "grFbFilt", "ENGINE", "FB FILTER", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.fbFilter = v > 0.5f; },
          "GRAIN: takaisinkytkennän kierros kulkee suotimen läpi (FILTER ON). Alipäästöllä pilvi tummuu joka kierroksella, resonanssilla se jää soimaan suotimen taajuudella." },
        // --- FILTER
        { "filterOn", "FILTER", "FILTER", 0, 1, 0, 0, fmChoice, &offOnNames(), [] (Params& p, float v) { p.filterOn = v > 0.5f; },
          "OFF = ääni kulkee läpi sellaisenaan eikä suodinta lasketa: suodin on sampler-moottoria paljon raskaampi (16 äänellä moninkertainen kuorma). Kytkeytyy itsestään päälle, kun kosket johonkin suotimen säätöön." },
        { "ftype", "FILTER", "TYPE", 0, kh::Suodin::tCount - 1, 1, 0, fmChoice, &filterNames(), [] (Params& p, float v) { p.filterType = toI (v); },
          "Suodintyyppi kirjastosta: kaikki samat kuin Juniperissa ja MRG LPF/a." },
        { "cutoff", "FILTER", "CUTOFF", 20, 20000, 18000, 1000, fmHz, nullptr, [] (Params& p, float v) { p.cutoff = v; }, "Rajataajuus." },
        { "reso", "FILTER", "RESO", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.reso = v; }, "Resonanssi." },
        { "drive", "FILTER", "DRIVE", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.drive = v; }, "Suotimen yliohjaus." },
        { "luonne", "FILTER", "CHARACTER", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.luonne = v; },
          "Luonne: SEM = LP-lovi-HP, Z-plane = morph, Villapaita = acid, Avaruusradio = mutina, Kuikka = Varjo (matala pohja, kun CUTOFF on 3 x sävel). Muilla tyypeillä ei vaikutusta." },
        { "fkey", "FILTER", "KEY", 0, 1, 0.5f, 0, fmPct, nullptr, [] (Params& p, float v) { p.fkey = v; }, "Rajataajuus seuraa kosketinta (100 % = kromaattisesti, C4 keskellä)." },
        { "fenv", "FILTER", "ENV 2", -1, 1, 0, 0, fmBi, nullptr, [] (Params& p, float v) { p.fenv = v; }, "ENV 2:n vaikutus rajataajuuteen (±10 oktaavia). ENV 2:n säädöt MOD-sivulla." },
        { "fvel", "FILTER", "VELOCITY", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.fvel = v; }, "Velocityn vaikutus rajataajuuteen." },
        // --- ENV 1 (VCA) ja ENV 2 (suodin)
        { "a1", "ENV 1", "ATTACK", 0.0005f, 10, 0.002f, 0.3f, fmSec, nullptr, [] (Params& p, float v) { p.env[0].adsr.a = v; }, "VCA:n attack (BOUNCE: iskun pituus)." },
        { "d1", "ENV 1", "DECAY", 0.005f, 20, 0.3f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env[0].adsr.d = v; }, "VCA:n decay (BOUNCE: kaikujen väli, CHAIN: aika)." },
        { "s1", "ENV 1", "SUSTAIN", 0, 1, 1, 0, fmPct, nullptr, [] (Params& p, float v) { p.env[0].adsr.s = v; }, "VCA:n sustain (BOUNCE: kaiun taso, CHAIN: kynnys)." },
        { "r1", "ENV 1", "RELEASE", 0.005f, 20, 0.25f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env[0].adsr.r = v; }, "VCA:n release." },
        { "a2", "ENV 2", "ATTACK", 0.0005f, 10, 0.005f, 0.3f, fmSec, nullptr, [] (Params& p, float v) { p.env[1].adsr.a = v; }, "ENV 2:n attack. ENV 2 ohjaa suodinta (FILTER ENV 2) ja on matriisin lähde." },
        { "d2", "ENV 2", "DECAY", 0.005f, 20, 0.4f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env[1].adsr.d = v; }, "Suodinverhon decay." },
        { "s2", "ENV 2", "SUSTAIN", 0, 1, 0, 0, fmPct, nullptr, [] (Params& p, float v) { p.env[1].adsr.s = v; }, "Suodinverhon sustain." },
        { "r2", "ENV 2", "RELEASE", 0.005f, 20, 0.3f, 1.0f, fmSec, nullptr, [] (Params& p, float v) { p.env[1].adsr.r = v; }, "Suodinverhon release." },
        // --- OUTPUT
        { "level", "OUTPUT", "LEVEL", -48, 12, 0, 0, fmDb, nullptr, [] (Params& p, float v) { p.level = v; }, "Äänenvoimakkuus." },
        { "pan", "OUTPUT", "PAN", -1, 1, 0, 0, fmBi, nullptr, [] (Params& p, float v) { p.pan = v; }, "Panorointi." },
        { "velAmp", "OUTPUT", "VELOCITY", 0, 1, 0.7f, 0, fmPct, nullptr, [] (Params& p, float v) { p.velAmp = v; }, "Velocityn vaikutus voimakkuuteen." },
        { "poly", "OUTPUT", "VOICES", 1, 16, 16, 0, fmInt, nullptr, [] (Params& p, float v) { p.polyphony = toI (v); }, "Äänien enimmäismäärä (1 = mono)." },
    };
        addEnv<0> (d); addEnv<1> (d); addEnv<2> (d);
        addLfo<0> (d); addLfo<1> (d); addLfo<2> (d);
        addRow<0> (d); addRow<1> (d); addRow<2> (d); addRow<3> (d); addRow<4> (d); addRow<5> (d); addRow<6> (d); addRow<7> (d);
        addMacro<0> (d); addMacro<1> (d); addMacro<2> (d); addMacro<3> (d);
        addFx<0> (d); addFx<1> (d); addFx<2> (d); addFx<3> (d);
        return d; }();
    return all;
}
// Käyttöliittymän rivit tyypin mukaan: tunniste, näyttönimi, bipolaarinen näyttö (0..1 -> -100..+100)
struct RowView { std::string id; const char* label; bool bi = false; };
inline std::vector<RowView> envRows (int k, int type)
{
    const std::string n = std::to_string (k + 1);
    const std::string t = "e" + n + "type", a = "a" + n, dd = "d" + n, s = "s" + n, r = "r" + n, x1 = "e" + n + "x1", x2 = "e" + n + "x2", lp = "e" + n + "loop";
    switch (type)
    {
        case etBounce: return { { t, "TYPE" }, { a, "PING" }, { dd, "GAP" }, { s, "FADE" }, { r, "RELEASE" }, { x1, "ACCEL", true }, { x2, "JITTER" }, { lp, "LOOP" } };
        case etChain: return { { t, "TYPE" }, { dd, "TIME" }, { s, "THRESHOLD" }, { r, "RELEASE" }, { x1, "SKEW", true }, { x2, "TILT", true }, { lp, "LOOP" } };
        default: return { { t, "TYPE" }, { a, "ATTACK" }, { dd, "DECAY" }, { s, "SUSTAIN" }, { r, "RELEASE" }, { lp, "LOOP" } };
    }
}
inline std::vector<RowView> lfoRows (int k, int type)
{
    const std::string n = std::to_string (k + 1), P = "l" + n;
    std::vector<RowView> v { { P + "type", "TYPE" }, { P + "rate", type >= ltPendulum ? "SPEED" : type == ltSteps ? "STEP RATE" : "RATE" }, { P + "sync", "SYNC" } };
    switch (type)
    {
        case ltTri: v.push_back ({ P + "x1", "SYMMETRY" }); v.push_back ({ P + "x2", "PHASE" }); break;
        case ltSquare: v.push_back ({ P + "x1", "WIDTH" }); v.push_back ({ P + "x2", "PHASE" }); break;
        case ltSine: case ltSawUp: case ltSawDown: v.push_back ({ P + "x2", "PHASE" }); break;
        case ltSH: v.push_back ({ P + "x1", "SMOOTH" }); break;
        case ltDrift: v.push_back ({ P + "x1", "WANDER" }); break;
        case ltSteps: v.push_back ({ P + "steps", "STEPS" }); v.push_back ({ P + "glide", "GLIDE" }); break;
        case ltBounce: v.push_back ({ P + "x1", "ACCEL", true }); v.push_back ({ P + "x2", "SUSTAIN" }); break;
        case ltPendulum: v.push_back ({ P + "x1", "CHAOS" }); v.push_back ({ P + "x2", "ARM > TIP" }); break;
        case ltLorenz: v.push_back ({ P + "x1", "RHO" }); v.push_back ({ P + "x2", "X > Z" }); break;
        case ltRungler: v.push_back ({ P + "x1", "RATIO" }); v.push_back ({ P + "x2", "LOCK" }); break;
        case ltThreeBody: v.push_back ({ P + "x1", "CHAOS" }); v.push_back ({ P + "x2", "BIND" }); break;
        default: break;
    }
    v.push_back ({ P + "retrig", "RETRIG" }); v.push_back ({ P + "fade", "FADE IN" });
    return v;
}
// efektipaikan rivit ja arvojen näyttö tyypin mukaan (field 1..3 = A..C); tyhjä teksti = oletusmuoto (%)
inline std::vector<RowView> fxRows (int k, int type)
{
    const std::string P = "fx" + std::to_string (k + 1);
    static const char* lab[fxCount][3] = {
        { "", "", "" }, { "DRIVE", "TONE", "MODEL" }, { "MODE", "", "" }, { "AMOUNT", "", "" }, { "RATE", "DEPTH", "FEEDBACK" },
        { "TIME", "FEEDBACK", "TONE" }, { "TIME", "FEEDBACK", "WEAR" }, { "TIME", "PITCH", "FEEDBACK" }, { "SIZE", "DECAY", "DAMPING" },
        { "SIZE", "DECAY", "TONE" }, { "SIZE", "DECAY", "DAMPING" }, { "SIZE", "DECAY", "BLOOM" }, { "SIZE", "GRAVITY", "SWELL" },
        { "DECAY", "SHIMMER", "BLUR" }, { "AMOUNT", "SPEED", "CHARACTER" }, { "LOW", "MID", "HIGH" }, { "SHIFT", "FEEDBACK", "SPREAD" },
        { "RATE", "DEPTH", "PATTERN" } };
    std::vector<RowView> v { { P + "type", "TYPE" } };
    if (type <= fxOff || type >= fxCount) return v;
    const char* ids[3] = { "a", "b", "c" };
    for (int i = 0; i < 3; ++i) if (lab[type][i][0] != 0) v.push_back ({ P + ids[i], lab[type][i] });
    if (type != fxEq) v.push_back ({ P + "mix", "MIX" });
    return v;
}
inline std::string fxText (int type, int field, float x)
{
    char b[64]; b[0] = 0;
    auto sec = [&] (double s) { if (s < 1.0) std::snprintf (b, sizeof b, "%d ms", (int) std::lround (s * 1000.0)); else std::snprintf (b, sizeof b, "%.1f s", s); };
    auto bi = [&] (double v) { std::snprintf (b, sizeof b, "%+d", (int) std::lround (v * 100.0)); };
    auto db = [&] (double v) { std::snprintf (b, sizeof b, "%+.1f dB", v); };
    switch (type)
    {
        case fxDrive: if (field == 2) bi (x * 2.0 - 1.0); else if (field == 3) { static const char* m[] = { "TAPE", "TUBE", "TRANSFORMER", "CONSOLE" }; return m[std::clamp ((int) (x * 3.999f), 0, 3)]; } break;
        case fxChorus: if (field == 1) { static const char* m[] = { "I", "II", "I + II" }; return m[std::clamp ((int) (x * 2.999f), 0, 2)]; } break;
        case fxFlanger: if (field == 1) std::snprintf (b, sizeof b, "%.2f Hz", 0.02 * std::pow (250.0, (double) x)); else if (field == 3) bi (x * 2.0 - 1.0); break;
        case fxDelay: case fxTape:
            if (field == 1) { static const char* n[] = { "1/16", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1/2 D", "1 BAR" }; return n[std::clamp ((int) std::lround (x * 9.0f), 0, 9)]; }
            if (field == 3 && type == fxDelay) { const double hz = 1000.0 * std::pow (18.0, (double) x); std::snprintf (b, sizeof b, hz >= 10000 ? "%.0f kHz" : "%.1f kHz", hz / 1000.0); }
            break;
        case fxGrainDelay: if (field == 1) sec (0.03 * std::pow (60.0, (double) x)); else if (field == 2) std::snprintf (b, sizeof b, "%+d st", (int) std::lround ((x * 2.0 - 1.0) * 12.0)); break;
        case fxRoom: if (field == 2) sec (0.15 + 2.85 * x); break;
        case fxHall: if (field == 2) sec (0.3 * std::pow (100.0, (double) x)); break;
        case fxBloom: if (field == 2) sec (0.5 + 9.5 * x); break;
        case fxBlackHole: if (field == 2 && x >= 0.96f) return "INFINITE"; break;
        case fxSpectral: if (field == 1) sec (0.5 + 19.5 * (double) x * x); break;
        case fxEq: if (field >= 1 && field <= 3) db ((x * 2.0 - 1.0) * 12.0); break;
        case fxShift: if (field == 1) { const double v = x * 2.0 - 1.0; std::snprintf (b, sizeof b, "%+.1f Hz", v * v * v * 1000.0); } break;
        case fxGate:
            if (field == 1) { static const char* n[] = { "1/32", "1/16", "1/8", "1/4" }; return n[std::clamp ((int) std::lround (x * 3.0f), 0, 3)]; }
            if (field == 3) { static const char* n[] = { "STRAIGHT", "OFF-BEAT", "GALLOP", "GOA 1", "GOA 2", "PUMP", "TRIPLET FEEL", "SPARSE", "TICKING", "BREAK", "DOUBLE HIT" };
                              return n[std::clamp ((int) std::lround (x * 10.0f), 0, 10)]; }
            break;
        default: break;
    }
    return b;
}

inline int defIndex (const std::string& id) { const auto& d = defs(); for (size_t i = 0; i < d.size(); ++i) if (id == d[i].id) return (int) i; return -1; }
} // namespace tk
