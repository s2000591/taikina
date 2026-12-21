#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Muokkaus.h"
#include "Presets.h"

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
    for (auto& v : warpSpd) v.store (1.0f);
    { static const int pat[16] = { 0, 1, 2, 3, 0, 1, 6, 3, 0, 5, 2, 3, 4, 3, 2, 7 }; for (int i = 0; i < tk::kSeqSteps; ++i) { seqSlice[(size_t) i].store (pat[i % 16]); seqRev[(size_t) i].store (false); } }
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
    p.warp = warp();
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
    engine->setSampleB (pendingB.load());
    for (int i = 0; i < tk::kSeqSteps; ++i) engine->setSeqStep (i, seqSlice[(size_t) i].load (std::memory_order_relaxed), seqRev[(size_t) i].load (std::memory_order_relaxed));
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
        engine->setTransport (bpm, ppq, playing); shownBpm.store (bpm, std::memory_order_relaxed);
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
    voicesLit.store (engine->activeVoices()); playPos.store ((float) engine->playPos(), std::memory_order_relaxed); seqShown.store (engine->seqStep(), std::memory_order_relaxed);
    for (int k = 0; k < tk::kLfos; ++k) { lfoShown[k].store ((float) engine->lfoValue (k), std::memory_order_relaxed); lfoPhaseShown[k].store ((float) engine->lfoPhase (k), std::memory_order_relaxed); }
    safety.process (L, R, total);   // kuulon turvaketju: aina viimeisenä
}

// ---------------------------------------------------------------------------
bool TaikinaProcessor::readFile (const juce::File& f, Raw& o)
{
    std::unique_ptr<juce::AudioFormatReader> rd (formats.createReaderFor (f));
    if (rd == nullptr) { lastError = "CANNOT READ " + f.getFileName(); return false; }
    const auto maxLen = (juce::int64) (rd->sampleRate * 600.0);   // enintään 10 min
    const int n = (int) juce::jmin (rd->lengthInSamples, maxLen);
    if (n <= 0) { lastError = "EMPTY FILE"; return false; }
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, rd->numChannels), n);
    rd->read (&b, 0, n, 0, true, b.getNumChannels() > 1);
    o.ch = b.getNumChannels(); o.rate = rd->sampleRate; o.name = f.getFileNameWithoutExtension(); o.path = f; o.edited = false; o.rootHz = -1.0;
    o.L.assign (b.getReadPointer (0), b.getReadPointer (0) + n);
    o.R.assign (b.getReadPointer (o.ch - 1), b.getReadPointer (o.ch - 1) + n);
    return true;
}
bool TaikinaProcessor::loadSample (const juce::File& f)
{
    Raw r;
    if (! readFile (f, r)) return false;
    samplePath = f;
    return loadSampleData (std::move (r.L), std::move (r.R), r.ch, r.rate, r.name);
}

