#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Taikina"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; o.folderName = "Taikina";
    return o;
}

TaikinaProcessor::TaikinaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", tk::createLayout()),
      engine (std::make_unique<tk::Engine>())
{
    for (const auto& d : tk::defs()) raw.push_back (apvts.getRawParameterValue (d.id));
    for (int k = 0; k < tk::kLfos; ++k)   // oletuskuvio: nouseva porras (kuulee heti, mitä STEP SEQ tekee)
        for (int i = 0; i < tk::kSteps; ++i) steps[(size_t) k][(size_t) i].store ((i % 4) / 1.5f - 1.0f);
    formats.registerBasicFormats();
    juce::PropertiesFile pf (settingsOptions());
    themeIdx = pf.getIntValue ("theme", 0);
    startTimer (100);
}
TaikinaProcessor::~TaikinaProcessor() { stopTimer(); }

void TaikinaProcessor::setTheme (int t)
{
    themeIdx = juce::jlimit (0, kh::ui::numThemes() - 1, t);
    juce::PropertiesFile pf (settingsOptions());
    pf.setValue ("theme", themeIdx); pf.saveIfNeeded();
}

bool TaikinaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void TaikinaProcessor::prepareToPlay (double sampleRate, int)
{
    engine->setParams (readParams());
    engine->prepare (sampleRate);
    safety.prepare (sampleRate);
    rate = sampleRate;
    syncFx (true);
    prepared = true;
}

tk::Params TaikinaProcessor::readParams() const
{
    tk::Params p;
    const auto& d = tk::defs();
    for (size_t i = 0; i < d.size(); ++i) d[i].set (p, raw[i]->load());
    return p;
}
tk::FlattenOpts TaikinaProcessor::flattenOpts() const
{
    tk::FlattenOpts o;
    o.on = apvts.getRawParameterValue ("flatOn")->load() > 0.5f;
    o.amount = apvts.getRawParameterValue ("flatAmt")->load();
    o.keepAttackMs = apvts.getRawParameterValue ("flatAtk")->load();
    return o;
}

void TaikinaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (! prepared || buffer.getNumChannels() < 2) return;
    if (auto* s = pending.load(); s != active) { active = s; engine->setSample (s); }
    engine->setParams (readParams());
    for (int k = 0; k < tk::kLfos; ++k)
        for (int i = 0; i < tk::kSteps; ++i) engine->steps (k).setStep (i, steps[(size_t) k][(size_t) i].load (std::memory_order_relaxed));
    tk::FxCtx fxCtx;
    {
        double bpm = 120.0, ppq = 0.0; bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                if (auto q = pos->getPpqPosition()) ppq = *q;
                playing = pos->getIsPlaying();
            }
        engine->setTransport (bpm, ppq, playing);
        fxCtx.bpm = bpm; fxCtx.ppq = playing ? ppq : -1.0;
    }
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    const int total = buffer.getNumSamples();
    int cursor = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, total, meta.samplePosition);
        if (at > cursor) { engine->render (L + cursor, R + cursor, at - cursor); cursor = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) engine->noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) engine->noteOff (m.getNoteNumber());
        else if (m.isPitchWheel()) engine->pitchBend ((m.getPitchWheelValue() - 8192) / 8192.0);
        else if (m.isControllerOfType (1)) engine->modWheel (m.getControllerValue() / 127.0);
        else if (m.isChannelPressure()) engine->aftertouch (m.getChannelPressureValue() / 127.0);
        else if (m.isAftertouch()) engine->polyPressure (m.getNoteNumber(), m.getAfterTouchValue() / 127.0);
        else if (m.isSustainPedalOn()) engine->sustainPedal (true);
        else if (m.isSustainPedalOff()) engine->sustainPedal (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine->allNotesOff (m.isAllSoundOff());
    }
    if (cursor < total) engine->render (L + cursor, R + cursor, total - cursor);
    // efektipaikat sarjassa (matriisin FX-kohteet: globaalit lähteet)
    {
        const tk::Params& pr = engine->getParams();
        double fm[tk::kFxSlots * 2]; engine->fxMods (fm);
        for (int k = 0; k < tk::kFxSlots; ++k)
        {
            auto& sl = fx[(size_t) k];
            const int v = sl.version.load (std::memory_order_acquire);
            if (v != sl.seen) { sl.seen = v; sl.active = sl.pending.load (std::memory_order_acquire); }
            if (sl.active == nullptr || sl.active->type != pr.fx[(size_t) k].type) continue;
            tk::FxP fp = pr.fx[(size_t) k];
            fp.a = (float) juce::jlimit (0.0, 1.0, fp.a + fm[2 * k]); fp.mix = (float) juce::jlimit (0.0, 1.0, fp.mix + fm[2 * k + 1]);
            sl.active->set (fp, fxCtx);
            sl.active->process (L, R, total, fxCtx);
        }
    }
    voicesLit.store (engine->activeVoices());
    for (int k = 0; k < tk::kLfos; ++k) { lfoShown[k].store ((float) engine->lfoValue (k), std::memory_order_relaxed); lfoPhaseShown[k].store ((float) engine->lfoPhase (k), std::memory_order_relaxed); }
    safety.process (L, R, total);   // kuulon turvaketju: aina viimeisenä
}

