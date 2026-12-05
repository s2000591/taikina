#include "PluginEditor.h"
#include "BinaryData.h"

namespace tkui
{
static int themeIdx = 0;
const kh::ui::Pal& pal (int area)
{
    static kh::ui::Pal cache[7]; static int cachedTheme = -1;
    if (cachedTheme != themeIdx) { for (int a = 0; a < 7; ++a) cache[a] = kh::ui::areaPal (themeIdx, a - 1); cachedTheme = themeIdx; }
    return cache[juce::jlimit (0, 6, area + 1)];
}
void setTheme (int t) { themeIdx = juce::jlimit (0, kh::ui::numThemes() - 1, t); }

static juce::Typeface::Ptr tfRegular() { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize); return t; }
static juce::Typeface::Ptr tfMedium() { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoMedium_ttf, BinaryData::IBMPlexMonoMedium_ttfSize); return t; }
static juce::Typeface::Ptr tfTitle() { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf, BinaryData::VT323Regular_ttfSize); return t; }
juce::Font mono (float h, bool medium) { return juce::Font (juce::FontOptions (medium ? tfMedium() : tfRegular()).withHeight (h)); }
juce::Font title (float h) { return juce::Font (juce::FontOptions (tfTitle()).withHeight (h)); }

// ---------------------------------------------------------------------------
void Look::refresh()
{
    const auto& c = pal();
    setColour (juce::PopupMenu::backgroundColourId, c.bg);
    setColour (juce::PopupMenu::textColourId, c.mid);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, c.dim);
    setColour (juce::PopupMenu::highlightedTextColourId, c.bright);
    setColour (juce::PopupMenu::headerTextColourId, c.bright);
    setColour (juce::TooltipWindow::backgroundColourId, c.bg);
    setColour (juce::TooltipWindow::textColourId, c.bright);
    setColour (juce::TooltipWindow::outlineColourId, c.mid);
    setColour (juce::TextButton::textColourOffId, c.bright);
    setColour (juce::TextButton::textColourOnId, c.bg);
    setColour (juce::TextButton::buttonColourId, c.bg);
    setColour (juce::TextButton::buttonOnColourId, c.bright);
}
juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f) { return f.getTypefaceStyle().containsIgnoreCase ("bold") ? tfMedium() : tfRegular(); }
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto& c = pal();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (b.getToggleState() || down ? c.bright : over ? c.dim.withAlpha (0.6f) : c.bg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (over ? c.bright : c.mid);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

// ---------------------------------------------------------------------------
Row::Row (TaikinaProcessor& p, const tk::Def& d, int a) : def (d), area (a)
{
    prm = p.apvts.getParameter (d.id);
    att = std::make_unique<juce::ParameterAttachment> (*prm, [this] (float) { repaint(); });
    att->sendInitialUpdate();
    setTooltip (tk::u8 (d.name) + ": " + tk::u8 (d.help));
    setRepaintsOnMouseActivity (true);
}
float Row::value() const { return prm->convertFrom0to1 (prm->getValue()); }
void Row::setValue (float v) { att->setValueAsPartOfGesture (juce::jlimit (def.lo, def.hi, v)); }
void Row::step (int d)
{
    const int n = (int) def.choices->size();
    const int i = (juce::roundToInt (value()) + d + n) % n;
    att->setValueAsCompleteGesture ((float) i);
}
void Row::paint (juce::Graphics& g)
{
    const auto& p = pal (area);
    auto r = getLocalBounds().toFloat();
    const float v = value(), n = prm->getValue();
    const bool choice = def.fmt == tk::fmChoice;
    const bool bip = def.lo < 0 && def.hi > 0 && ! choice;
    const float z = bip ? prm->convertTo0to1 (0.0f) : 0.0f;
    const bool hot = isMouseOverOrDragging();
    if (! choice && def.fmt != tk::fmNote)
    {
        const float x0 = r.getX() + r.getWidth() * std::min (z, n), x1 = r.getX() + r.getWidth() * std::max (z, n);
        g.setColour (p.colored ? p.mid.withAlpha (hot ? 0.45f : 0.3f) : p.dim.withAlpha (hot ? 0.75f : 0.55f));
        g.fillRect (juce::Rectangle<float> (x0, r.getY() + 1, std::max (1.0f, x1 - x0), r.getHeight() - 3));
    }
    else if (hot) { g.setColour (p.dim.withAlpha (0.4f)); g.fillRect (r.reduced (0, 1)); }
    auto t = getLocalBounds().reduced (5, 0);
    const float a = dimmed ? 0.45f : 1.0f;
    g.setFont (mono (13.5f)); g.setColour (p.mid.withMultipliedAlpha (a));
    g.drawText (tk::u8 (def.name), t, juce::Justification::centredLeft, false);
    g.setFont (mono (13.5f, true)); g.setColour (p.bright.withMultipliedAlpha (a));
    const auto txt = tk::formatValue (def, v);
    g.drawText (choice ? "< " + txt + " >" : txt, t, juce::Justification::centredRight, false);
    if (fresh) kh::ui::newBadge (g, p, r.withWidth (5.0f + juce::GlyphArrangement::getStringWidth (mono (13.5f), tk::u8 (def.name)) + 34.0f), mono (8.5f, true), true);
}
void Row::mouseDown (const juce::MouseEvent& e)
{
    if (def.fmt == tk::fmChoice)
    {
        if (e.mods.isPopupMenu() || def.choices->size() > 6)
        {
            juce::PopupMenu m;
            const int cur = juce::roundToInt (value());
            for (int i = 0; i < (int) def.choices->size(); ++i) m.addItem (i + 1, tk::u8 ((*def.choices)[(size_t) i]), true, i == cur);
            juce::Component::SafePointer<Row> sp (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [sp] (int r) { if (sp != nullptr && r > 0) sp->att->setValueAsCompleteGesture ((float) (r - 1)); });
            return;
        }
        step (e.x < getWidth() / 2 ? -1 : 1);
        return;
    }
    dragging = true; dragStartNorm = prm->getValue();
    att->beginGesture();
}
void Row::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
    const float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * sens;
    setValue (prm->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, dragStartNorm + d)));
}
void Row::mouseUp (const juce::MouseEvent&) { if (dragging) { dragging = false; att->endGesture(); } }
void Row::mouseDoubleClick (const juce::MouseEvent&) { if (def.fmt != tk::fmChoice) att->setValueAsCompleteGesture (def.def); }
void Row::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (def.fmt == tk::fmChoice) { step (w.deltaY > 0 ? 1 : -1); return; }
    const float d = (w.deltaY > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.002f : 0.02f);
    if (def.fmt == tk::fmInt || def.fmt == tk::fmNote) { att->setValueAsCompleteGesture (juce::jlimit (def.lo, def.hi, value() + (w.deltaY > 0 ? 1.0f : -1.0f))); return; }
    att->setValueAsCompleteGesture (prm->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, prm->getValue() + d)));
}

