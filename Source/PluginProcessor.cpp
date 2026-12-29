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
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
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
TaikinaProcessor::~TaikinaProcessor() { stopTimer(); cancelJob(); }

void TaikinaProcessor::setTheme (int t)
{
    themeIdx = juce::jlimit (0, kh::ui::numThemes() - 1, t);
    juce::PropertiesFile pf (settingsOptions());
    pf.setValue ("theme", themeIdx); pf.saveIfNeeded();
}

bool TaikinaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();   // sisääntulo vain äänitystä varten: saa puuttua
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void TaikinaProcessor::prepareToPlay (double sampleRate, int)
{
    engine->setParams (readParams());
    engine->prepare (sampleRate);
    safety.prepare (sampleRate);
    rate = sampleRate; heldN = 0;
    module.prepare (sampleRate);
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
    if (int st = recState.load (std::memory_order_relaxed); st == 1 || st == 2)   // äänitys sisääntulosta (ennen kuin puskuri tyhjennetään)
    {
        const auto in = getBusCount (true) > 0 ? getBusBuffer (buffer, true, 0) : juce::AudioBuffer<float>();
        const int nc = in.getNumChannels(), n = in.getNumSamples();
        if (nc > 0 && n > 0)
        {
            const float* a = in.getReadPointer (0); const float* b = in.getReadPointer (nc > 1 ? 1 : 0);
            if (st == 1 && std::max (in.getMagnitude (0, 0, n), in.getMagnitude (nc > 1 ? 1 : 0, 0, n)) > 0.003f) { int e = 1; if (recState.compare_exchange_strong (e, 2)) st = 2; }
            if (st == 2)
            {
                const int len = recLen.load (std::memory_order_relaxed), m = std::min (n, (int) recL.size() - len);
                if (m > 0) { std::copy (a, a + m, recL.begin() + len); std::copy (b, b + m, recR.begin() + len); recLen.store (len + m, std::memory_order_relaxed); }
                if (m < n) { int e = 2; recState.compare_exchange_strong (e, 3); }   // täynnä
            }
        }
    }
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
        if (m.isNoteOn()) { engine->noteOn (m.getNoteNumber(), m.getFloatVelocity()); held (m.getNoteNumber(), true); }
        else if (m.isNoteOff()) { engine->noteOff (m.getNoteNumber()); held (m.getNoteNumber(), false); }
        else if (m.isPitchWheel()) engine->pitchBend ((m.getPitchWheelValue() - 8192) / 8192.0);
        else if (m.isControllerOfType (1)) engine->modWheel (m.getControllerValue() / 127.0);
        else if (m.isChannelPressure()) engine->aftertouch (m.getChannelPressureValue() / 127.0);
        else if (m.isAftertouch()) engine->polyPressure (m.getNoteNumber(), m.getAfterTouchValue() / 127.0);
        else if (m.isSustainPedalOn()) engine->sustainPedal (true);
        else if (m.isSustainPedalOff()) engine->sustainPedal (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine->allNotesOff (m.isAllSoundOff()); heldN = 0; }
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
    module.process (buffer, heldNotes.data(), heldN, std::max (0.0, fxCtx.ppq), fxCtx.bpm);   // kaikki paikat pois = ääni menee läpi bittitarkasti
    voicesLit.store (engine->activeVoices()); playPos.store ((float) engine->playPos(), std::memory_order_relaxed); seqShown.store (engine->seqStep(), std::memory_order_relaxed);
    for (int k = 0; k < tk::kLfos; ++k) { lfoShown[k].store ((float) engine->lfoValue (k), std::memory_order_relaxed); lfoPhaseShown[k].store ((float) engine->lfoPhase (k), std::memory_order_relaxed); }
    safety.process (L, R, total);   // kuulon turvaketju: aina viimeisenä
}

