#pragma once
// Taikina: valmiit lähtökohdat (ei JUCEa). Preset asettaa soiton säädöt mutta ei koske sampleen, alueeseen (START, END,
// LOOP), juurisäveleen eikä makroihin. Mitä presetissä ei mainita, palaa oletukseen.
#include <utility>
#include <vector>
#include "ParamDefs.h"

namespace tk
{
struct Preset { const char* group; const char* name; std::vector<std::pair<const char*, float>> v; const char* module = ""; };   // module: efektimoduulin teksti (Efektiketju.h)
inline const std::vector<const char*>& presetKeeps()
{
    static const std::vector<const char*> k { "autoRoot", "root", "start", "end", "loopStart", "loopEnd", "flatOn", "flatAmt", "flatAtk", "level", "sliceKey", "sliceSens", "sliceGrid", "seqSteps", "seqRate", "mac1", "mac2", "mac3", "mac4" };
    return k;
}
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { "", "INIT (all controls to default)", {} },
        { "C64", "GAME DRUM  (6581, 8 kHz)  [M1 rate down, M2 bits down]", { { "m7src", msMacro1 }, { "m7dst", mdDigiRate }, { "m7amt", -0.8f }, { "m8src", msMacro2 }, { "m8dst", mdDigiBits }, { "m8amt", -0.5f }, { "mode", emDigi }, { "fx4mix", 0 }, { "fx4type", 0 }, { "digiCrunch", 0.25f } } },
        { "C64", "GAME SPEECH  (4 kHz, badlines)  [M1 rate up, M2 bits down]", { { "m7src", msMacro1 }, { "m7dst", mdDigiRate }, { "m7amt", 0.6f }, { "m8src", msMacro2 }, { "m8dst", mdDigiBits }, { "m8amt", -0.5f }, { "mode", emDigi }, { "digiRate", 4000 }, { "digiCrunch", 0.4f }, { "digiBad", 0.7f }, { "fx4type", 0 } } },
        { "C64", "DIGI OVER SID TONE", { { "mode", emDigi }, { "digiRate", 7000 }, { "digiTone", 0.5f }, { "fx4type", 0 } } },
        { "C64", "1-BIT DELTA", { { "mode", emDigi }, { "digiChip", c64::chDelta }, { "digiRate", 16000 }, { "digiBits", 5 }, { "fx4type", 0 } } },
        { "C64", "TAPE LOADER  (rate moves)", { { "mode", emDigi }, { "digiClock", 1 }, { "digiBits", 2 }, { "l1type", ltSH }, { "l1rate", 9 }, { "m1src", msLfo1 }, { "m1dst", mdDigiRate }, { "m1amt", 0.6f }, { "fx4type", 0 } } },
        { "RHYTHM", "JUNGLE STRETCH  [M1 slower, M2 longer buzz]", { { "m7src", msMacro1 }, { "m7dst", mdSpeed }, { "m7amt", -0.15f }, { "m8src", msMacro2 }, { "m8dst", mdCycle }, { "m8amt", 0.6f }, { "mode", emCyclic }, { "speed", 0.4f }, { "cyLen", 0.032f }, { "cyFade", 0.05f }, { "fx4type", 0 } } },
        { "RHYTHM", "CLEAN HALF TIME", { { "mode", emStretch }, { "stAlgo", saPoly }, { "speed", 0.5f }, { "fx4mix", 0.08f } } },
        { "RHYTHM", "CHOPPER  (hold one key)", { { "sliceMode", slHits }, { "seqOn", 1 }, { "sliceRnd", 0.1f }, { "fx4mix", 0.05f } } },
        { "RHYTHM", "C64 CHOPPER  (hold one key)", { { "mode", emDigi }, { "sliceMode", slHits }, { "seqOn", 1 }, { "digiCrunch", 0.3f }, { "fx4type", 0 } } },
        { "PAD", "SELF-GROWING CLOUD  [M1 feedback, M2 filter]", { { "m7src", msMacro1 }, { "m7dst", mdFeedback }, { "m7amt", 0.3f }, { "m8src", msMacro2 }, { "m8dst", mdCutoff }, { "m8amt", -0.5f }, { "grFbFilt", 1 }, { "reso", 0.25f }, { "mode", emGrain }, { "speed", 0.3f }, { "grSize", 0.18f }, { "grDensity", 25 }, { "grSpray", 0.15f }, { "grPanRnd", 0.8f }, { "grFb", 0.72f }, { "a1", 0.4f }, { "r1", 3.0f }, { "cutoff", 7000 } } },
        { "PAD", "SHIMMER CLIMB  [M1 feedback, M2 grain size]", { { "m7src", msMacro1 }, { "m7dst", mdFeedback }, { "m7amt", 0.4f }, { "m8src", msMacro2 }, { "m8dst", mdGrSize }, { "m8amt", 0.6f }, { "mode", emGrain }, { "speed", 0.2f }, { "grSize", 0.25f }, { "grDensity", 20 }, { "grSpray", 0.1f }, { "grPanRnd", 0.7f }, { "grFb", 0.5f }, { "grFbPitch", 12 }, { "a1", 0.6f }, { "r1", 4.0f }, { "cutoff", 9000 }, { "fx4mix", 0.4f } } },
        { "PAD", "FILTERED CLOUD  (resonance stays ringing)", { { "mode", emGrain }, { "speed", 0.3f }, { "grSize", 0.12f }, { "grDensity", 35 }, { "grSpray", 0.1f }, { "grPanRnd", 0.6f }, { "grFb", 0.8f }, { "grFbFilt", 1 }, { "ftype", kh::Suodin::tSem }, { "cutoff", 900 }, { "reso", 0.7f }, { "fkey", 1 }, { "a1", 0.2f }, { "r1", 3.0f }, { "fx4mix", 0.3f }, { "m7src", msMacro1 }, { "m7dst", mdFeedback }, { "m7amt", 0.2f }, { "m8src", msMacro2 }, { "m8dst", mdCutoff }, { "m8amt", 0.4f } } },
        { "PAD", "FROZEN  (LFO scans)  [M1 position, M2 shimmer]", { { "m7src", msMacro1 }, { "m7dst", mdScan }, { "m7amt", 0.5f }, { "m8src", msMacro2 }, { "m8dst", mdShimmer }, { "m8amt", 0.5f }, { "mode", emFreeze }, { "speed", 0 }, { "scan", 0.3f }, { "blur", 0.8f }, { "shimmer", 0.12f }, { "l1type", ltDrift }, { "l1rate", 0.15f }, { "m1src", msLfo1 }, { "m1dst", mdScan }, { "m1amt", 0.12f }, { "a1", 0.8f }, { "r1", 3.0f } } },
        { "PAD", "GLASS ORGAN", { { "mode", emResynth }, { "rsPartials", 10 }, { "speed", 0.1f }, { "blur", 0.6f }, { "rsGlide", 0.3f }, { "a1", 0.15f }, { "r1", 1.5f } } },
        { "MORPH", "VOCODE  (B speaks with A)  [M1 back to A, M2 blur]", { { "m7src", msMacro1 }, { "m7dst", mdMorph }, { "m7amt", -1.0f }, { "m8src", msMacro2 }, { "m8dst", mdBlur }, { "m8amt", 0.8f }, { "mode", emMorph }, { "morphType", moVocode }, { "morph", 1 }, { "blur", 0.1f } } },
        { "MORPH", "SLOW BLEND A > B  (LFO)  [M1 towards B, M2 shimmer]", { { "m7src", msMacro1 }, { "m7dst", mdMorph }, { "m7amt", 0.5f }, { "m8src", msMacro2 }, { "m8dst", mdShimmer }, { "m8amt", 0.5f }, { "mode", emMorph }, { "speed", 0.25f }, { "blur", 0.6f }, { "l1type", ltTri }, { "l1rate", 0.1f }, { "m1src", msLfo1 }, { "m1dst", mdMorph }, { "m1amt", 0.5f }, { "a1", 0.5f }, { "r1", 2.0f } } },
        { "VOICE", "CHOIR KEYS  (formants kept)", { { "mode", emStretch }, { "stAlgo", saPoly }, { "stForm", 1 }, { "stWindow", 0.08f }, { "a1", 0.03f }, { "r1", 0.6f }, { "fx4mix", 0.25f } } },
        { "VOICE", "GIANT  (formants down)", { { "mode", emStretch }, { "formant", -7 }, { "stForm", 1 }, { "tune", -5 }, { "speed", 0.8f } } },
        { "AMIGA", "TRACKER  (A500, C-3)  [M1 rate down, M2 bits down]", { { "mode", emAmiga }, { "m7src", msMacro1 }, { "m7dst", mdDigiRate }, { "m7amt", -0.8f }, { "m8src", msMacro2 }, { "m8dst", mdDigiBits }, { "m8amt", -0.6f }, { "fx4type", 0 } } },
        { "AMIGA", "MOD PAD  (LED on, slow attack)", { { "mode", emAmiga }, { "amRate", 8287 }, { "amLed", 1 }, { "loopMode", 1 }, { "a1", 0.25f }, { "r1", 0.9f }, { "fx4type", 0 } }, "liike=ensemble:0.4 kaiku=sali:0.3" },
        { "AMIGA", "HARDCORE DRUM  (A1200, hot)", { { "mode", emAmiga }, { "amModel", 1 }, { "amRate", 11000 }, { "amHot", 0.55f }, { "amMono", 1 }, { "fx4type", 0 } } },
        { "AMIGA", "ONE FLOPPY  (4 kHz)", { { "mode", emAmiga }, { "amRate", 4144 }, { "amMono", 1 }, { "fx4type", 0 } }, "viive=kasetti:0.2" },
        { "MODULE", "GRAIN WEATHER", { { "mode", emStretch }, { "speed", 0.4f }, { "a1", 0.1f }, { "r1", 1.2f }, { "fx4type", 0 } }, "outo=raepilvi:0.5 kaiku=meri:0.35" },
        { "MODULE", "CHORD STRINGS  (strings ring in your chord)", { { "fx4type", 0 } }, "outo=sointukielet:0.45 kaiku=levy:0.25" },
        { "MODULE", "BEAT SCRAMBLER  (host tempo)", { { "fx4type", 0 } }, "outo=raerytmi:0.6 viive=perus:0.15" },
        { "MODULE", "FAR AWAY  (tape and cathedral)", { { "a1", 0.05f }, { "r1", 1.5f }, { "fx4type", 0 } }, "vari=nauha:0.5 viive=kasetti:0.3 kaiku=katedraali:0.45" },
    };
    return p;
}
} // namespace tk