// ---------------------------------------------------------------------------
// sample B, WARP, SLICE-kuvio, presetit
void TaikinaProcessor::setB (std::shared_ptr<const Raw> r)
{
    rawB = std::move (r);
    if (publishedB) keepB.push_back (publishedB);
    while (keepB.size() > 3) keepB.pop_front();
    publishedB = rawB ? tk::build (rawB->L, rawB->R, rawB->ch, rawB->rate, rawB->name.toStdString(), {}, rawB->rootHz) : nullptr;
    pendingB.store (publishedB.get());
    sampleVersion.fetch_add (1);
}
bool TaikinaProcessor::loadSampleB (const juce::File& f)
{
    auto r = std::make_shared<Raw>();
    if (! readFile (f, *r)) return false;
    setB (std::move (r));
    return true;
}
juce::String TaikinaProcessor::copyToB()
{
    if (origL.empty()) return "NO SAMPLE";
    setB (std::make_shared<Raw> (Raw { origL, origR, origCh, origRate, origRootHz, origName, edited, samplePath }));
    return "SAMPLE B: " + origName;
}
juce::String TaikinaProcessor::swapAB()
{
    if (origL.empty() || ! rawB) return "SWAP NEEDS BOTH SAMPLES (LOAD B FIRST)";
    pushUndo();
    auto a = std::make_shared<Raw> (Raw { origL, origR, origCh, origRate, origRootHz, origName, edited, samplePath });
    const auto b = rawB;
    samplePath = b->path;
    setOriginal (b->L, b->R, b->ch, b->rate, b->rootHz, b->name, b->edited);
    setB (std::move (a));
    return "SWAPPED: A = " + origName + ", B = " + rawB->name;
}
tk::Warp TaikinaProcessor::warp() const
{
    tk::Warp w; w.n = juce::jlimit (0, tk::kWarp, warpN.load());
    for (int i = 0; i < w.n; ++i) w.pos[(size_t) i] = warpPos[(size_t) i].load (std::memory_order_relaxed);
    for (int i = 0; i <= w.n; ++i) w.spd[(size_t) i] = warpSpd[(size_t) i].load (std::memory_order_relaxed);
    return w;
}
void TaikinaProcessor::setWarp (const tk::Warp& w)
{
    const int n = juce::jlimit (0, tk::kWarp, w.n);
    for (int i = 0; i < n; ++i) warpPos[(size_t) i].store (w.pos[(size_t) i]);
    for (int i = 0; i <= n; ++i) warpSpd[(size_t) i].store (w.spd[(size_t) i]);
    warpN.store (n);
}
int TaikinaProcessor::sliceCount() const
{
    if (! published) return 0;
    const auto p = readParams(); std::array<double, tk::kMaxSlices + 1> o {};
    return tk::slices (p, *published, std::min (p.start, p.end) * published->length, std::max (p.start, p.end) * published->length, o);
}
void TaikinaProcessor::writeExtras (juce::ValueTree& t) const
{
    for (int k = 0; k < tk::kLfos; ++k)
    {
        juce::StringArray v; for (int i = 0; i < tk::kSteps; ++i) v.add (juce::String (steps[(size_t) k][(size_t) i].load(), 3));
        t.setProperty ("steps" + juce::String (k + 1), v.joinIntoString (" "), nullptr);
    }
    const auto w = warp(); juce::StringArray a, b, c;
    for (int i = 0; i < w.n; ++i) a.add (juce::String (w.pos[(size_t) i], 6));
    for (int i = 0; i <= w.n; ++i) b.add (juce::String (w.spd[(size_t) i], 4));
    for (int i = 0; i < tk::kSeqSteps; ++i) c.add (juce::String (seqSlice[(size_t) i].load()) + (seqRev[(size_t) i].load() ? "r" : ""));
    t.setProperty ("warpPos", a.joinIntoString (" "), nullptr); t.setProperty ("warpSpd", b.joinIntoString (" "), nullptr); t.setProperty ("pattern", c.joinIntoString (" "), nullptr);
}
void TaikinaProcessor::readExtras (const juce::ValueTree& t)
{
    auto list = [&] (const juce::String& id) { return juce::StringArray::fromTokens (t.getProperty (id, "").toString(), " ", ""); };
    for (int k = 0; k < tk::kLfos; ++k)
    {
        const auto v = list ("steps" + juce::String (k + 1));
        for (int i = 0; i < tk::kSteps && i < v.size(); ++i) steps[(size_t) k][(size_t) i].store (juce::jlimit (-1.0f, 1.0f, v[i].getFloatValue()));
    }
    tk::Warp w; const auto a = list ("warpPos"), b = list ("warpSpd");
    float last = 0.0f;
    for (int i = 0; i < a.size() && w.n < tk::kWarp; ++i) { last = juce::jlimit (last, 1.0f, a[i].getFloatValue()); w.pos[(size_t) w.n++] = last; }
    for (int i = 0; i <= w.n && i < b.size(); ++i) w.spd[(size_t) i] = juce::jlimit (0.1f, 8.0f, b[i].getFloatValue());
    setWarp (w);
    const auto c = list ("pattern");
    for (int i = 0; i < tk::kSeqSteps && i < c.size(); ++i) { seqSlice[(size_t) i].store (juce::jlimit (-2, tk::kMaxSlices - 1, c[i].getIntValue())); seqRev[(size_t) i].store (c[i].endsWith ("r")); }
}
bool TaikinaProcessor::loadSampleData (std::vector<float> L, std::vector<float> R, int channels, double rate, const juce::String& name)
{
    setOriginal (std::move (L), std::move (R), channels, rate, -1.0, name, false);
    undos.clear();   // uusi sample: vanhan muokkaushistoria ei koske sitä
    lastError.clear();
    return true;
}

