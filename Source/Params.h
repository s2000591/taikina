#pragma once
// APVTS-layout ParamDefs.h:n määrittelyistä ja arvojen muotoilu
#include "ui/EfektiPaneeli.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamDefs.h"

namespace tk
{
inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

inline juce::String noteName (int n)
{
    static const char* nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (nm[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}

inline juce::String formatValue (const Def& d, float x)
{
    using juce::String; using juce::roundToInt;
    switch (d.fmt)
    {
        case fmPct: return String (roundToInt (x * 100.0f)) + " %";
        case fmBi: return (x > 0.005f ? "+" : "") + String (roundToInt (x * 100.0f));
        case fmHz:
            if (x >= 10000.0f) return String (x / 1000.0f, 1) + " kHz";
            if (x >= 1000.0f) return String (x / 1000.0f, 2) + " kHz";
            if (x >= 100.0f) return String (roundToInt (x)) + " Hz";
            return String (x, 1) + " Hz";
        case fmSec:
            if (std::string (d.id) == "flatAtk") return String (roundToInt (x)) + " ms";
            return x < 1.0f ? String (x * 1000.0f, x < 0.01f ? 1 : 0) + " ms" : String (x, 2) + " s";
        case fmSt: return (x > 0.005f ? "+" : "") + String (x, std::abs (x - std::round (x)) < 0.01f ? 0 : 2) + " st";
        case fmCents: return (x > 0.05f ? "+" : "") + String (roundToInt (x)) + " c";
        case fmDb: return (x > 0.05f ? "+" : "") + String (x, 1) + " dB";
        case fmInt: return String (roundToInt (x));
        case fmNote: return noteName (roundToInt (x));
        case fmChoice: { const int i = juce::jlimit (0, (int) d.choices->size() - 1, roundToInt (x)); return u8 ((*d.choices)[(size_t) i]); }
        default: return String (x, 2);
    }
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> v;
    for (const auto& d : defs())
    {
        const ParameterID pid { d.id, 1 };
        const juce::String nm = u8 (d.section) + " " + u8 (d.name);
        if (d.fmt == fmChoice)
        {
            StringArray names; for (auto* n : *d.choices) names.add (u8 (n));
            v.push_back (std::make_unique<AudioParameterChoice> (pid, nm, names, (int) d.def));
        }
        else if (d.fmt == fmInt || d.fmt == fmNote)
        {
            const Def* dp = &d;
            v.push_back (std::make_unique<AudioParameterInt> (pid, nm, (int) d.lo, (int) d.hi, (int) d.def,
                         AudioParameterIntAttributes().withStringFromValueFunction ([dp] (int x, int) { return formatValue (*dp, (float) x); })));
        }
        else
        {
            NormalisableRange<float> r (d.lo, d.hi);
            if (d.centre > 0.0f) r.setSkewForCentre (d.centre);
            if (d.fmt == fmSt) r.interval = 0.01f;
            const Def* dp = &d;
            auto attr = AudioParameterFloatAttributes().withStringFromValueFunction ([dp] (float x, int) { return formatValue (*dp, x); });
            v.push_back (std::make_unique<AudioParameterFloat> (pid, nm, r, d.def, attr));
        }
    }
    juce::AudioProcessorValueTreeState::ParameterLayout l { v.begin(), v.end() };
    kh::ui::lisaaEfektit (l);   // efektimoduuli: fx1_efe ... fx5_jaa, oletuksena pois
    return l;
}
} // namespace tk