// ---------------------------------------------------------------------------
static const char* kMarkIds[4] = { "start", "end", "loopStart", "loopEnd" };
float WaveView::get (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
void WaveView::set (const char* id, float v) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (0.0f, 1.0f, v))); }
int WaveView::hit (float x) const
{
    const auto pr = plot();
    int best = -1; float bd = 9.0f;
    const bool loopOn = get ("loopMode") > 0.5f;
    for (int i = 0; i < 4; ++i)
    {
        if (i >= 2 && ! loopOn) continue;
        const float mx = pr.getX() + pr.getWidth() * get (kMarkIds[i]);
        if (std::abs (mx - x) < bd) { bd = std::abs (mx - x); best = i; }
    }
    return best;
}
void WaveView::paint (juce::Graphics& g)
{
    const auto& p = pal (0);
    auto b = getLocalBounds().toFloat();
    kh::ui::glowFrame (g, b.reduced (1.0f), p.dim, false, 3.0f);
    const auto s = proc.currentSample();
    g.setFont (mono (13.0f, true)); g.setColour (p.mid);
    if (! s)
    {
        g.setColour (p.mid); g.setFont (mono (16.0f, true));
        g.drawText ("DROP A SAMPLE HERE  (or LOAD)", getLocalBounds(), juce::Justification::centred);
        g.setFont (mono (12.0f)); g.setColour (p.dim.brighter (0.3f));
        g.drawText ("WAV, AIFF, FLAC, OGG, MP3", getLocalBounds().withTrimmedTop (40), juce::Justification::centred);
        return;
    }
    // otsikkorivi: nimi, sävel, pituus
    const juce::String info = tk::u8 (s->name.c_str()) + "    " + (s->rootHz > 20.0 ? "ROOT " + tk::noteName (juce::roundToInt (s->rootNote))
                              + juce::String::formatted (" %+d c", juce::roundToInt ((s->rootNote - std::round (s->rootNote)) * 100.0f)) : juce::String ("NO PITCH"))
                              + "    " + juce::String (s->length / s->rate, 2) + " s    " + juce::String (s->channels > 1 ? "STEREO" : "MONO") + "  " + juce::String (juce::roundToInt (s->rate)) + " Hz";
    g.setColour (p.bright); g.drawText (info, b.reduced (10.0f, 4.0f).withHeight (16.0f).withTrimmedLeft (22.0f), juce::Justification::centredLeft);
    const auto pr = plot();
    const float st = get ("start"), en = get ("end"), ls = get ("loopStart"), le = get ("loopEnd");
    const bool loopOn = get ("loopMode") > 0.5f;
    // soitettava alue ja looppi taustalla
    g.setColour (p.dim.withAlpha (0.25f));
    g.fillRect (juce::Rectangle<float> (pr.getX() + pr.getWidth() * std::min (st, en), pr.getY(), pr.getWidth() * std::abs (en - st), pr.getHeight()));
    if (loopOn) { g.setColour (p.mid.withAlpha (0.18f)); g.fillRect (juce::Rectangle<float> (pr.getX() + pr.getWidth() * std::min (ls, le), pr.getY(), pr.getWidth() * std::abs (le - ls), pr.getHeight())); }
    // aaltomuoto
    const int w = (int) pr.getWidth();
    const float cy = pr.getCentreY(), hh = pr.getHeight() * 0.48f;
    const float sc = s->peak > 1e-6f ? 1.0f / s->peak : 1.0f;
    g.setColour (p.bright.withAlpha (0.85f));
    for (int x = 0; x < w; ++x)
    {
        const int i0 = x * 1024 / std::max (1, w), i1 = std::max (i0 + 1, (x + 1) * 1024 / std::max (1, w));
        float m = 0; for (int i = i0; i < i1 && i < 1024; ++i) m = std::max (m, s->overview[(size_t) i]);
        const float h = std::max (0.5f, m * sc * hh);
        g.fillRect (juce::Rectangle<float> (pr.getX() + (float) x, cy - h, 1.0f, 2.0f * h));
    }
    // merkit
    auto mark = [&] (float v, const char* lab, juce::Colour col, bool top)
    {
        const float x = pr.getX() + pr.getWidth() * v;
        g.setColour (col); g.fillRect (juce::Rectangle<float> (x - 0.75f, pr.getY(), 1.5f, pr.getHeight()));
        g.setFont (mono (10.0f, true));
        const auto lr = juce::Rectangle<float> (x - 11.0f, top ? pr.getY() - 12.0f : pr.getBottom() + 1.0f, 22.0f, 11.0f);
        g.fillRect (lr); g.setColour (p.bg); g.drawText (lab, lr, juce::Justification::centred, false);
    };
    mark (st, "S", p.mid, true); mark (en, "E", p.mid, true);
    if (loopOn) { mark (ls, "LS", p.bright, false); mark (le, "LE", p.bright, false); }
}
void WaveView::mouseDown (const juce::MouseEvent& e)
{
    if (! proc.currentSample()) { if (onLoad) onLoad(); return; }
    dragging = hit ((float) e.x);
    if (dragging >= 0) { dragPrm = proc.apvts.getParameter (kMarkIds[dragging]); if (dragPrm) dragPrm->beginChangeGesture(); }
}
void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const auto pr = plot();
    set (kMarkIds[dragging], ((float) e.x - pr.getX()) / pr.getWidth());
    repaint();
}
void WaveView::mouseUp (const juce::MouseEvent&) { if (dragPrm) dragPrm->endChangeGesture(); dragPrm = nullptr; dragging = -1; }
void WaveView::mouseMove (const juce::MouseEvent& e) { setMouseCursor (hit ((float) e.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
} // namespace tkui

// ===========================================================================
TaikinaEditor::TaikinaEditor (TaikinaProcessor& p) : AudioProcessorEditor (&p), proc (p), wave (p)
{
    tkui::setTheme (proc.theme());
    look.refresh();
    setLookAndFeel (&look);
    addAndMakeVisible (wave);
    wave.onLoad = [this] { chooseFile(); };
    wave.setTooltip (juce::String::fromUTF8 ("Aaltomuoto. Vedä S / E (soiton alku ja loppu) ja LS / LE (looppi) hiirellä. Pudota äänitiedosto tähän tai mihin tahansa kohtaan ikkunassa."));
    // sarakkeet: alue (väriteemoissa oma väri), osiot ylhäältä alas
    struct Col { int area; std::vector<const char*> sections; };
    const std::vector<Col> cols = { { 0, { "SAMPLE" } }, { 1, { "LOOP", "FLATTEN" } }, { 2, { "ENGINE" } }, { 3, { "FILTER" } }, { 4, { "ENV 1 (AMP)", "ENV 2 (FILTER)" } }, { 5, { "OUTPUT" } } };
    const int x0 = 12, colW = 192, gap = 11, y0 = 262, rowH = 20, headH = 24;
    for (int ci = 0; ci < (int) cols.size(); ++ci)
    {
        const int x = x0 + ci * (colW + gap);
        int y = y0;
        for (auto* sec : cols[(size_t) ci].sections)
        {
            const int top = y;
            y += headH;
            for (const auto& d : tk::defs())
                if (juce::String (d.section) == sec)
                {
                    auto r = std::make_unique<tkui::Row> (proc, d, cols[(size_t) ci].area);
                    r->setBounds (x, y, colW, rowH - 2);
                    addAndMakeVisible (*r);
                    rows.push_back (std::move (r));
                    y += rowH;
                }
            sections.push_back ({ sec, { x, top, colW, y - top }, cols[(size_t) ci].area });
            y += 14;
        }
    }
    for (auto* b : { &loadBtn, &loopBtn, &themeBtn }) addAndMakeVisible (*b);
    loadBtn.setTooltip (juce::String::fromUTF8 ("Lataa sample (WAV, AIFF, FLAC, OGG, MP3). Tiedoston voi myös vetää ikkunaan."));
    loopBtn.setTooltip (juce::String::fromUTF8 ("AUTO LOOP: hakee nykyisten LOOP START- ja LOOP END -kohtien läheltä kohdat, joissa aaltomuoto jatkuu samassa vaiheessa (naksahdukseton looppi). Sävelkorkeisella samplella loopin pituus pyöristetään kokonaisiin värähtelyjaksoihin. Kytkee loopin päälle."));
    themeBtn.setTooltip (juce::String::fromUTF8 ("Väriteema (koneen asetus, sama kaikissa projekteissa)."));
    loadBtn.onClick = [this] { chooseFile(); };
    loopBtn.onClick = [this] { status (proc.autoLoop()); wave.repaint(); };
    themeBtn.onClick = [this]
    {
        juce::PopupMenu m;
        for (int t = 0; t < kh::ui::numThemes(); ++t) m.addItem (t + 1, kh::ui::themeNames()[t], true, t == proc.theme());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&themeBtn), [this] (int r) { if (r > 0) { proc.setTheme (r - 1); applyTheme(); } });
    };
    setSize (kW, kH);
    layoutEngine();
    setWantsKeyboardFocus (false);
    startTimerHz (20);
    if (proc.lastError.isNotEmpty()) status (proc.lastError);
}
TaikinaEditor::~TaikinaEditor() { setLookAndFeel (nullptr); }