// ---------------------------------------------------------------------------
bool TaikinaProcessor::loadSample (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> rd (formats.createReaderFor (f));
    if (rd == nullptr) { lastError = "CANNOT READ " + f.getFileName(); return false; }
    const auto maxLen = (juce::int64) (rd->sampleRate * 600.0);   // enintään 10 min
    const int n = (int) juce::jmin (rd->lengthInSamples, maxLen);
    if (n <= 0) { lastError = "EMPTY FILE"; return false; }
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, rd->numChannels), n);
    rd->read (&b, 0, n, 0, true, b.getNumChannels() > 1);
    std::vector<float> L (b.getReadPointer (0), b.getReadPointer (0) + n);
    std::vector<float> R = b.getNumChannels() > 1 ? std::vector<float> (b.getReadPointer (1), b.getReadPointer (1) + n) : L;
    samplePath = f;
    return loadSampleData (std::move (L), std::move (R), b.getNumChannels(), rd->sampleRate, f.getFileNameWithoutExtension());
}

bool TaikinaProcessor::loadSampleData (std::vector<float> L, std::vector<float> R, int channels, double rate, const juce::String& name)
{
    origL = std::move (L); origR = std::move (R); origCh = channels; origRate = rate; origName = name; origRootHz = -1.0;
    builtWith = flattenOpts();
    auto s = tk::build (origL, origR, origCh, origRate, name.toStdString(), builtWith, -1.0);
    origRootHz = s->rootHz;
    publish (s);
    lastError.clear();
    return true;
}

void TaikinaProcessor::publish (std::shared_ptr<tk::Sample> s)
{
    if (published) keep.push_back (published);
    while (keep.size() > 3) keep.pop_front();   // äänisäie vaihtaa seuraavassa lohkossa: kolme vanhaa riittää varmasti
    published = std::move (s);
    pending.store (published.get());
    sampleVersion.fetch_add (1);
}

void TaikinaProcessor::rebuildNow()
{
    if (origL.empty()) return;
    builtWith = flattenOpts();
    publish (tk::build (origL, origR, origCh, origRate, origName.toStdString(), builtWith, origRootHz));
}

void TaikinaProcessor::syncFx (bool force)
{
    const auto now = juce::Time::getMillisecondCounter();
    for (int k = 0; k < tk::kFxSlots; ++k)
    {
        auto& sl = fx[(size_t) k];
        const int t = juce::roundToInt (apvts.getRawParameterValue ("fx" + juce::String (k + 1) + "type")->load());
        if (! force && t == sl.builtType) continue;
        sl.builtType = t;
        auto u = tk::makeFx (t, rate, (uint32_t) (k + 1));
        if (sl.owned) fxGrave.emplace_back (std::move (sl.owned), now);
        sl.owned = std::move (u);
        sl.pending.store (sl.owned.get(), std::memory_order_release);
        sl.version.fetch_add (1, std::memory_order_acq_rel);
    }
    while (! fxGrave.empty() && now - fxGrave.front().second > 1000) fxGrave.pop_front();
}