// soivat koskettimet järjestyksessä matalimmasta (enintään 8)
void TaikinaProcessor::held (int note, bool on)
{
    int k = 0; while (k < heldN && heldNotes[(size_t) k] < note) ++k;
    const bool have = k < heldN && heldNotes[(size_t) k] == note;
    if (on && ! have && heldN < 8) { for (int i = heldN; i > k; --i) heldNotes[(size_t) i] = heldNotes[(size_t) i - 1]; heldNotes[(size_t) k] = note; ++heldN; }
    else if (! on && have) { for (int i = k; i + 1 < heldN; ++i) heldNotes[(size_t) i] = heldNotes[(size_t) i + 1]; --heldN; }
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
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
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
    cancelJob();   // uusi sample: kesken oleva muokkaus koski vanhaa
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
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
    if (undos.empty()) return "NOTHING TO UNDO";
    Undo u = std::move (undos.back()); undos.pop_back();
    apvts.replaceState (u.state);
    readExtras (u.state);
    samplePath = u.path;
    if (u.b != rawB) setB (u.b);
    setOriginal (std::move (u.L), std::move (u.R), u.ch, u.rate, u.rootHz, u.name, u.edited);
    filterSeen = filterNow();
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
    kh::ui::asetaEfektit (apvts, std::string (ps.module));   // moduuli: presetin efektit, muuten pois
    // presetti, joka säätää suodinta, myös kytkee sen päälle
    for (const auto& x : ps.v) for (auto* f : { "ftype", "cutoff", "reso", "drive", "fenv" }) if (juce::String (x.first) == f) setParam (apvts, "filterOn", 1.0f);
    for (const auto& x : ps.v) if (juce::String (x.first).endsWith ("dst") && (x.second == tk::mdCutoff || x.second == tk::mdReso || x.second == tk::mdDrive)) setParam (apvts, "filterOn", 1.0f);
    filterSeen = filterNow();
    return "PRESET: " + juce::String (ps.name);
}
// ---------------------------------------------------------------------------
// taustatyöt: raskas osa säikeessä, tulos otetaan käyttöön viestisäikeessä (ajastin)
juce::String TaikinaProcessor::runJob (const juce::String& name, Work w, bool async)
{
    if (! async) { static const std::atomic<bool> never { false }; const auto ap = w (never); return ap ? ap() : juce::String(); }
    job = std::make_unique<Job>();
    Job* j = job.get();
    j->th = std::thread ([j, w] { j->apply = w (j->cancel); j->done.store (true); });
    return "WORKING: " + name + " ...";
}
void TaikinaProcessor::cancelJob()
{
    if (! job) return;
    job->cancel.store (true); job->th.join(); job.reset();
}
void TaikinaProcessor::adopt (Built& b, bool isEdited)
{
    origL = std::move (b.L); origR = std::move (b.R); origCh = b.ch; origRate = b.rate; origName = b.name; edited = isEdited; ++origVersion;
    builtWith = b.fo; origRootHz = b.built->rootHz;
    publish (b.built);
}
std::vector<float> TaikinaProcessor::filterNow() const
{
    std::vector<float> v;
    for (auto* id : { "ftype", "cutoff", "reso", "drive", "luonne", "fkey", "fenv", "fvel" }) v.push_back (apvts.getRawParameterValue (id)->load());
    for (int k = 1; k <= tk::kRows; ++k)   // matriisin rivi, joka ohjaa suodinta
    {
        const int dst = juce::roundToInt (apvts.getRawParameterValue ("m" + juce::String (k) + "dst")->load());
        const bool on = apvts.getRawParameterValue ("m" + juce::String (k) + "src")->load() > 0.5f && (dst == tk::mdCutoff || dst == tk::mdReso || dst == tk::mdDrive || dst == tk::mdChar);
        v.push_back (on ? 1.0f : 0.0f);
    }
    return v;
}

juce::String TaikinaProcessor::mutate (float amount)
{
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
    pushUndo();
    static const juce::StringArray skip { "tune", "fine", "formant", "grFbPitch", "pan", "velAmp", "keytrack", "cutoff" };
    auto& rnd = juce::Random::getSystemRandom(); int changed = 0;
    const bool filt = apvts.getRawParameterValue ("filterOn")->load() > 0.5f;
    for (const auto& d : tk::defs())
    {
        const juce::String id (d.id);
        if (d.fmt == tk::fmChoice || d.fmt == tk::fmBool || d.fmt == tk::fmInt || d.fmt == tk::fmNote || d.offline) continue;
        bool keep = (skip.contains (id) && ! (id == "cutoff" && filt)); for (auto* k : tk::presetKeeps()) keep |= id == k;
        if (keep || rnd.nextFloat() > 0.4f) continue;
        auto* prm = apvts.getParameter (id);
        setParam (apvts, id, prm->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, prm->getValue() + (rnd.nextFloat() + rnd.nextFloat() - 1.0f) * amount)));
        ++changed;
    }
    filterSeen = filterNow();   // muuntelu ei kytke suodinta päälle
    return "MUTATED " + juce::String (changed) + " controls (UNDO brings the old sound back)";
}

