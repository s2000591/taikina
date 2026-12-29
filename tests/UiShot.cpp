// Taikina: käyttöliittymän kuvakaappaukset ja pluginin perustestit JUCEn kanssa. UiShot <hakemisto>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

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
    // --- v0.5.0: efektimoduuli ja AMIGA
    {
        auto modText = [] (TaikinaProcessor& x) { return juce::String (kh::ui::efektitTekstina (x.apvts)); };
        { juce::AudioProcessorValueTreeState& s = p.apvts; kh::ui::EfektiSilta silta (s); silta.prepare (48000.0); juce::AudioBuffer<float> b (2, 4096), c; juce::Random r (1); for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 4096; ++i) b.setSample (ch, i, r.nextFloat() - 0.5f); c.makeCopyOf (b); const int n = 60; silta.process (b, &n, 1, 0, 120); bool same = true; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 4096; ++i) same &= b.getSample (ch, i) == c.getSample (ch, i); check (same && modText (p).isEmpty(), "moduuli pois: ääni menee läpi bittitarkasti"); }
        TaikinaProcessor q; q.prepareToPlay (48000.0, 512); testSample (q); auto wait = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); };
        auto put = [&] (const char* id, float v) { auto* a = q.apvts.getParameter (id); a->setValueNotifyingHost (a->convertTo0to1 (v)); }; put ("fx4type", 0); q.syncFx (false);
        const auto dry = render (q, 1.0, 57); kh::ui::asetaEfektit (q.apvts, std::string ("outo=raepilvi:0.5 kaiku=sali:0.4")); wait(); q.prepareToPlay (48000.0, 512); const auto wet = render (q, 1.0, 57); double df = 0, en = 0; for (int i = 0; i < 48000; ++i) { df += std::pow (wet.getSample (0, i) - dry.getSample (0, i), 2.0); en += std::pow (dry.getSample (0, i), 2.0); } check (df > 0.01 * en, "moduuli kuuluu (" + juce::String (10 * std::log10 (df / en), 1) + " dB)");
        const auto text = modText (q); juce::MemoryBlock mb; q.getStateInformation (mb); { TaikinaProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize()); check (modText (r) == text && text.isNotEmpty(), "projekti: moduuli tallentuu (" + text + ")"); }
        // v0.4.0:n projekti: ei moduulin parametreja -> kaikki pois, vaikka moduuli olisi ollut päällä
        { auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()); auto t = juce::ValueTree::fromXml (*xml); for (int i = t.getNumChildren(); --i >= 0;) { const auto id = t.getChild (i)["id"].toString(); if (id.startsWith ("fx") && id[3] == '_') t.removeChild (i, nullptr); if (id.startsWith ("am") && id != "amt") t.removeChild (t.getChildWithProperty ("id", id), nullptr); } juce::MemoryBlock o; juce::AudioProcessor::copyXmlToBinary (*t.createXml(), o); TaikinaProcessor r; kh::ui::asetaEfektit (r.apvts, std::string ("kaiku=levy:0.5")); r.setStateInformation (o.getData(), (int) o.getSize()); check (modText (r).isEmpty() && std::abs (r.apvts.getRawParameterValue ("cutoff")->load() - q.apvts.getRawParameterValue ("cutoff")->load()) < 1.0f, "v0.4.0:n projekti: moduuli pois"); }
        { const int n0 = q.currentSample()->length; const auto m = q.resample (1.0, true, false); const bool off = modText (q).isEmpty(); const int n1 = q.currentSample()->length; q.undo(); check (off && n1 > 48000 * 1.3 && q.currentSample()->length == n0 && modText (q) == text, "RESAMPLE WITH FX: moduuli mukana, sitten pois; UNDO palauttaa (" + m + ")"); q.resample (1.0, false, false); check (modText (q) == text, "RESAMPLE WITHOUT FX: moduuli jää"); q.undo(); }
        bool found = true; for (size_t i = 0; i < tk::presets().size(); ++i) { const juce::String m (tk::presets()[i].module); q.applyPreset ((int) i); int want = 0; for (auto c : m) want += c == '='; int have = 0; for (auto c : modText (q)) have += c == '='; found &= want == have; if (want != have) std::printf ("   %s: %s / %s\n", tk::presets()[i].name, m.toRawUTF8(), modText (q).toRawUTF8()); if (m.isNotEmpty()) { wait(); q.syncFx (false); auto a = render (q, 0.6, 57); const float pk = a.getMagnitude (0, 0, a.getNumSamples()); if (! (pk > 0.01f && pk <= 1.0f)) { found = false; std::printf ("   %s: huippu %g\n", tk::presets()[i].name, pk); } } q.undo(); } check (found, "presettien moduulitekstit tunnistuvat ja soivat");
        auto shotQ = [&] (const char* name, int page, int th) { q.setTheme (th); std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor()); auto* te = dynamic_cast<TaikinaEditor*> (ed.get()); te->setPage (page); te->refreshNow(); auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; juce::FileOutputStream os (dir.getChildFile (name)); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); } };
        kh::ui::asetaEfektit (q.apvts, std::string ("vari=nauha:0.4 liike=ensemble:0.3 outo=raepilvi:0.5 viive=perus:0.25 kaiku=sali:0.4")); shotQ ("ui_module.png", 2, 4); shotQ ("ui_module_amber.png", 2, 0); put ("mode", tk::emAmiga); put ("amLed", 1); shotQ ("ui_amiga.png", 0, 8); q.setTheme (0);
    }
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
        for (int op = TaikinaProcessor::edTrim; op <= TaikinaProcessor::edBlur; ++op)
        {
            msg = q.edit ((TaikinaProcessor::EditOp) op);
            if (op == TaikinaProcessor::edKeepHits) { check (q.currentSample() != nullptr, msg); q.undo(); continue; }   // sävelestä jää vain alku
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
        // --- v0.3.0: kuvio, WARP, sample B, presetit
        put ("mode", 0); put ("sliceMode", tk::slHits); put ("seqOn", 1); q.seqSlice[3].store (tk::Engine::kRest); q.seqSlice[6].store (tk::Engine::kTie); q.seqRev[10].store (true);
        { auto a = render (q, 0.4, 36); check (a.getMagnitude (0, 0, a.getNumSamples()) > 0.1f && q.seqShown.load() >= 2, "PATTERN soi, askel " + juce::String (q.seqShown.load())); }
        snap ("ui_pattern.png");
        { const auto msg = q.resample (2.0, false); check (q.currentSample()->length > 96000 && q.currentSample()->rootNote == 60.0f && q.apvts.getRawParameterValue ("seqOn")->load() < 0.5f, "kuvio: " + msg); q.undo(); check (q.apvts.getRawParameterValue ("seqOn")->load() > 0.5f, "UNDO palauttaa kuvion"); }
        put ("sliceMode", 0); put ("mode", tk::emStretch); put ("warpOn", 1);
        { tk::Warp w; w.n = 3; w.pos = { 0.25f, 0.5f, 0.75f }; w.spd = { 1.0f, 0.5f, 2.0f, 0.25f }; q.setWarp (w); }
        snap ("ui_warp.png");
        {   // hiiri: WARP-merkit ja kuvion piirto
            std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor()); tkui::WaveView* wv = nullptr; tkui::PatternView* pv = nullptr;
            for (auto* c : ed->getChildren()) { if (auto* a = dynamic_cast<tkui::WaveView*> (c)) wv = a; if (auto* a = dynamic_cast<tkui::PatternView*> (c)) pv = a; }
            auto ev = [] (juce::Component* c, juce::Point<float> at, juce::Point<float> down, bool moved) { const auto t = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, down, t, 1, moved); };
            const float x0 = 8.0f, w0 = (float) wv->getWidth() - 16.0f; auto X = [&] (float f) { return x0 + w0 * f; };
            wv->mouseDoubleClick (ev (wv, { X (0.9f), 80 }, { X (0.9f), 80 }, false)); auto w = q.warp();
            check (w.n == 4 && std::abs (w.pos[3] - 0.9f) < 2e-3f && w.spd[4] == w.spd[3], "hiiri: tuplaklikkaus lisää WARP-merkin");
            wv->mouseDoubleClick (ev (wv, { X (0.25f), 80 }, { X (0.25f), 80 }, false)); w = q.warp();
            check (w.n == 3 && std::abs (w.pos[0] - 0.5f) < 1e-3f && w.spd[0] == 1.0f && w.spd[1] == 2.0f, "hiiri: tuplaklikkaus poistaa merkin");
            wv->mouseDown (ev (wv, { X (0.5f), 80 }, { X (0.5f), 80 }, false)); wv->mouseDrag (ev (wv, { X (0.6f), 80 }, { X (0.5f), 80 }, true)); wv->mouseUp (ev (wv, { X (0.6f), 80 }, { X (0.5f), 80 }, true));
            check (std::abs (q.warp().pos[0] - 0.6f) < 2e-3f, "hiiri: merkin veto");
            wv->mouseDown (ev (wv, { X (0.3f), 100 }, { X (0.3f), 100 }, false)); wv->mouseDrag (ev (wv, { X (0.3f), 60 }, { X (0.3f), 100 }, true)); wv->mouseUp (ev (wv, { X (0.3f), 60 }, { X (0.3f), 100 }, true));
            check (std::abs (q.warp().spd[0] - 2.0f) < 0.02f, "hiiri: välin veto 40 px ylös = " + juce::String (juce::roundToInt (q.warp().spd[0] * 100)) + " %");
            put ("sliceMode", 1); const float pw = (float) pv->getWidth() - 12.0f; pv->mouseDown (ev (pv, { 6 + pw * 0.5f / 16, (float) pv->getHeight() - 8 }, { 0, 0 }, false)); pv->mouseDrag (ev (pv, { 6 + pw * 1.5f / 16, 22 }, { 0, 0 }, true));
            check (q.seqSlice[0].load() == 0 && q.seqSlice[1].load() == q.sliceCount() - 1, "hiiri: kuvion piirto"); put ("sliceMode", 0);
            tk::Warp z; z.n = 3; z.pos = { 0.25f, 0.5f, 0.75f }; z.spd = { 1.0f, 0.5f, 2.0f, 0.25f }; q.setWarp (z);
        }
        put ("start", 0.5f); { const auto msg = q.edit (TaikinaProcessor::edCrop); const auto w = q.warp(); check (w.n == 1 && std::abs (w.pos[0] - 0.5f) < 1e-3f && std::abs (w.spd[0] - 2.0f) < 1e-3f && std::abs (w.spd[1] - 0.25f) < 1e-3f, "WARP seuraa rajausta (" + msg + ")"); q.undo(); check (q.warp().n == 3, "UNDO palauttaa WARP-merkit"); }
        check (q.swapAB().startsWith ("SWAP NEEDS"), "SWAP ilman B:tä kieltäytyy");
        q.copyToB(); testSample (q); put ("mode", tk::emMorph); put ("warpOn", 0);
        { auto a = render (q, 0.5, 57); check (a.getMagnitude (0, 0, a.getNumSamples()) > 0.05f, "MORPH soi B:n kanssa"); }
        snap ("ui_morph.png");
        const auto sw = q.swapAB(); check (q.currentSample()->name == "drum loop test" && q.currentSampleB()->name == "violin-ish test", sw);
        {
            juce::MemoryBlock mb; q.getStateInformation (mb); TaikinaProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize());
            check (r.currentSampleB() && r.currentSampleB()->length == q.currentSampleB()->length && r.warp().n == 3 && r.seqSlice[3].load() == tk::Engine::kRest && r.seqSlice[6].load() == tk::Engine::kTie && r.seqRev[10].load() && ! r.seqRev[9].load(), "tila: sample B, WARP ja kuvio säilyvät (" + juce::String ((int) mb.getSize() / 1024) + " kt)");
        }
        for (int i = 0; i < (int) tk::presets().size(); ++i)
        {
            bool ids = true; for (auto& x : tk::presets()[(size_t) i].v) { const int d = tk::defIndex (x.first); ids &= d >= 0 && x.second >= tk::defs()[(size_t) std::max (0, d)].lo && x.second <= tk::defs()[(size_t) std::max (0, d)].hi; }
            const auto msg = q.applyPreset (i); q.syncFx (false); auto a = render (q, 0.6, q.apvts.getRawParameterValue ("sliceMode")->load() > 0.5f ? 36 : 57);
            bool fin = true; for (int c = 0; c < 2; ++c) for (int k = 0; k < a.getNumSamples(); ++k) fin &= std::isfinite (a.getSample (c, k));
            const float pk = a.getMagnitude (0, 0, a.getNumSamples()); check (ids && fin && pk > 0.02f && pk < 1.5f, msg + " (" + juce::String (pk, 2) + ")");
        }
        q.applyPreset (0);
        { q.loadSampleData (D, D, 1, 48000.0, "drum loop test"); put ("mode", tk::emGrain); put ("sliceMode", tk::slHits); put ("seqOn", 1); snap ("ui_grain.png"); put ("seqOn", 0); }
        // --- v0.4.0
        {
            TaikinaProcessor w; w.prepareToPlay (48000.0, 512); w.loadSampleData (D, D, 1, 48000.0, "drum loop test");
            auto wv = [&] (const char* id) { return w.apvts.getRawParameterValue (id)->load(); };
            auto wp = [&] (const char* id, float v) { auto* a2 = w.apvts.getParameter (id); a2->setValueNotifyingHost (a2->convertTo0to1 (v)); };
            auto pump = [&] { juce::Thread::sleep (60); w.pollNow(); w.pollNow(); };
            check (wv ("filterOn") < 0.5f, "uusi instanssi: FILTER OFF");
            pump(); wp ("cutoff", 2000.0f); pump();
            check (wv ("filterOn") > 0.5f, "suotimen säätöön koskeminen kytkee FILTERin päälle");
            w.applyPreset (0); pump(); check (wv ("filterOn") < 0.5f, "INIT: FILTER OFF pysyy");
            w.mutate (0.25f); pump(); check (wv ("filterOn") < 0.5f && w.canUndo(), "MUTATE ei kytke suodinta"); w.undo();
            {   // vanha projekti (ei filterOn-arvoa): suodin pysyy päällä kuten ennen
                juce::MemoryBlock mb; w.getStateInformation (mb);
                auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
                for (auto* c = xml->getFirstChildElement(); c != nullptr; c = c->getNextElement()) if (c->getStringAttribute ("id") == "filterOn") { xml->removeChildElement (c, true); break; }
                juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
                TaikinaProcessor o; o.setStateInformation (old.getData(), (int) old.getSize());
                TaikinaProcessor n2; n2.setStateInformation (mb.getData(), (int) mb.getSize());
                check (o.apvts.getRawParameterValue ("filterOn")->load() > 0.5f && n2.apvts.getRawParameterValue ("filterOn")->load() < 0.5f, "vanha projekti: FILTER ON, uusi: tallennettu arvo");
            }
            // taustatyö: paluu heti, tulos ajastimesta
            const int n0 = w.currentSample()->length; const int jv = w.jobVersion.load();
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); const auto m1 = w.edit (TaikinaProcessor::edExtreme8, true); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            check (m1.startsWith ("WORKING") && w.busy() && w.edit (TaikinaProcessor::edReverse, true).startsWith ("BUSY") && w.currentSample()->length == n0, "EXTREME x8 taustalla: paluu " + juce::String (took, 1) + " ms, " + m1);
            for (int i = 0; i < 60 && w.busy(); ++i) pump();
            check (! w.busy() && w.jobVersion.load() == jv + 1 && w.currentSample()->length == n0 * 8 && w.jobMsg.startsWith ("EXTREME") && w.canUndo(), "valmis: " + w.jobMsg);
            w.undo(); check (w.currentSample()->length == n0, "UNDO taustatyön jälkeen");
            const auto m2 = w.resample (1.0, false, true); for (int i = 0; i < 60 && w.busy(); ++i) pump();
            check (m2.startsWith ("WORKING") && w.jobMsg.startsWith ("RESAMPLED"), "RESAMPLE taustalla: " + w.jobMsg); w.undo();
            { TaikinaProcessor z; z.prepareToPlay (48000.0, 512); z.loadSampleData (D, D, 1, 48000.0, "x"); z.edit (TaikinaProcessor::edExtreme16, true); }   // tuhotaan kesken työn: ei saa jäädä jumiin
            check (true, "prosessorin tuhoaminen kesken taustatyön");
            // EXPORT SLICES
            const auto ex = w.exportSlices(); const juce::File dir (ex.fromFirstOccurrenceOf ("): ", false, false));
            const auto wavs = dir.findChildFiles (juce::File::findFiles, false, "*.wav"); const auto mids = dir.findChildFiles (juce::File::findFiles, false, "*.mid");
            int notes = 0; double firstGap = 0;
            if (mids.size() == 1) { juce::FileInputStream is (mids[0]); juce::MidiFile mf; if (mf.readFrom (is) && mf.getNumTracks() > 0) { double prev = -1; for (auto* e2 : *mf.getTrack (0)) if (e2->message.isNoteOn()) { if (notes == 1) firstGap = (e2->message.getTimeStamp() - prev) / mf.getTimeFormat(); prev = e2->message.getTimeStamp(); ++notes; } } }
            check (wavs.size() == w.sliceCount() + (w.sliceCount() == 0 ? 8 : 0) && wavs.size() == 8 && notes == 8 && std::abs (firstGap - 0.5) < 0.01, ex + " (" + juce::String (wavs.size()) + " wav, " + juce::String (notes) + " nuottia, 1. väli " + juce::String (firstGap, 3) + " iskua)");
            dir.deleteRecursively();
            // äänitys sisääntulosta
            check (w.toggleRecord().startsWith ("REC ARMED") && w.recState.load() == 1, "REC virittyy");
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer mid;
            for (int blk = 0; blk < 120; ++blk)
            {
                for (int i = 0; i < 512; ++i) { const int t = blk * 512 + i; const float v = blk < 20 ? 0.0f : 0.5f * std::sin (0.05f * (float) t); buf.setSample (0, i, v); buf.setSample (1, i, 0.5f * v); }
                w.processBlock (buf, mid);
            }
            check (w.recState.load() == 2 && std::abs (w.recSeconds() - 100 * 512 / 48000.0) < 0.02 && buf.getMagnitude (0, 0, 512) == 0.0f, "REC alkaa signaalista: " + juce::String (w.recSeconds(), 2) + " s, sisääntulo ei vuoda ulos");
            w.toggleRecord(); pump();
            check (w.recState.load() == 0 && w.currentSample()->name == "rec 001" && w.currentSample()->channels == 2 && std::abs (w.currentSample()->length - 100 * 512) < 2 && w.jobMsg.startsWith ("RECORDED"), "STOP: " + w.jobMsg);
            { juce::MemoryBlock mb; w.getStateInformation (mb); TaikinaProcessor r2; r2.setStateInformation (mb.getData(), (int) mb.getSize()); check (r2.currentSample() && r2.currentSample()->name == "rec 001", "äänitys tallentuu projektiin"); }
            w.undo(); check (w.currentSample()->name == "drum loop test", "UNDO palauttaa samplen äänityksen jälkeen");
        }
        put ("filterOn", 1); put ("cutoff", 900.0f); put ("mode", tk::emGrain); put ("grFb", 0.8f); put ("grFbFilt", 1); snap ("ui_filter.png"); put ("grFb", 0); put ("grFbFilt", 0); put ("filterOn", 0);
        q.setTheme (4); put ("mode", tk::emCyclic); put ("sliceMode", tk::slGrid); snap ("ui_cyclic.png"); q.setTheme (0);
    }
    std::printf ("%d virhettä\n", fails);
    return fails;
}