void TaikinaProcessor::swapFx (int a, int b)
{
    if (a < 0 || b < 0 || a >= tk::kFxSlots || b >= tk::kFxSlots || a == b) return;
    for (auto* suf : { "type", "a", "b", "c", "mix" })
    {
        auto* pa = apvts.getParameter ("fx" + juce::String (a + 1) + suf);
        auto* pb = apvts.getParameter ("fx" + juce::String (b + 1) + suf);
        const float va = pa->getValue(), vb = pb->getValue();
        pa->beginChangeGesture(); pa->setValueNotifyingHost (vb); pa->endChangeGesture();
        pb->beginChangeGesture(); pb->setValueNotifyingHost (va); pb->endChangeGesture();
    }
    syncFx (false);
}

void TaikinaProcessor::timerCallback()
{
    if (prepared) syncFx (false);
    // FLATTEN-säätimet: rakennetaan uudelleen, kun arvo on pysynyt 250 ms (vedettäessä ei joka liikkeellä)
    const auto o = flattenOpts();
    const bool changed = o.on != builtWith.on || (o.on && (std::abs (o.amount - builtWith.amount) > 1e-4 || std::abs (o.keepAttackMs - builtWith.keepAttackMs) > 0.01));
    const auto now = juce::Time::getMillisecondCounter();
    if (! changed) { flatChangedAt = 0; return; }
    if (flatChangedAt == 0) { flatChangedAt = now; return; }
    if (now - flatChangedAt >= 250) { flatChangedAt = 0; rebuildNow(); }
}

juce::String TaikinaProcessor::autoLoop()
{
    if (! published) return "NO SAMPLE";
    const auto& s = *published;
    const float a = apvts.getRawParameterValue ("loopStart")->load(), b = apvts.getRawParameterValue ("loopEnd")->load();
    const auto lp = tk::findLoop (s, (int) (std::min (a, b) * s.length), (int) (std::max (a, b) * s.length));
    auto setP = [this] (const char* id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setP ("loopStart", (float) lp.start / (float) s.length);
    setP ("loopEnd", (float) lp.end / (float) s.length);
    if (apvts.getRawParameterValue ("loopMode")->load() < 0.5f) setP ("loopMode", 1.0f);
    const double ms = (lp.end - lp.start) * 1000.0 / s.rate;
    return "AUTO LOOP: " + juce::String (ms, 1) + " ms, match " + juce::String (juce::roundToInt (juce::jmax (0.0, lp.score) * 100.0)) + " %"
         + (s.rootHz > 20.0 ? "  (" + juce::String (juce::roundToInt ((lp.end - lp.start) * s.rootHz / s.rate)) + " periods)" : juce::String());
}

void TaikinaProcessor::randomizeSteps (int lfo, int quant)
{
    kfx::Askeleet a;
    for (int i = 0; i < tk::kSteps; ++i) a.setStep (i, steps[(size_t) lfo][(size_t) i].load());
    a.randomize ((uint32_t) juce::Random::getSystemRandom().nextInt(), 1.0, quant);
    for (int i = 0; i < tk::kSteps; ++i) steps[(size_t) lfo][(size_t) i].store ((float) a.step (i));
}

// ---------------------------------------------------------------------------
juce::AudioProcessorEditor* TaikinaProcessor::createEditor() { return new TaikinaEditor (*this); }

void TaikinaProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("samplePath", samplePath.getFullPathName(), nullptr);
    for (int k = 0; k < tk::kLfos; ++k)
    {
        juce::StringArray v;
        for (int i = 0; i < tk::kSteps; ++i) v.add (juce::String (steps[(size_t) k][(size_t) i].load(), 3));
        state.setProperty ("steps" + juce::String (k + 1), v.joinIntoString (" "), nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void TaikinaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            for (int k = 0; k < tk::kLfos; ++k)
                if (tree.hasProperty ("steps" + juce::String (k + 1)))
                {
                    const auto v = juce::StringArray::fromTokens (tree.getProperty ("steps" + juce::String (k + 1)).toString(), " ", "");
                    for (int i = 0; i < tk::kSteps && i < v.size(); ++i) steps[(size_t) k][(size_t) i].store (juce::jlimit (-1.0f, 1.0f, v[i].getFloatValue()));
                }
            const juce::File f (tree.getProperty ("samplePath", "").toString());
            if (f.existsAsFile()) loadSample (f);
            else if (f.getFullPathName().isNotEmpty()) lastError = "SAMPLE NOT FOUND: " + f.getFullPathName();
        }
}

#ifndef TK_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TaikinaProcessor(); }
#endif
