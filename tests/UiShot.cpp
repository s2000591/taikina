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
    {
        p.steps[1][3].store (0.625f);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        TaikinaProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.steps[1][3].load() - 0.625f) < 1e-3f && std::abs (q.steps[0][3].load() - 1.0f) < 1e-3f, "tila: STEP SEQ -kuviot säilyvät");
    }
    // kuvakaappaukset
    auto shot = [&] (const juce::String& name, int page = 0)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        if (auto* te = dynamic_cast<TaikinaEditor*> (ed.get())) te->setPage (page);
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
    auto setV = [&] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    setV ("l1type", tk::ltSteps); setV ("l1steps", 12); setV ("l2type", tk::ltPendulum); setV ("l3type", tk::ltTri);
    setV ("e2type", tk::etBounce); setV ("a2", 0.05f); setV ("d2", 0.25f); setV ("s2", 0.7f); setV ("e2x1", 0.7f);
    setV ("e3type", tk::etChain); setV ("e3loop", 1);
    setV ("m1src", tk::msLfo1); setV ("m1dst", tk::mdCutoff); setV ("m1amt", 0.4f);
    setV ("m2src", tk::msLfo2); setV ("m2dst", tk::mdScan); setV ("m2amt", 0.2f); setV ("m2via", tk::msWheel);
    setV ("m3src", tk::msMacro1); setV ("m3dst", tk::mdGrSize); setV ("m3amt", -0.5f);
    p.randomizeSteps (0, 7);
    shot ("ui_mod.png", 1);
    setV ("e1type", tk::etBounce); setV ("a1", 0.03f); setV ("d1", 0.3f); setV ("s1", 0.75f); setV ("e1x1", 0.75f);
    shot ("ui_env1.png", 0);
    {
        auto a = render (p, 2.5, 57);
        bool fin = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) fin &= std::isfinite (a.getSample (c, i));
        check (fin && a.getMagnitude (0, 0, a.getNumSamples()) > 0.01f, "soitto modulaatiolla (BOUNCE, STEP SEQ, PENDULUM, matriisi): ääntä tulee");
    }
    setV ("fx1type", tk::fxDrive); setV ("fx2type", tk::fxChorus); setV ("fx3type", tk::fxDelay); setV ("fx3a", 0.55f);
    setV ("m4src", tk::msMacro2); setV ("m4dst", tk::mdFx4Mix); setV ("m4amt", 0.3f);
    p.syncFx (false);
    {
        auto a = render (p, 2.0, 57);
        bool fin = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) fin &= std::isfinite (a.getSample (c, i));
        check (fin && a.getMagnitude (0, 0, a.getNumSamples()) > 0.01f, "efektiketju (DRIVE, CHORUS, DELAY, HALL): soi");
    }
    p.swapFx (0, 2);
    check (juce::roundToInt (p.apvts.getRawParameterValue ("fx1type")->load()) == tk::fxDelay && juce::roundToInt (p.apvts.getRawParameterValue ("fx3type")->load()) == tk::fxDrive
           && std::abs (p.apvts.getRawParameterValue ("fx1a")->load() - 0.55f) < 1e-3f, "efektipaikkojen siirto vaihtaa tyypit ja arvot");
    shot ("ui_fx.png", 2);
    // --- v0.2.0: EDIT, UNDO, RESAMPLE, muokatun samplen tallennus, SLICE, C64 DIGI

    {
        TaikinaProcessor q; q.prepareToPlay (48000.0, 512); testSample (q);
        auto put = [&] (const char* id, float v) { auto* a = q.apvts.getParameter (id); a->setValueNotifyingHost (a->convertTo0to1 (v)); };
        auto val = [&] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
        const int n0 = q.currentSample()->length;
        put ("start", 0.25f); put ("end", 0.75f);
        juce::String msg = q.edit (TaikinaProcessor::edCrop);
        check (std::abs (q.currentSample()->length - n0 / 2) < 4 && val ("start") == 0.0f && val ("end") == 1.0f && q.canUndo(), msg);
        msg = q.undo();
        check (q.currentSample()->length == n0 && std::abs (val ("start") - 0.25f) < 1e-4f && ! q.canUndo(), msg);
        put ("start", 0.0f); put ("end", 1.0f); put ("mode", tk::emDigi); put ("fx1type", tk::fxHall); put ("fx1mix", 0.4f); put ("cutoff", 3000.0f); put ("sliceMode", 2);
        msg = q.resample (1.0, true);
        check (q.currentSample()->length > 48000 && val ("mode") == 0.0f && val ("fx1type") == 0.0f && val ("fx4type") == 0.0f && val ("cutoff") > 17000.0f && val ("sliceMode") == 0.0f
               && std::abs (q.currentSample()->rootNote - 57.0f) < 0.01f && q.currentSample()->name == "violin-ish test R1", msg);
        juce::MemoryBlock mb; q.getStateInformation (mb);
        TaikinaProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize());
        double err = 1.0;
        if (r.currentSample() && r.currentSample()->length == q.currentSample()->length)
        { err = 0; for (int i = 0; i < r.currentSample()->length; ++i) err = std::max (err, (double) std::abs (r.currentSample()->ch[0][(size_t) i] - q.currentSample()->ch[0][(size_t) i])); }
        check (err < 1e-6 && r.currentSample()->name == q.currentSample()->name && std::abs (r.currentSample()->rootNote - 57.0f) < 0.01f && ! r.apvts.state.hasProperty ("sampleData"),
               "muokattu sample tallentuu projektiin (" + juce::String ((int) mb.getSize() / 1024) + " kt), ero " + juce::String (err, 9));
        msg = q.resample (1.0, false); check (q.currentSample()->name == "violin-ish test R2", "toinen kierros: " + q.currentSample()->name);
        q.undo(); q.undo();
        check (q.currentSample()->length == n0 && juce::roundToInt (val ("mode")) == tk::emDigi && val ("cutoff") < 3100.0f, "UNDO x2 palauttaa samplen ja säädöt");
        for (int op = TaikinaProcessor::edTrim; op <= TaikinaProcessor::edExtreme8; ++op)
        {
            msg = q.edit ((TaikinaProcessor::EditOp) op);
            bool fin = q.currentSample() != nullptr; float pk = 0; for (auto v : q.currentSample()->ch[0]) { fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            check (fin && pk > 0.05f && pk < 1.5f, msg); q.undo();
        }
        const auto ex = q.exportWav(); const juce::File f (ex.fromFirstOccurrenceOf ("EXPORTED ", false, false));
        TaikinaProcessor w; const bool okL = f.existsAsFile() && w.loadSample (f);
        check (okL && w.currentSample()->length == n0, ex); f.deleteFile();
    }

    {
        TaikinaProcessor q; q.prepareToPlay (48000.0, 512);
        const int n = 96000; std::vector<float> D ((size_t) n); juce::Random rnd (3);
        for (int i = 0; i < n; ++i)
        {
            const double t = std::fmod (i / 48000.0, 0.25); const int h = i / 12000;
            D[(size_t) i] = (float) (h % 4 == 0 || h == 5 ? 0.85 * std::sin (2 * 3.14159265 * (50 * t + 4.0 * (1 - std::exp (-t * 30)))) * std::exp (-t * 14) : h % 4 == 2 ? 0.7 * (rnd.nextDouble() * 2 - 1) * std::exp (-t * 16) : 0.35 * (rnd.nextDouble() * 2 - 1) * std::exp (-t * 50));
        }
        q.loadSampleData (D, D, 1, 48000.0, "drum loop test");
        auto put = [&] (const char* id, float v) { auto* a = q.apvts.getParameter (id); a->setValueNotifyingHost (a->convertTo0to1 (v)); };
        auto snap = [&] (const juce::String& name)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor());
            if (auto* te = dynamic_cast<TaikinaEditor*> (ed.get())) te->refreshNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png; juce::FileOutputStream os (dir.getChildFile (name));
            if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); }
        };
        put ("mode", tk::emDigi); put ("sliceMode", tk::slHits);
        { auto a = render (q, 0.12, 38); check (a.getMagnitude (0, 0, a.getNumSamples()) > 0.05f && q.playPos.load() > 0.2f, "SLICE + C64 DIGI soi, soittokohta " + juce::String (q.playPos.load(), 3)); }
        snap ("ui_c64.png");
        put ("mode", tk::emStretch); put ("sliceMode", 0); snap ("ui_stretch.png");
        q.setTheme (4); put ("mode", tk::emCyclic); put ("sliceMode", tk::slGrid); snap ("ui_cyclic.png"); q.setTheme (0);
    }
    std::printf ("%d virhettä\n", fails);
    return fails;
}