void TaikinaProcessor::setOriginal (std::vector<float> L, std::vector<float> R, int ch, double sr, double rootHz, const juce::String& name, bool isEdited)
{
    origL = std::move (L); origR = std::move (R); origCh = ch; origRate = sr; origName = name; edited = isEdited; ++origVersion;
    builtWith = flattenOpts();
    auto s = tk::build (origL, origR, origCh, origRate, name.toStdString(), builtWith, rootHz);
    origRootHz = s->rootHz;
    publish (s);
}

// ---------------------------------------------------------------------------
// EDIT
void TaikinaProcessor::pushUndo()
{
    Undo u { origL, origR, origCh, origRate, origRootHz, origName, edited, samplePath, rawB, apvts.copyState() };
    writeExtras (u.state);
    undos.push_back (std::move (u));
    // enintään 8 askelta ja noin 400 Mt (viimeisin säilyy aina)
    auto bytes = [this] { size_t b = 0; for (auto& x : undos) b += (x.L.size() + x.R.size()) * sizeof (float); return b; };
    while (undos.size() > 1 && (undos.size() > 8 || bytes() > (size_t) 400000000)) undos.pop_front();
}
juce::String TaikinaProcessor::undo()
{
    if (undos.empty()) return "NOTHING TO UNDO";
    Undo u = std::move (undos.back()); undos.pop_back();
    apvts.replaceState (u.state);
    readExtras (u.state);
    samplePath = u.path;
    if (u.b != rawB) setB (u.b);
    setOriginal (std::move (u.L), std::move (u.R), u.ch, u.rate, u.rootHz, u.name, u.edited);
    return "UNDO: " + origName;
}
static void setParam (juce::AudioProcessorValueTreeState& a, const juce::String& id, float v)
{
    auto* p = a.getParameter (id);
    const float n = p->convertTo0to1 (v);
    if (std::abs (p->getValue() - n) < 1e-6f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}
juce::String TaikinaProcessor::applyPreset (int index)
{
    const auto& all = tk::presets();
    if (index < 0 || index >= (int) all.size()) return {};
    pushUndo();
    const auto& ps = all[(size_t) index];
    for (const auto& d : tk::defs())
    {
        bool keep = false; for (auto* k : tk::presetKeeps()) keep |= juce::String (k) == d.id;
        float v = d.def; bool named = false;
        for (const auto& x : ps.v) if (juce::String (x.first) == d.id) { v = x.second; named = true; }
        if (named || ! keep) setParam (apvts, d.id, v);
    }
    return "PRESET: " + juce::String (ps.name);
}
juce::String TaikinaProcessor::edit (EditOp op)
{
    if (origL.empty()) return "NO SAMPLE";
    using namespace tk::edit;
    const auto n = (double) origL.size();
    const float s0 = apvts.getRawParameterValue ("start")->load(), e0 = apvts.getRawParameterValue ("end")->load();
    const float ls = apvts.getRawParameterValue ("loopStart")->load(), le = apvts.getRawParameterValue ("loopEnd")->load();
    const double a = std::min (s0, e0) * n, b = std::max (s0, e0) * n;
    if (op == edCrop && (b - a < 64.0 || b - a > n - 1.0)) return b - a < 64.0 ? "CROP: RANGE S - E IS TOO SHORT" : "CROP: MOVE S OR E FIRST";
    const bool extremeOp = op >= edExtreme4 && op <= edExtreme16, specOp = op >= edKeepTone;
    const double factor = op == edExtreme4 ? 4.0 : op == edExtreme8 ? 8.0 : 16.0;
    if ((extremeOp || specOp || op == edSeamless) && n < 2048) return "SAMPLE IS TOO SHORT";
    if (extremeOp && n / origRate >= 179.0) return "SAMPLE IS ALREADY OVER 3 MIN";
    pushUndo();
    auto L = origL, R = origR; int ch = origCh; double root = origRootHz; juce::String msg;
    switch (op)
    {
        case edCrop: crop (L, R, (int) a, (int) b); msg = "CROP"; break;
        case edTrim: trim (L, R, origRate); msg = "TRIM SILENCE"; break;
        case edNormalize: normalize (L, R); msg = "NORMALIZE"; break;
        case edFade: fade (L, R, (int) (0.005 * origRate), (int) (0.05 * origRate)); msg = "FADE EDGES"; break;
        case edReverse: reverse (L, R); msg = "REVERSE"; break;
        case edSeamless: seamless (L, R); msg = "SEAMLESS LOOP"; break;
        case edKeepTone: spectralEdit (L, R, Spec::keepTone); msg = "KEEP TONE"; break;
        case edKeepHits: spectralEdit (L, R, Spec::keepHits); msg = "KEEP HITS"; break;
        case edGate: spectralEdit (L, R, Spec::gate); msg = "SPECTRAL GATE"; break;
        case edBlur: spectralEdit (L, R, Spec::blur); msg = "SPECTRAL BLUR"; break;
        default: extreme (L, R, origRate, factor); ch = 2; msg = "EXTREME STRETCH x" + juce::String ((int) factor); break;
    }
    // kohdat seuraavat dataa
    const double m = (double) L.size();
    if (auto w = warp(); w.n > 0)
    {
        tk::Warp o;
        if (op == edCrop)   // merkit rajatulla alueella säilyvät omilla kohdillaan
        {
            o.spd[0] = (float) w.at (a / n);
            for (int i = 0; i < w.n; ++i) if (const double q = (w.pos[(size_t) i] * n - a) / m; q > 0.0 && q < 1.0) { o.pos[(size_t) o.n++] = (float) q; o.spd[(size_t) o.n] = w.spd[(size_t) i + 1]; }
            setWarp (o);
        }
        else if (op == edReverse) { o.n = w.n; for (int i = 0; i < w.n; ++i) o.pos[(size_t) i] = 1.0f - w.pos[(size_t) (w.n - 1 - i)]; for (int i = 0; i <= w.n; ++i) o.spd[(size_t) i] = w.spd[(size_t) (w.n - i)]; setWarp (o); }
        else if (op == edTrim || op == edSeamless) setWarp (o);
    }
    if (op == edCrop)
    {
        setParam (apvts, "start", 0.0f); setParam (apvts, "end", 1.0f);
        setParam (apvts, "loopStart", (float) juce::jlimit (0.0, 1.0, (ls * n - a) / m)); setParam (apvts, "loopEnd", (float) juce::jlimit (0.0, 1.0, (le * n - a) / m));
    }
    else if (op == edReverse)
    {
        setParam (apvts, "start", 1.0f - std::max (s0, e0)); setParam (apvts, "end", 1.0f - std::min (s0, e0));
        setParam (apvts, "loopStart", 1.0f - std::max (ls, le)); setParam (apvts, "loopEnd", 1.0f - std::min (ls, le));
    }
    else if (op == edTrim) { setParam (apvts, "start", 0.0f); setParam (apvts, "end", 1.0f); }
    else if (op == edSeamless)
    {
        setParam (apvts, "start", 0.0f); setParam (apvts, "end", 1.0f); setParam (apvts, "loopStart", 0.0f); setParam (apvts, "loopEnd", 1.0f);
        setParam (apvts, "xfade", 0.0f); setParam (apvts, "loopMode", 1.0f);
    }
    setOriginal (std::move (L), std::move (R), ch, origRate, root, origName, true);
    return msg + ": " + juce::String (m / origRate, 2) + " s";
}

juce::String TaikinaProcessor::resample (double holdSec, bool withFx)
{
    if (! published) return "NO SAMPLE";
    const double sr = prepared ? rate : 48000.0;
    auto p = readParams();
    const bool pattern = p.seqOn && p.sliceMode != tk::slOff;   // kuvio äänitetään sellaisenaan, muuten koko sample yhtenä nuottina
    if (! pattern) p.sliceMode = tk::slOff;
    const int note = pattern ? p.sliceKey : juce::jlimit (0, 127, p.autoRoot ? juce::roundToInt (published->rootNote) : p.root);
    auto e = std::make_unique<tk::Engine>();
    e->prepare (sr); e->setSample (published.get()); e->setSampleB (publishedB.get()); e->setParams (p);
    for (int i = 0; i < tk::kSeqSteps; ++i) e->setSeqStep (i, seqSlice[(size_t) i].load(), seqRev[(size_t) i].load());
    for (int k = 0; k < tk::kLfos; ++k) for (int i = 0; i < tk::kSteps; ++i) e->steps (k).setStep (i, steps[(size_t) k][(size_t) i].load());
    std::array<std::unique_ptr<tk::FxUnit>, tk::kFxSlots> units;
    if (withFx) for (int k = 0; k < tk::kFxSlots; ++k) units[(size_t) k] = tk::makeFx (p.fx[(size_t) k].type, sr, (uint32_t) (k + 1));
    const double bpm = shownBpm.load();
    e->setTransport (bpm, 0.0, false);
    constexpr int bs = 256;
    const int hold = (int) (holdSec * sr), maxLen = hold + (int) (12.0 * sr);
    std::vector<float> L, R; L.reserve ((size_t) maxLen); R.reserve ((size_t) maxLen);
    std::array<float, bs> l, r;
    e->noteOn (note, 1.0f);
    float pk = 0.0f; int quiet = 0;
    for (int at = 0; at < maxLen; at += bs)
    {
        if (at >= hold && at < hold + bs) e->noteOff (note);
        l.fill (0.0f); r.fill (0.0f);
        e->render (l.data(), r.data(), bs);
        double fm[tk::kFxSlots * 2]; e->fxMods (fm);
        tk::FxCtx c; c.bpm = bpm; c.ppq = -1.0;
        for (int k = 0; k < tk::kFxSlots; ++k)
            if (auto* u = units[(size_t) k].get())
            {
                auto fp = p.fx[(size_t) k];
                fp.a = (float) juce::jlimit (0.0, 1.0, fp.a + fm[2 * k]); fp.mix = (float) juce::jlimit (0.0, 1.0, fp.mix + fm[2 * k + 1]);
                u->set (fp, c); u->process (l.data(), r.data(), bs, c);
            }
        float bp = 0.0f;
        for (int i = 0; i < bs; ++i)
        {
            if (! std::isfinite (l[(size_t) i]) || ! std::isfinite (r[(size_t) i])) l[(size_t) i] = r[(size_t) i] = 0.0f;
            bp = std::max ({ bp, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
        }
        L.insert (L.end(), l.begin(), l.end()); R.insert (R.end(), r.begin(), r.end());
        pk = std::max (pk, bp);
        quiet = bp < 0.0005f * std::max (pk, 0.001f) ? quiet + bs : 0;
        if (e->activeVoices() == 0 && quiet > (int) (0.2 * sr)) break;   // häntä loppui
    }
    if (pk < 1e-5f) return "RESAMPLE: THE SOUND IS SILENT";
    pushUndo();
    tk::edit::trim (L, R, sr, -66.0);
    tk::edit::fade (L, R, 0, (int) (0.01 * sr));
    if (pk > 0.98f) tk::edit::normalize (L, R, 0.98f);
    if (pattern) if (auto* rp = apvts.getParameter ("autoRoot")) rp->setValueNotifyingHost (1.0f);
    // säädöt soivat nyt samplessa: nollataan ne, etteivät ne vaikuta kahdesti. AUTO ROOT, ROOT, LEVEL, VOICES ja makrojen arvot jäävät.
    static const juce::StringArray keepIds { "autoRoot", "root", "interp", "level", "velAmp", "poly", "keytrack", "mac1", "mac2", "mac3", "mac4" };
    for (const auto& d : tk::defs())
    {
        const juce::String id (d.id);
        if (keepIds.contains (id) || (! withFx && id.startsWith ("fx"))) continue;
        setParam (apvts, id, id == "fx4type" ? 0.0f : d.def);
    }
    const double hz = pattern || (p.autoRoot && origRootHz <= 20.0) ? 0.0 : 440.0 * std::exp2 ((note - 69) / 12.0);
    auto nm = origName.upToLastOccurrenceOf (" R", false, false);
    const int gen = origName == nm ? 1 : origName.fromLastOccurrenceOf (" R", false, false).getIntValue() + 1;
    if (gen <= 1) nm = origName;
    setOriginal (std::move (L), std::move (R), 2, sr, hz, nm + " R" + juce::String (std::max (1, gen)), true);
    return "RESAMPLED " + juce::String ((double) origL.size() / sr, 1) + " s, controls reset (UNDO brings both back)";
}

juce::File TaikinaProcessor::exportDir() const { return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Taikina"); }
static bool writeAudio (juce::AudioFormat& fmt, std::unique_ptr<juce::OutputStream> os, const std::vector<float>& L, const std::vector<float>& R, int ch, double rate, int bits)
{
    if (os == nullptr) return false;
    auto o = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (ch).withBitsPerSample (bits);
    if (bits == 32) o = o.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto w = fmt.createWriterFor (os, o);
    if (w == nullptr) return false;
    const float* data[2] { L.data(), R.data() };
    return w->writeFromFloatArrays (data, ch, (int) L.size());
}
juce::String TaikinaProcessor::exportWav()
{
    if (! published) return "NO SAMPLE";
    const auto dir = exportDir();
    if (! dir.createDirectory()) return "CANNOT CREATE " + dir.getFullPathName();
    const auto base = juce::File::createLegalFileName (origName.isEmpty() ? juce::String ("sample") : origName).substring (0, 60);
    juce::File f; int i = 1;
    do f = dir.getChildFile (base + "_" + juce::String (i++).paddedLeft ('0', 3) + ".wav"); while (f.exists() && i < 10000);
    juce::WavAudioFormat wav;
    const auto& s = *published;   // FLATTEN mukana, kuten kuuluu
    const bool ok = writeAudio (wav, f.createOutputStream(), s.ch[0], s.ch[1], s.channels > 1 ? 2 : 1, s.rate, s.peak > 1.0f ? 32 : 24);
    return ok ? "EXPORTED " + f.getFullPathName() : "CANNOT WRITE " + f.getFullPathName();
}
juce::String TaikinaProcessor::pack (const std::vector<float>& L, const std::vector<float>& R, int ch, double sr)
{
    juce::MemoryBlock mb;
    const bool hot = tk::edit::peakOf (L, R) > 1.0f;   // yli täyden asteikon: FLAC leikkaisi
    juce::FlacAudioFormat flac; juce::WavAudioFormat wav;
    juce::AudioFormat& fmt = hot ? (juce::AudioFormat&) wav : (juce::AudioFormat&) flac;
    return writeAudio (fmt, std::make_unique<juce::MemoryOutputStream> (mb, false), L, R, ch, sr, hot ? 32 : 24) ? mb.toBase64Encoding() : juce::String();
}
bool TaikinaProcessor::unpack (const juce::String& data, Raw& o)
{
    juce::MemoryBlock mb;
    if (data.isEmpty() || ! mb.fromBase64Encoding (data)) return false;
    std::unique_ptr<juce::AudioFormatReader> rd (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (mb, false)));
    if (rd == nullptr || rd->lengthInSamples <= 0) return false;
    const int n = (int) rd->lengthInSamples; o.ch = (int) juce::jmin (2u, rd->numChannels); o.rate = rd->sampleRate;
    juce::AudioBuffer<float> b (o.ch, n);
    rd->read (&b, 0, n, 0, true, o.ch > 1);
    o.L.assign (b.getReadPointer (0), b.getReadPointer (0) + n); o.R.assign (b.getReadPointer (o.ch - 1), b.getReadPointer (o.ch - 1) + n);
    o.edited = true;
    return true;
}
const juce::String& TaikinaProcessor::embeddedAudio() const
{
    if (embeddedFor != origVersion) { embedded = pack (origL, origR, origCh, origRate); embeddedFor = origVersion; }
    return embedded;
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

static const char* const kSampleProps[] = { "sampleData", "sampleName", "sampleRootHz", "sampleBPath", "sampleBName", "sampleBRootHz", "sampleBData" };
void TaikinaProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (auto* id : kSampleProps) state.removeProperty (id, nullptr);
    state.setProperty ("samplePath", samplePath.getFullPathName(), nullptr);
    if (edited && ! origL.empty())   // muokattua versiota ei ole levyllä: se kulkee projektin mukana
    {
        state.setProperty ("sampleData", embeddedAudio(), nullptr);
        state.setProperty ("sampleName", origName, nullptr);
        state.setProperty ("sampleRootHz", origRootHz, nullptr);
    }
    if (rawB)
    {
        state.setProperty ("sampleBPath", rawB->path.getFullPathName(), nullptr); state.setProperty ("sampleBName", rawB->name, nullptr); state.setProperty ("sampleBRootHz", publishedB->rootHz, nullptr);
        if (rawB->edited || ! rawB->path.existsAsFile())
        {
            if (packedBFor != rawB) { packedB = pack (rawB->L, rawB->R, rawB->ch, rawB->rate); packedBFor = rawB; }
            state.setProperty ("sampleBData", packedB, nullptr);
        }
    }
    writeExtras (state);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void TaikinaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const auto data64 = tree.getProperty ("sampleData", "").toString(), name = tree.getProperty ("sampleName", "edited").toString();
            const double root = (double) tree.getProperty ("sampleRootHz", -1.0);
            const juce::File path (tree.getProperty ("samplePath", "").toString());
            struct { juce::String path, name, data; double root; } sampleB { tree.getProperty ("sampleBPath", "").toString(), tree.getProperty ("sampleBName", "B").toString(), tree.getProperty ("sampleBData", "").toString(), (double) tree.getProperty ("sampleBRootHz", -1.0) };
            tree = tree.createCopy(); for (auto* id : kSampleProps) tree.removeProperty (id, nullptr);
            apvts.replaceState (tree);
            readExtras (tree);
            juce::String bError;
            for (auto* id : kSampleProps) apvts.state.removeProperty (id, nullptr);   // iso data ei jää kummittelemaan säätöihin
            {
                auto b = std::make_shared<Raw>();
                const juce::File bp (sampleB.path);
                if (unpack (sampleB.data, *b)) { b->name = sampleB.name; b->path = bp; b->rootHz = sampleB.root; setB (b); }
                else if (bp.existsAsFile()) loadSampleB (bp);
                else setB (nullptr);
                if (! rawB && sampleB.path.isNotEmpty()) bError = "SAMPLE B NOT FOUND: " + sampleB.path;
            }
            if (data64.isNotEmpty())
            {
                Raw r;
                if (unpack (data64, r))
                {
                    samplePath = path; undos.clear(); lastError = bError;
                    setOriginal (std::move (r.L), std::move (r.R), r.ch, r.rate, root, name, true);
                    return;
                }
                lastError = "EDITED SAMPLE IN THE PROJECT IS BROKEN, LOADING THE ORIGINAL";
            }
            const juce::File f (tree.getProperty ("samplePath", "").toString());
            if (f.existsAsFile()) loadSample (f);
            else if (f.getFullPathName().isNotEmpty()) lastError = "SAMPLE NOT FOUND: " + f.getFullPathName();
            if (lastError.isEmpty()) lastError = bError;
        }
}

#ifndef TK_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TaikinaProcessor(); }
#endif