juce::String TaikinaProcessor::edit (EditOp op, bool async)
{
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
    if (origL.empty()) return "NO SAMPLE";
    const auto n = (double) origL.size();
    const float s0 = apvts.getRawParameterValue ("start")->load(), e0 = apvts.getRawParameterValue ("end")->load();
    const float ls = apvts.getRawParameterValue ("loopStart")->load(), le = apvts.getRawParameterValue ("loopEnd")->load();
    const double a = std::min (s0, e0) * n, b = std::max (s0, e0) * n;
    if (op == edCrop && (b - a < 64.0 || b - a > n - 1.0)) return b - a < 64.0 ? "CROP: RANGE S - E IS TOO SHORT" : "CROP: MOVE S OR E FIRST";
    const bool extremeOp = op >= edExtreme4 && op <= edExtreme16, specOp = op >= edKeepTone;
    const double factor = op == edExtreme4 ? 4.0 : op == edExtreme8 ? 8.0 : 16.0;
    if ((extremeOp || specOp || op == edSeamless) && n < 2048) return "SAMPLE IS TOO SHORT";
    if (extremeOp && n / origRate >= 179.0) return "SAMPLE IS ALREADY OVER 3 MIN";
    static const char* const titles[] = { "CROP", "TRIM SILENCE", "NORMALIZE", "FADE EDGES", "REVERSE", "SEAMLESS LOOP", "EXTREME STRETCH x4", "EXTREME STRETCH x8", "EXTREME STRETCH x16",
                                          "KEEP TONE", "KEEP HITS", "SPECTRAL GATE", "SPECTRAL BLUR" };
    const juce::String msg = titles[op], name = origName;
    const auto src = std::make_shared<Built>();   // kopio: säie ei koske alkuperäiseen
    src->L = origL; src->R = origR; src->ch = origCh; src->rate = origRate; src->name = origName; src->fo = flattenOpts();
    const double root = origRootHz;
    return runJob (msg, [=] (const std::atomic<bool>& cancel) -> Apply
    {
        using namespace tk::edit;
        auto& L = src->L; auto& R = src->R; const double sr = src->rate;
        switch (op)
        {
            case edCrop: crop (L, R, (int) a, (int) b); break;
            case edTrim: trim (L, R, sr); break;
            case edNormalize: normalize (L, R); break;
            case edFade: fade (L, R, (int) (0.005 * sr), (int) (0.05 * sr)); break;
            case edReverse: reverse (L, R); break;
            case edSeamless: seamless (L, R); break;
            case edKeepTone: spectralEdit (L, R, Spec::keepTone, 1, &cancel); break;
            case edKeepHits: spectralEdit (L, R, Spec::keepHits, 1, &cancel); break;
            case edGate: spectralEdit (L, R, Spec::gate, 1, &cancel); break;
            case edBlur: spectralEdit (L, R, Spec::blur, 1, &cancel); break;
            default: extreme (L, R, sr, factor, 1, 180.0, &cancel); src->ch = 2; break;
        }
        if (cancel.load()) return {};
        src->built = tk::build (L, R, src->ch, sr, name.toStdString(), src->fo, root);
        return [=] () -> juce::String
        {
            pushUndo();
            // kohdat seuraavat dataa
            const double m = (double) src->L.size();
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
            const double rt = src->rate;
            adopt (*src, true);
            return msg + ": " + juce::String (m / rt, 2) + " s";
        };
    }, async);
}