// ENGINE-sarake: vain valitun moottorin säätimet, ylhäältä alas
void TaikinaEditor::layoutEngine()
{
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("mode")->load());
    if (m == shownMode) return;
    shownMode = m;
    static const std::vector<std::vector<const char*>> show = {
        {},                                                                                          // CLASSIC
        { "scan", "speed", "formant" },                                                              // STRETCH
        { "scan", "speed", "grSize", "grDensity", "grSpray", "grPitchRnd", "grPanRnd", "grReverse" },  // GRAIN
        { "scan", "speed", "blur", "shimmer" },                                                      // FREEZE
        { "scan", "speed", "rsPartials", "rsWave", "rsGlide", "blur", "rsStretch", "rsSlice" } };    // RESYNTH
    const auto& list = show[(size_t) juce::jlimit (0, (int) show.size() - 1, m)];
    juce::Rectangle<int> area;
    for (auto& s : sections) if (s.name == "ENGINE") area = s.r;
    int y = area.getY() + 24;
    for (auto& r : rows)
    {
        if (juce::String (r->def.section) != "ENGINE") continue;
        int at = -1; for (size_t i = 0; i < list.size(); ++i) if (juce::String (list[i]) == r->def.id) at = (int) i;
        r->setVisible (at >= 0);
        if (at >= 0) r->setTopLeftPosition (area.getX(), y + at * 20);
    }
    repaint();
}

