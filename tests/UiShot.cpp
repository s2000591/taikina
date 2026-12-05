// Taikina: käyttöliittymän kuvakaappaukset ja pluginin perustestit JUCEn kanssa. UiShot <hakemisto>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("  %s   %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

static void testSample (TaikinaProcessor& p)
{
    const double rate = 44100.0; const int n = (int) (rate * 2.0);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate, f = 220.0 * std::exp2 (0.15 / 12.0 * std::sin (2 * 3.14159265 * 5.0 * t));
        ph += f / rate; ph -= std::floor (ph);
        double saw = 0; for (int k = 1; k <= 20; ++k) saw += std::sin (2 * 3.14159265 * k * ph) / k;
        const double env = std::min (1.0, t / 0.02) * (0.25 + 0.75 * std::exp (-t / 0.4));
        L[(size_t) i] = (float) (0.4 * saw * env); R[(size_t) i] = (float) (0.38 * saw * env);
    }
    p.loadSampleData (L, R, 2, rate, "violin-ish test");
}

static juce::AudioBuffer<float> render (TaikinaProcessor& p, double sec, int note)
{
    const int bs = 512, n = (int) (sec * 48000.0);
    juce::AudioBuffer<float> out (2, n); out.clear();
    juce::AudioBuffer<float> b (2, bs);
    for (int i = 0; i < n; i += bs)
    {
        juce::MidiBuffer m;
        if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        const int k = std::min (bs, n - i);
        juce::AudioBuffer<float> bb (2, k);
        p.processBlock (bb, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, i, bb, c, 0, k);
    }
    return out;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File dir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory());
    TaikinaProcessor p;
    p.prepareToPlay (48000.0, 512);
    check (! p.currentSample(), "ilman samplea ei soi eikä kaadu");
    { auto a = render (p, 0.2, 60); check (a.getMagnitude (0, 0, a.getNumSamples()) == 0.0f, "hiljaisuus ilman samplea"); }
    testSample (p);
    check (p.currentSample() && std::abs (p.currentSample()->rootNote - 57.0f) < 0.3f, "testisample ladattu, juurisävel " + juce::String (p.currentSample() ? p.currentSample()->rootNote : 0.0f, 2));
    {
        auto a = render (p, 0.5, 57);
        bool fin = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) fin &= std::isfinite (a.getSample (c, i));
        check (fin && a.getMagnitude (0, 0, a.getNumSamples()) > 0.05f, "soitto: ääntä tulee (" + juce::String (a.getMagnitude (0, 0, a.getNumSamples()), 2) + ")");
    }
    // FLATTEN: kytkentä rakentaa uudelleen
    {
        const int v0 = p.sampleVersion.load();
        p.apvts.getParameter ("flatOn")->setValueNotifyingHost (1.0f);
        p.rebuildNow();
        check (p.sampleVersion.load() > v0, "FLATTEN rakentaa samplen uudelleen");
    }
    const auto msg = p.autoLoop();
    check (msg.startsWith ("AUTO LOOP") && p.apvts.getRawParameterValue ("loopMode")->load() > 0.5f, msg);
    // tila: tallennus ja lataus
    {
        juce::MemoryBlock mb; p.getStateInformation (mb);
        TaikinaProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.apvts.getRawParameterValue ("loopStart")->load() - p.apvts.getRawParameterValue ("loopStart")->load()) < 1e-5f, "tila: parametrit säilyvät");
    }
    // kuvakaappaukset
    auto shot = [&] (const juce::String& name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (dir.getChildFile (name));
        if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); }
    };
    shot ("ui.png");
    p.apvts.getParameter ("mode")->setValueNotifyingHost (p.apvts.getParameter ("mode")->convertTo0to1 (2.0f));
    p.setTheme (4); shot ("ui_neon.png"); p.setTheme (0);
    p.apvts.getParameter ("mode")->setValueNotifyingHost (p.apvts.getParameter ("mode")->convertTo0to1 (4.0f));
    shot ("ui_resynth.png");
    p.apvts.getParameter ("mode")->setValueNotifyingHost (0.0f);
    std::printf ("%d virhettä\n", fails);
    return fails;
}