juce::String TaikinaProcessor::resample (double holdSec, bool withFx, bool async)
{
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
    if (! published) return "NO SAMPLE";
    const double sr = prepared ? rate : 48000.0;
    auto p = readParams();
    const bool pattern = p.seqOn && p.sliceMode != tk::slOff;   // kuvio äänitetään sellaisenaan, muuten koko sample yhtenä nuottina
    if (! pattern) p.sliceMode = tk::slOff;
    const int note = pattern ? p.sliceKey : juce::jlimit (0, 127, p.autoRoot ? juce::roundToInt (published->rootNote) : p.root);
    const std::shared_ptr<const tk::Sample> smp = published, smpB = publishedB;   // pysyvät elossa työn ajan
    std::array<int, tk::kSeqSteps> sq {}; std::array<bool, tk::kSeqSteps> sr2 {};
    for (int i = 0; i < tk::kSeqSteps; ++i) { sq[(size_t) i] = seqSlice[(size_t) i].load(); sr2[(size_t) i] = seqRev[(size_t) i].load(); }
    const auto st = std::make_shared<std::array<std::array<float, tk::kSteps>, tk::kLfos>>();
    for (int k = 0; k < tk::kLfos; ++k) for (int i = 0; i < tk::kSteps; ++i) (*st)[(size_t) k][(size_t) i] = steps[(size_t) k][(size_t) i].load();
    const double bpm = shownBpm.load(); const auto mod = kh::ui::lueEfektit (apvts);
    const auto fo = flattenOpts();
    const double hz = pattern || (p.autoRoot && origRootHz <= 20.0) ? 0.0 : 440.0 * std::exp2 ((note - 69) / 12.0);
    auto nm = origName.upToLastOccurrenceOf (" R", false, false);
    const int gen = origName == nm ? 1 : origName.fromLastOccurrenceOf (" R", false, false).getIntValue() + 1;
    if (gen <= 1) nm = origName;
    const juce::String newName = nm + " R" + juce::String (std::max (1, gen));
    return runJob ("RESAMPLE", [=] (const std::atomic<bool>& cancel) -> Apply
    {
        auto e = std::make_unique<tk::Engine>();
        e->prepare (sr); e->setSample (smp.get()); e->setSampleB (smpB.get()); e->setParams (p);
        for (int i = 0; i < tk::kSeqSteps; ++i) e->setSeqStep (i, sq[(size_t) i], sr2[(size_t) i]);
        for (int k = 0; k < tk::kLfos; ++k) for (int i = 0; i < tk::kSteps; ++i) e->steps (k).setStep (i, (*st)[(size_t) k][(size_t) i]);
        std::array<std::unique_ptr<tk::FxUnit>, tk::kFxSlots> units;
        if (withFx) for (int k = 0; k < tk::kFxSlots; ++k) units[(size_t) k] = tk::makeFx (p.fx[(size_t) k].type, sr, (uint32_t) (k + 1));
        kfx::Efektiketju chain; if (withFx) { chain.rakenna (mod); chain.prepare (sr); chain.rakenna (mod); chain.aseta (mod); chain.nuotit (&note, 1); chain.nuottiAlkoi (note); }
        e->setTransport (bpm, 0.0, false);
        constexpr int bs = 256;
        const int hold = (int) (holdSec * sr), maxLen = hold + (int) (12.0 * sr);
        const auto res = std::make_shared<Built>();
        auto& L = res->L; auto& R = res->R; L.reserve ((size_t) maxLen); R.reserve ((size_t) maxLen);
        std::array<float, bs> l, r;
        e->noteOn (note, 1.0f);
        float pk = 0.0f; int quiet = 0;
        for (int at = 0; at < maxLen; at += bs)
        {
            if (cancel.load()) return {};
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
            if (withFx)
            {
                chain.aika (at / sr * bpm / 60.0, bpm);
                for (int i = 0; i < bs; ++i) { double a = l[(size_t) i], b = r[(size_t) i]; chain.process (a, b); l[(size_t) i] = (float) a; r[(size_t) i] = (float) b; }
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
        if (pk < 1e-5f) return [] { return juce::String ("RESAMPLE: THE SOUND IS SILENT"); };
        tk::edit::trim (L, R, sr, -66.0);
        tk::edit::fade (L, R, 0, (int) (0.01 * sr));
        if (pk > 0.98f) tk::edit::normalize (L, R, 0.98f);
        res->ch = 2; res->rate = sr; res->name = newName; res->fo = fo;
        res->built = tk::build (L, R, 2, sr, newName.toStdString(), fo, hz);
        return [=] () -> juce::String
        {
            pushUndo();
            // säädöt soivat nyt samplessa: nollataan ne, etteivät ne vaikuta kahdesti. AUTO ROOT, ROOT, LEVEL, VOICES ja makrojen arvot jäävät.
            static const juce::StringArray keepIds { "autoRoot", "root", "interp", "level", "velAmp", "poly", "keytrack", "mac1", "mac2", "mac3", "mac4" };
            for (const auto& d : tk::defs())
            {
                const juce::String id (d.id);
                if (keepIds.contains (id) || (! withFx && id.startsWith ("fx"))) continue;
                setParam (apvts, id, id == "fx4type" ? 0.0f : d.def);
            }
            if (withFx) kh::ui::asetaEfektit (apvts, std::string());
            if (pattern) setParam (apvts, "autoRoot", 1.0f);
            filterSeen = filterNow();
            const double secs = (double) res->L.size() / sr;
            adopt (*res, true);
            return "RESAMPLED " + juce::String (secs, 1) + " s, controls reset (UNDO brings both back)";
        };
    }, async);
}

// ---------------------------------------------------------------------------
// äänitys sisääntulosta
juce::String TaikinaProcessor::toggleRecord()
{
    const int st = recState.load();
    if (st == 1 || st == 2) { recState.store (3); return st == 1 ? "RECORDING CANCELLED" : juce::String(); }
    if (st == 3) return {};
    if (busy()) return "BUSY: WAIT FOR THE CURRENT JOB";
    if (! prepared) return "AUDIO IS NOT RUNNING";
    if (getTotalNumInputChannels() == 0) return "NO AUDIO INPUT: route a track or an input to Taikina in the host";
    recRate = rate;
    recL.assign ((size_t) (60.0 * rate), 0.0f); recR.assign (recL.size(), 0.0f);
    recLen.store (0); recSeen = false;
    recState.store (1);
    return "REC ARMED: starts when sound comes in, stops with STOP or after 60 s";
}
void TaikinaProcessor::finishRecording()
{
    const int n = juce::jlimit (0, (int) recL.size(), recLen.load());
    std::vector<float> L (recL.begin(), recL.begin() + n), R (recR.begin(), recR.begin() + n);
    recL = {}; recR = {}; recLen.store (0); recState.store (0);
    if (n < (int) (0.05 * recRate)) { jobMsg = n == 0 ? "" : "NOTHING RECORDED"; jobVersion.fetch_add (1); return; }
    tk::edit::fade (L, R, 0, (int) (0.005 * recRate));
    pushUndo();
    samplePath = juce::File();
    setOriginal (L, R, L == R ? 1 : 2, recRate, -1.0, "rec " + juce::String (++recCount).paddedLeft ('0', 3), true);
    jobMsg = "RECORDED " + juce::String (n / recRate, 1) + " s (UNDO brings the old sample back)"; jobVersion.fetch_add (1);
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
// Palat numeroituina WAVeina omaan kansioonsa ja iskujen ajoitus MIDI-tiedostona (nuotit FIRST KEYstä ylöspäin, tempo
// isännästä): kansion voi vetää rumpukoneeseen kitiksi ja MIDIn DAWiin grooveksi. SLICE OFF = palat iskuista.
juce::String TaikinaProcessor::exportSlices()
{
    if (! published) return "NO SAMPLE";
    auto p = readParams(); if (p.sliceMode == tk::slOff) p.sliceMode = tk::slHits;
    const auto& s = *published;
    const double a = std::min (p.start, p.end) * s.length, b = std::max (p.start, p.end) * s.length;
    std::array<double, tk::kMaxSlices + 1> sl {}; const int cnt = tk::slices (p, s, a, b, sl);
    if (cnt < 1) return "NO SLICES IN THE RANGE S - E";
    const auto base = juce::File::createLegalFileName (origName.isEmpty() ? juce::String ("sample") : origName).substring (0, 50);
    juce::File dir; int k = 1;
    do dir = exportDir().getChildFile (base + " slices " + juce::String (k++).paddedLeft ('0', 2)); while (dir.exists() && k < 1000);
    if (! dir.createDirectory()) return "CANNOT CREATE " + dir.getFullPathName();
    const double bpm = shownBpm.load(); constexpr int tpq = 960;
    juce::MidiMessageSequence seq; seq.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60.0e6 / bpm)), 0.0);
    juce::WavAudioFormat wav; int written = 0;
    for (int i = 0; i < cnt; ++i)
    {
        const int i0 = (int) sl[(size_t) i], i1 = std::max (i0 + 1, (int) sl[(size_t) i + 1]);
        std::vector<float> L (s.ch[0].begin() + i0, s.ch[0].begin() + i1), R (s.ch[1].begin() + i0, s.ch[1].begin() + i1);
        const float pk = tk::edit::peakOf (L, R);
        tk::edit::fade (L, R, 0, std::min ((int) L.size(), (int) (0.002 * s.rate)));   // palan loppu ei naksahda
        const auto f = dir.getChildFile (base + "_" + juce::String (i + 1).paddedLeft ('0', 2) + ".wav");
        if (writeAudio (wav, f.createOutputStream(), L, R, s.channels > 1 ? 2 : 1, s.rate, 24)) ++written;
        const int note = p.sliceKey + i; if (note > 127) continue;
        const double t0 = (i0 - a) / s.rate * bpm / 60.0 * tpq, t1 = (i1 - a) / s.rate * bpm / 60.0 * tpq;
        const auto vel = (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (127.0f * std::sqrt (pk / std::max (1e-6f, s.peak))));
        seq.addEvent (juce::MidiMessage::noteOn (1, note, vel), t0); seq.addEvent (juce::MidiMessage::noteOff (1, note), std::max (t0 + 1.0, t1 - 1.0));
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote (tpq); mf.addTrack (seq);
    const auto midi = dir.getChildFile (base + "_groove_" + juce::String (juce::roundToInt (bpm)) + "bpm.mid");
    bool midiOk = false;
    if (auto os = midi.createOutputStream()) midiOk = mf.writeTo (*os);
    if (written != cnt || ! midiOk) return "EXPORT FAILED IN " + dir.getFullPathName();
    return "EXPORTED " + juce::String (cnt) + " SLICES + GROOVE MIDI (" + juce::String (juce::roundToInt (bpm)) + " BPM): " + dir.getFullPathName();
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
    if (job && job->done.load())   // taustatyö valmis: tulos käyttöön
    {
        job->th.join();
        const auto ap = std::move (job->apply); job.reset();
        jobMsg = ap ? ap() : juce::String(); jobVersion.fetch_add (1);
    }
    if (recState.load() == 3 && ! busy()) { if (recSeen) finishRecording(); else recSeen = true; }   // yksi kierros väliä: äänisäie ei enää kirjoita
    // FILTER OFF + suotimen säätöön kosketaan (käsin tai automaatiolla) -> ON
    if (auto now2 = filterNow(); now2 != filterSeen)
    {
        const bool first = filterSeen.empty();
        filterSeen = std::move (now2);
        if (! first && apvts.getRawParameterValue ("filterOn")->load() < 0.5f) setParam (apvts, "filterOn", 1.0f);
    }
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
            cancelJob();
            auto tree = juce::ValueTree::fromXml (*xml);
            const auto data64 = tree.getProperty ("sampleData", "").toString(), name = tree.getProperty ("sampleName", "edited").toString();
            const double root = (double) tree.getProperty ("sampleRootHz", -1.0);
            const juce::File path (tree.getProperty ("samplePath", "").toString());
            struct { juce::String path, name, data; double root; } sampleB { tree.getProperty ("sampleBPath", "").toString(), tree.getProperty ("sampleBName", "B").toString(), tree.getProperty ("sampleBData", "").toString(), (double) tree.getProperty ("sampleBRootHz", -1.0) };
            tree = tree.createCopy(); for (auto* id : kSampleProps) tree.removeProperty (id, nullptr);
            const bool oldState = ! tree.getChildWithProperty ("id", "filterOn").isValid();   // ennen v0.4.0: suodin oli aina päällä
            apvts.replaceState (tree);
            if (oldState) if (auto* fp = apvts.getParameter ("filterOn")) fp->setValueNotifyingHost (1.0f);
            filterSeen = filterNow();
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