void TaikinaEditor::applyTheme()
{
    tkui::setTheme (proc.theme());
    look.refresh();
    sendLookAndFeelChange();
    repaint();
}

void TaikinaEditor::resized()
{
    wave.setBounds (12, 56, kW - 24, 192);
    themeBtn.setBounds (kW - 12 - 70, 14, 70, 24);
    loopBtn.setBounds (themeBtn.getX() - 8 - 96, 14, 96, 24);
    loadBtn.setBounds (loopBtn.getX() - 8 - 64, 14, 64, 24);
}

void TaikinaEditor::paint (juce::Graphics& g)
{
    const auto& p = tkui::pal();
    g.fillAll (p.bg);
    // otsikko: TAIKINA ja kaulin
    g.setFont (tkui::title (42.0f)); g.setColour (p.bright);
    g.drawText ("TAIKINA", 14, 6, 200, 44, juce::Justification::centredLeft);
    {
        const float x = 160.0f, y = 26.0f;   // kaulin: rulla ja kahvat
        g.setColour (p.mid);
        g.fillRoundedRectangle (x, y - 6.0f, 46.0f, 12.0f, 5.0f);
        g.fillRect (x - 12.0f, y - 1.5f, 12.0f, 3.0f); g.fillRect (x + 46.0f, y - 1.5f, 12.0f, 3.0f);
        g.fillRoundedRectangle (x - 20.0f, y - 3.5f, 9.0f, 7.0f, 3.0f); g.fillRoundedRectangle (x + 57.0f, y - 3.5f, 9.0f, 7.0f, 3.0f);
        g.setColour (p.bg.withAlpha (0.5f)); for (int i = 1; i < 4; ++i) g.fillRect (x + 11.5f * i, y - 5.0f, 1.0f, 10.0f);
    }
    g.setFont (tkui::mono (12.0f)); g.setColour (p.mid);
    g.drawText ("CREATIVE SAMPLER  v" TK_VERSION, 240, 20, 260, 20, juce::Justification::centredLeft);
    // osiot
    for (const auto& s : sections)
    {
        const auto& sp = tkui::pal (s.area);
        g.setColour (sp.colored ? sp.mid : sp.dim.brighter (0.4f)); g.setFont (tkui::mono (13.0f, true));
        g.drawText (s.name, s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomLeft);
        g.setColour (sp.dim); g.fillRect (s.r.getX(), s.r.getY() + 19, s.r.getWidth(), 1);
    }
    // ENGINE-sarakkeen otsikko ja ohje (CLASSIC: ei omia säätimiä)
    for (const auto& s : sections)
        if (s.name == "ENGINE")
        {
            const auto& sp = tkui::pal (s.area);
            g.setFont (tkui::mono (13.0f, true)); g.setColour (sp.bright);
            g.drawText (tk::u8 (tk::modeNames()[(size_t) juce::jlimit (0, tk::emCount - 1, shownMode)]), s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomRight);
            if (shownMode == tk::emClassic)
            {
                g.setFont (tkui::mono (12.0f)); g.setColour (sp.mid);
                g.drawFittedText (juce::String::fromUTF8 ("Pitch and speed together,\nlike a classic sampler.\n\nSTRETCH: pitch and time\nseparately (formants kept).\nGRAIN: grain cloud.\nFREEZE: held spectrum.\nRESYNTH: oscillator bank."), s.r.getX() + 4, s.r.getY() + 28, s.r.getWidth() - 8, 150, juce::Justification::topLeft, 8);
            }
        }
    // tilarivi
    g.setColour (p.dim); g.fillRect (0, kH - 28, kW, 1);
    g.setFont (tkui::mono (12.5f)); g.setColour (p.mid);
    const bool fresh = statusAt != 0 && juce::Time::getMillisecondCounter() - statusAt < 8000;
    g.drawText (fresh ? statusText : juce::String ("drag S / E / LS / LE in the waveform   drag rows   double-click = default   right-click = list   shift = fine"),
                14, kH - 26, kW - 200, 24, juce::Justification::centredLeft);
    g.setColour (p.bright);
    g.drawText ("VOICES " + juce::String (juce::jmax (0, seenVoices)), kW - 150, kH - 26, 136, 24, juce::Justification::centredRight);
    if (dropHover) { g.setColour (p.bright.withAlpha (0.25f)); g.fillRect (getLocalBounds()); g.setColour (p.bright); g.setFont (tkui::mono (20.0f, true)); g.drawText ("DROP TO LOAD", getLocalBounds(), juce::Justification::centred); }
}

void TaikinaEditor::timerCallback()
{
    const int v = proc.sampleVersion.load();
    if (v != seenVersion) { seenVersion = v; wave.repaint(); }
    const int vo = proc.voicesLit.load();
    if (vo != seenVoices) { seenVoices = vo; repaint (kW - 160, kH - 28, 160, 28); }
    // CHARACTER himmeänä, kun suodin ei käytä sitä
    const int ft = juce::roundToInt (proc.apvts.getRawParameterValue ("ftype")->load());
    for (auto& r : rows)
        if (juce::String (r->def.id) == "luonne") { const bool d = ! kh::Suodin::usesLuonne (ft); if (d != r->dimmed) { r->dimmed = d; r->repaint(); } }
        else if (juce::String (r->def.id) == "root") { const bool d = proc.apvts.getRawParameterValue ("autoRoot")->load() > 0.5f; if (d != r->dimmed) { r->dimmed = d; r->repaint(); } }
    layoutEngine();
    if (statusAt != 0 && juce::Time::getMillisecondCounter() - statusAt > 8000) { statusAt = 0; repaint (0, kH - 28, kW, 28); }
}

bool TaikinaEditor::isInterestedInFileDrag (const juce::StringArray& f)
{
    for (auto& s : f) if (juce::File (s).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}
void TaikinaEditor::filesDropped (const juce::StringArray& f, int, int)
{
    dropHover = false;
    for (auto& s : f)
        if (juce::File (s).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
        {
            status (proc.loadSample (juce::File (s)) ? "LOADED " + juce::File (s).getFileName() : proc.lastError);
            break;
        }
    repaint();
}
void TaikinaEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load sample", proc.samplePath.existsAsFile() ? proc.samplePath.getParentDirectory() : juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (f.existsAsFile()) status (proc.loadSample (f) ? "LOADED " + f.getFileName() : proc.lastError);
    });
}
