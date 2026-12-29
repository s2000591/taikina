#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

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
    setColour (juce::ComboBox::textColourId, c.bright); setColour (juce::Label::textColourId, c.mid);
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

static const kh::ui::Pal& palOf (const juce::Component& c) { return pal (c.getProperties().contains ("area") ? (int) c.getProperties()["area"] : -1); }
void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto& p = palOf (s); const float al = s.isEnabled() ? 1.0f : 0.35f;
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f); const auto c = b.getCentre(); const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f, a = start + pos * (end - start);
    juce::Path bg, on; bg.addCentredArc (c.x, c.y, R - 2, R - 2, 0, start, end, true); on.addCentredArc (c.x, c.y, R - 2, R - 2, 0, start, a, true);
    g.setColour (p.dim.withMultipliedAlpha (al)); g.strokePath (bg, juce::PathStrokeType (3.0f));
    if (p.colored && s.isEnabled()) { g.setColour (p.mid.withAlpha (0.2f)); g.strokePath (on, juce::PathStrokeType (7.0f)); }
    g.setColour ((s.isMouseOverOrDragging() ? p.bright : p.mid).withMultipliedAlpha (al)); g.strokePath (on, juce::PathStrokeType (3.0f));
    g.setColour (p.bright.withMultipliedAlpha (al)); g.drawLine ({ c.getPointOnCircumference (R - 7, a), c.getPointOnCircumference (R - 1, a) }, 2.0f);
    g.setFont (mono (juce::jlimit (10.0f, 14.0f, R * 0.42f), true)); g.drawFittedText (s.getTextFromValue (s.getValue()), juce::Rectangle<float> (R * 1.5f, 18.0f).withCentre (c).toNearestInt(), juce::Justification::centred, 1, 0.7f);
}
void Look::drawGroupComponentOutline (juce::Graphics& g, int w, int h, const juce::String& t, const juce::Justification&, juce::GroupComponent& gc)
{
    const auto& p = palOf (gc); kh::ui::glowFrame (g, juce::Rectangle<int> (w, h).toFloat().reduced (4.0f).withTrimmedTop (4.0f), p.colored ? p.mid : p.dim.brighter (0.3f), p.colored, 3.0f);
    g.setFont (mono (12.5f, true)); const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), t) + 12; g.setColour (pal().bg); g.fillRect (12, 0, tw, 16); g.setColour (p.bright); g.drawText (t, 18, 0, tw, 16, juce::Justification::centredLeft);
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    const auto& p = palOf (b); const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f); g.setColour (p.bg); g.fillRoundedRectangle (r, 3.0f); g.setColour (p.mid); g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path a; const float x = (float) w - 11.0f, y = (float) h * 0.5f; a.addTriangle (x - 4, y - 2, x + 4, y - 2, x, y + 3); g.fillPath (a);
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
    const bool hot = isMouseOverOrDragging();
    if (! choice && def.fmt != tk::fmNote)
    {
        const float z = bi ? 0.5f : (bip ? prm->convertTo0to1 (0.0f) : 0.0f);
        const float x0 = r.getX() + r.getWidth() * std::min (z, n), x1 = r.getX() + r.getWidth() * std::max (z, n);
        g.setColour (p.colored ? p.mid.withAlpha (hot ? 0.45f : 0.3f) : p.dim.withAlpha (hot ? 0.75f : 0.55f));
        g.fillRect (juce::Rectangle<float> (x0, r.getY() + 1, std::max (1.0f, x1 - x0), r.getHeight() - 3));
    }
    else if (hot) { g.setColour (p.dim.withAlpha (0.4f)); g.fillRect (r.reduced (0, 1)); }
    auto t = getLocalBounds().reduced (5, 0);
    const float a = dimmed ? 0.45f : 1.0f;
    g.setFont (mono (13.5f)); g.setColour (p.mid.withMultipliedAlpha (a));
    const juce::String nm = label.isNotEmpty() ? label : tk::u8 (def.name);
    g.drawText (nm, t, juce::Justification::centredLeft, false);
    g.setFont (mono (13.5f, true)); g.setColour (p.bright.withMultipliedAlpha (a));
    const auto txt = fmt && fmt (v).isNotEmpty() ? fmt (v) : bi ? ((v > 0.5025f ? "+" : "") + juce::String (juce::roundToInt ((v * 2.0f - 1.0f) * 100.0f))) : tk::formatValue (def, v);
    g.drawText (choice ? "< " + txt + " >" : txt, t, juce::Justification::centredRight, false);
    if (fresh) kh::ui::newBadge (g, p, r.withWidth (5.0f + juce::GlyphArrangement::getStringWidth (mono (13.5f), nm) + 34.0f), mono (8.5f, true), true);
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
    // SLICE: joka toinen pala hieman vaaleampi, koskettimen nimi palan alussa
    std::array<double, tk::kMaxSlices + 1> sl {}; int nSl = 0; tk::Params sp;
    if (get ("sliceMode") > 0.5f)
    {
        sp.sliceMode = juce::roundToInt (get ("sliceMode")); sp.sliceSens = get ("sliceSens"); sp.sliceGrid = juce::roundToInt (get ("sliceGrid"));
        nSl = tk::slices (sp, *s, std::min (st, en) * s->length, std::max (st, en) * s->length, sl);
        g.setColour (p.mid.withAlpha (0.16f));
        for (int i = 0; i < nSl; i += 2)
            g.fillRect (juce::Rectangle<float> (pr.getX() + pr.getWidth() * (float) (sl[(size_t) i] / s->length), pr.getY(), pr.getWidth() * (float) ((sl[(size_t) i + 1] - sl[(size_t) i]) / s->length), pr.getHeight()));
    }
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
    // MORPH: sample B ääriviivana alueella S - E (B luetaan samasta suhteellisesta kohdasta)
    if (const auto B = proc.currentSampleB(); B != nullptr && juce::roundToInt (get ("mode")) == tk::emMorph && B->overview.size() == 1024)
    {
        const float x0 = pr.getX() + pr.getWidth() * std::min (st, en), wB = pr.getWidth() * std::abs (en - st), scB = B->peak > 1e-6f ? 1.0f / B->peak : 1.0f;
        juce::Path up, dn;
        const int n = std::max (2, (int) wB / 2);
        for (int i = 0; i < n; ++i)
        {
            const int i0 = i * 1024 / n, i1 = std::max (i0 + 1, (i + 1) * 1024 / n);
            float m = 0; for (int k = i0; k < i1 && k < 1024; ++k) m = std::max (m, B->overview[(size_t) k]);
            const float x = x0 + wB * (float) i / (float) (n - 1), h = m * scB * hh;
            if (i == 0) { up.startNewSubPath (x, cy - h); dn.startNewSubPath (x, cy + h); } else { up.lineTo (x, cy - h); dn.lineTo (x, cy + h); }
        }
        const auto col = p.colored ? p.acc[2] : p.mid.brighter (0.5f);
        g.setColour (p.bg.withAlpha (0.7f)); g.strokePath (up, juce::PathStrokeType (3.0f)); g.strokePath (dn, juce::PathStrokeType (3.0f));
        g.setColour (col); g.strokePath (up, juce::PathStrokeType (1.4f)); g.strokePath (dn, juce::PathStrokeType (1.4f));
        g.setFont (mono (11.0f, true)); const auto tag = juce::Rectangle<float> (x0 + 4.0f, pr.getY() + 3.0f, 16.0f, 13.0f);
        g.setColour (p.bg.withAlpha (0.85f)); g.fillRect (tag); g.setColour (col); g.drawText ("B", tag, juce::Justification::centred, false);
    }
    if (nSl > 0)
    {
        const int k0 = juce::roundToInt (get ("sliceKey"));
        float freeFrom = -1.0f;
        g.setFont (mono (10.0f, true));
        for (int i = 0; i < nSl; ++i)
        {
            const float x = pr.getX() + pr.getWidth() * (float) (sl[(size_t) i] / s->length);
            g.setColour (p.mid); g.fillRect (juce::Rectangle<float> (x, pr.getY(), 1.0f, pr.getHeight()));
            if (x < freeFrom || k0 + i > 127) continue;   // ei tilaa nimelle
            const auto nm = tk::noteName (k0 + i);
            const auto r = juce::Rectangle<float> (x + 1.0f, pr.getBottom() - 12.0f, 8.0f + 6.5f * (float) nm.length(), 12.0f);
            g.setColour (p.bg.withAlpha (0.85f)); g.fillRect (r); g.setColour (p.bright); g.drawText (nm, r, juce::Justification::centred, false);
            freeFrom = r.getRight() + 2.0f;
        }
    }
    // WARP: merkit, välien nopeudet viivana (keskellä 100 %) ja tekstinä
    if (warpOn())
    {
        const auto wp = proc.warp();
        const auto col = p.colored ? p.acc[3] : p.bright;
        for (int i = 0; i <= wp.n; ++i)
        {
            const float x0 = pr.getX() + pr.getWidth() * (i == 0 ? 0.0f : wp.pos[(size_t) i - 1]), x1 = pr.getX() + pr.getWidth() * (i == wp.n ? 1.0f : wp.pos[(size_t) i]);
            const float y = cy - std::log2 (wp.spd[(size_t) i]) * pr.getHeight() * 0.14f;
            g.setColour (p.bg.withAlpha (0.6f)); g.fillRect (juce::Rectangle<float> (x0, y - 2.5f, x1 - x0, 5.0f));
            g.setColour (col); g.fillRect (juce::Rectangle<float> (x0, y - 1.0f, x1 - x0, 2.0f));
            if (i > 0) { g.fillRect (juce::Rectangle<float> (x0 - 0.75f, pr.getY(), 1.5f, pr.getHeight())); juce::Path t; t.addTriangle (x0 - 6, pr.getY(), x0 + 6, pr.getY(), x0, pr.getY() + 9); g.fillPath (t); }
            if (x1 - x0 > 46.0f)
            {
                const auto r = juce::Rectangle<float> ((x0 + x1) * 0.5f - 22.0f, juce::jlimit (pr.getY() + 2.0f, pr.getBottom() - 28.0f, y - 17.0f), 44.0f, 13.0f);
                g.setColour (p.bg.withAlpha (0.85f)); g.fillRect (r); g.setColour (col); g.setFont (mono (11.0f, true));
                g.drawText (juce::String (juce::roundToInt (wp.spd[(size_t) i] * 100.0f)) + " %", r, juce::Justification::centred, false);
            }
        }
        g.setFont (mono (11.0f)); g.setColour (p.mid);
        g.drawText ("WARP: double-click = marker, drag marker sideways, drag between markers up / down = speed", b.reduced (10.0f, 4.0f).withHeight (16.0f).withTrimmedRight (22.0f), juce::Justification::centredRight, false);
    }
    // soittokohta
    if (const float pp = proc.playPos.load(); pp >= 0.0f) { g.setColour (p.colored ? p.acc[5] : p.bright); g.fillRect (juce::Rectangle<float> (pr.getX() + pr.getWidth() * pp - 1.0f, pr.getY(), 2.0f, pr.getHeight())); }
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
bool WaveView::warpOn() const
{
    const int m = juce::roundToInt (get ("mode"));
    return get ("warpOn") > 0.5f && m != tk::emClassic && m != tk::emDigi && m != tk::emAmiga && proc.currentSample() != nullptr;
}
int WaveView::warpHit (float x) const
{
    const auto w = proc.warp(); const auto pr = plot();
    int best = -1; float bd = 7.0f;
    for (int i = 0; i < w.n; ++i) if (const float d = std::abs (pr.getX() + pr.getWidth() * w.pos[(size_t) i] - x); d < bd) { bd = d; best = i; }
    return best;
}
void WaveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! warpOn()) return;
    auto w = proc.warp(); const auto pr = plot();
    const int h = warpHit ((float) e.x);
    if (h >= 0)   // merkki pois: vasen väli jatkuu
    {
        for (int i = h; i + 1 < w.n; ++i) w.pos[(size_t) i] = w.pos[(size_t) i + 1];
        for (int i = h + 1; i < w.n; ++i) w.spd[(size_t) i] = w.spd[(size_t) i + 1];
        --w.n;
    }
    else if (w.n < tk::kWarp)
    {
        const float x = ((float) e.x - pr.getX()) / pr.getWidth(); if (x <= 0.0f || x >= 1.0f) return;
        int k = 0; while (k < w.n && w.pos[(size_t) k] < x) ++k;
        for (int i = w.n; i > k; --i) w.pos[(size_t) i] = w.pos[(size_t) i - 1];
        for (int i = w.n + 1; i > k; --i) w.spd[(size_t) i] = w.spd[(size_t) i - 1];
        w.pos[(size_t) k] = x; ++w.n;
    }
    proc.setWarp (w); warpSeg = warpMark = -1; repaint();
}
void WaveView::mouseDown (const juce::MouseEvent& e)
{
    if (! proc.currentSample()) { if (onLoad) onLoad(); return; }
    warpSeg = warpMark = -1;
    dragging = hit ((float) e.x);
    if (warpOn())
    {
        const auto w = proc.warp(); const auto pr = plot();
        if (const int h = warpHit ((float) e.x); h >= 0 && dragging < 2 && e.y < pr.getBottom()) { dragging = -1; warpMark = h; return; }
        if (dragging < 0) { const float x = ((float) e.x - pr.getX()) / pr.getWidth(); warpSeg = 0; while (warpSeg < w.n && x >= w.pos[(size_t) warpSeg]) ++warpSeg; spdStart = w.spd[(size_t) warpSeg]; return; }
    }
    if (dragging >= 0) { dragPrm = proc.apvts.getParameter (kMarkIds[dragging]); if (dragPrm) dragPrm->beginChangeGesture(); }
}
void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (warpMark >= 0 || warpSeg >= 0)
    {
        auto w = proc.warp(); const auto q = plot();
        if (warpMark >= 0 && warpMark < w.n)
        {
            const float lo = warpMark > 0 ? w.pos[(size_t) warpMark - 1] + 0.002f : 0.001f, hi = warpMark + 1 < w.n ? w.pos[(size_t) warpMark + 1] - 0.002f : 0.999f;
            w.pos[(size_t) warpMark] = juce::jlimit (std::min (lo, hi), std::max (lo, hi), ((float) e.x - q.getX()) / q.getWidth());
        }
        else if (warpSeg >= 0 && warpSeg <= w.n && e.mouseWasDraggedSinceMouseDown())
        {
            float v = spdStart * std::exp2 (-(float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.004f : 0.025f));
            if (std::abs (v - 1.0f) < 0.03f && ! e.mods.isShiftDown()) v = 1.0f;   // tarttuu alkuperäiseen nopeuteen
            w.spd[(size_t) warpSeg] = juce::jlimit (0.1f, 8.0f, v);
        }
        proc.setWarp (w); repaint(); return;
    }
    if (dragging < 0) return;
    const auto pr = plot();
    set (kMarkIds[dragging], ((float) e.x - pr.getX()) / pr.getWidth());
    repaint();
}
void WaveView::mouseUp (const juce::MouseEvent&) { if (dragPrm) dragPrm->endChangeGesture(); dragPrm = nullptr; dragging = warpSeg = warpMark = -1; }
void WaveView::mouseMove (const juce::MouseEvent& e) 
{
    const bool side = hit ((float) e.x) >= 0 || (warpOn() && warpHit ((float) e.x) >= 0);
    setMouseCursor (side ? juce::MouseCursor::LeftRightResizeCursor : warpOn() ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}
// ---------------------------------------------------------------------------
static float rawP (TaikinaProcessor& p, const juce::String& id) { if (auto* v = p.apvts.getRawParameterValue (id)) return v->load(); return 0.0f; }

LfoView::LfoView (TaikinaProcessor& p, int kk, int a) : proc (p), k (kk), area (a)
{
    setTooltip (juce::String ("LFO ") + juce::String (kk + 1) + juce::String::fromUTF8 (". STEP SEQ: piirrä askeleet hiirellä vetämällä (shift = nollaan), oikea klikkaus = satunnainen kuvio, tyhjennys, rampit. Muilla tyypeillä näkyy LFO:n liike."));
}
bool LfoView::isSteps() const { return juce::roundToInt (rawP (proc, "l" + juce::String (k + 1) + "type")) == tk::ltSteps; }
int LfoView::numSteps() const { return juce::jlimit (1, tk::kSteps, juce::roundToInt (rawP (proc, "l" + juce::String (k + 1) + "steps"))); }
void LfoView::push()
{
    hist[(size_t) head] = proc.lfoShown[k].load();
    head = (head + 1) % (int) hist.size();
    repaint();
}
void LfoView::paint (juce::Graphics& g)
{
    const auto& p = pal (area);
    auto b = getLocalBounds().toFloat();
    kh::ui::glowFrame (g, b.reduced (1.0f), p.dim, false, 3.0f);
    auto r = b.reduced (6.0f);
    const float cy = r.getCentreY(), hh = r.getHeight() * 0.5f;
    g.setColour (p.dim); g.fillRect (r.getX(), cy, r.getWidth(), 1.0f);
    if (isSteps())
    {
        const int n = numSteps();
        const float w = r.getWidth() / (float) n;
        const int cur = juce::jlimit (0, n - 1, (int) (proc.lfoPhaseShown[k].load() * n));
        for (int i = 0; i < n; ++i)
        {
            const float v = proc.steps[(size_t) k][(size_t) i].load();
            const float y0 = std::min (cy, cy - v * hh), y1 = std::max (cy, cy - v * hh);
            g.setColour (i == cur ? p.bright : (p.colored ? p.mid : p.mid.withAlpha (0.8f)));
            g.fillRect (juce::Rectangle<float> (r.getX() + i * w + 1.0f, y0, std::max (1.0f, w - 2.0f), std::max (1.5f, y1 - y0)));
        }
        g.setFont (mono (10.0f, true)); g.setColour (p.mid);
        g.drawText (juce::String (n) + " STEPS", getLocalBounds().reduced (6, 3), juce::Justification::topRight, false);
        return;
    }
    juce::Path path;
    const int N = (int) hist.size();
    for (int i = 0; i < N; ++i)
    {
        const float v = hist[(size_t) ((head + i) % N)];
        const float x = r.getX() + r.getWidth() * i / (float) (N - 1), y = cy - v * hh * 0.95f;
        if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
    }
    g.setColour (p.bright); g.strokePath (path, juce::PathStrokeType (1.5f));
}
void LfoView::mouseDown (const juce::MouseEvent& e)
{
    if (! isSteps()) return;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem (1, "RANDOM"); m.addItem (2, "RANDOM, 8 LEVELS"); m.addItem (3, "RANDOM, 2 LEVELS");
        m.addSeparator(); m.addItem (4, "RAMP UP"); m.addItem (5, "RAMP DOWN"); m.addItem (6, "INVERT"); m.addItem (7, "CLEAR");
        juce::Component::SafePointer<LfoView> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [sp] (int c)
        {
            if (sp == nullptr || c <= 0) return;
            auto& st = sp->proc.steps[(size_t) sp->k];
            const int n = sp->numSteps();
            switch (c)
            {
                case 1: sp->proc.randomizeSteps (sp->k, 0); break;
                case 2: sp->proc.randomizeSteps (sp->k, 7); break;
                case 3: sp->proc.randomizeSteps (sp->k, 1); break;
                case 4: for (int i = 0; i < tk::kSteps; ++i) st[(size_t) i].store (n > 1 ? -1.0f + 2.0f * (i % n) / (float) (n - 1) : 0.0f); break;
                case 5: for (int i = 0; i < tk::kSteps; ++i) st[(size_t) i].store (n > 1 ? 1.0f - 2.0f * (i % n) / (float) (n - 1) : 0.0f); break;
                case 6: for (auto& v : st) v.store (-v.load()); break;
                default: for (auto& v : st) v.store (0.0f); break;
            }
            sp->repaint();
        });
        return;
    }
    lastStep = -1;
    draw (e);
}
void LfoView::mouseDrag (const juce::MouseEvent& e) { if (isSteps() && ! e.mods.isPopupMenu()) draw (e); }
void LfoView::draw (const juce::MouseEvent& e)
{
    auto r = getLocalBounds().toFloat().reduced (6.0f);
    const int n = numSteps();
    const int i = juce::jlimit (0, n - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * n));
    const float v = e.mods.isShiftDown() ? 0.0f : juce::jlimit (-1.0f, 1.0f, 1.0f - 2.0f * (e.position.y - r.getY()) / r.getHeight());
    auto& st = proc.steps[(size_t) k];
    if (lastStep >= 0 && lastStep != i)   // nopea veto: väliin jäävät askeleet suoralla
    {
        const float v0 = st[(size_t) lastStep].load();
        const int dir = i > lastStep ? 1 : -1;
        for (int j = lastStep + dir; j != i; j += dir) st[(size_t) j].store (v0 + (v - v0) * (float) (j - lastStep) / (float) (i - lastStep));
    }
    st[(size_t) i].store (v);
    lastStep = i;
    repaint();
}

PatternView::PatternView (TaikinaProcessor& p, int a) : proc (p), area (a)
{
    setTooltip (juce::String::fromUTF8 ("SLICE PATTERN: vedä hiirellä, mikä pala soi milläkin askeleella (ylhäällä = samplen loppupään palat). Oikea klikkaus = tauko, sidos (edellinen jatkuu), takaperin ja valmiit kuviot. Soi, kun PATTERN on ON ja yksi kosketin on alhaalla."));
}
int PatternView::steps() const { return juce::jlimit (1, tk::kSeqSteps, juce::roundToInt (rawP (proc, "seqSteps"))); }
int PatternView::stepAt (float x) const { const auto r = grid(); return juce::jlimit (0, steps() - 1, (int) ((x - r.getX()) / r.getWidth() * (float) steps())); }
void PatternView::paint (juce::Graphics& g)
{
    const auto& p = pal (area);
    kh::ui::glowFrame (g, getLocalBounds().toFloat().reduced (1.0f), p.dim, false, 3.0f);
    const auto r = grid();
    const int n = steps(), cnt = std::max (1, proc.sliceCount()), k0 = juce::roundToInt (rawP (proc, "sliceKey")), cur = proc.seqShown.load();
    g.setFont (mono (11.0f, true)); g.setColour (p.mid);
    g.drawText ("PATTERN", getLocalBounds().reduced (8, 3).withHeight (12), juce::Justification::centredLeft, false);
    g.drawText ("draw = slice   right-click = rest / tie / reverse", getLocalBounds().reduced (8, 3).withHeight (12), juce::Justification::centredRight, false);
    kh::ui::newBadge (g, p, juce::Rectangle<float> (62.0f, 4.0f, 26.0f, 9.0f), mono (8.5f, true), false);
    const float w = r.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float x = r.getX() + w * (float) i; const int sl = proc.seqSlice[(size_t) i].load(); const bool rev = proc.seqRev[(size_t) i].load();
        if (i % 4 == 0) { g.setColour (p.dim.withAlpha (0.35f)); g.fillRect (juce::Rectangle<float> (x, r.getY(), std::min (w * 4.0f, r.getRight() - x) - 1.0f, r.getHeight())); }
        if (i == cur) { g.setColour (p.mid.withAlpha (0.35f)); g.fillRect (juce::Rectangle<float> (x, r.getY(), w, r.getHeight())); }
        if (sl == tk::Engine::kTie) { g.setColour (p.mid); g.fillRect (juce::Rectangle<float> (x, r.getCentreY() - 1.0f, w, 2.0f)); continue; }
        if (sl < 0) { g.setColour (p.dim.brighter (0.3f)); g.fillRect (juce::Rectangle<float> (x + w * 0.35f, r.getBottom() - 3.0f, w * 0.3f, 2.0f)); continue; }
        const int s = sl % cnt; const float h = r.getHeight() / (float) cnt, bh = std::max (3.0f, h - 1.0f);
        const auto cell = juce::Rectangle<float> (x + 1.0f, r.getBottom() - h * (float) (s + 1), std::max (2.0f, w - 2.0f), bh);
        g.setColour (i == cur ? p.bright : p.colored ? p.mid : p.mid.brighter (0.2f));
        if (rev) { g.drawRect (cell, 1.5f); } else g.fillRect (cell);
        if (w > 21.0f)
        {
            const auto t = juce::Rectangle<float> (x, bh >= 12.0f ? cell.getCentreY() - 6.0f : cell.getY() > r.getY() + 13.0f ? cell.getY() - 13.0f : cell.getBottom(), w, 12.0f);
            g.setColour (bh >= 12.0f && ! rev ? p.bg : p.bright); g.setFont (mono (9.5f, true)); g.drawText ((rev ? "<" : "") + tk::noteName (std::min (127, k0 + s)), t, juce::Justification::centred, false);
        }
    }
}
void PatternView::draw (const juce::MouseEvent& e)
{
    const auto r = grid(); const int cnt = std::max (1, proc.sliceCount());
    const int s = juce::jlimit (0, cnt - 1, (int) ((r.getBottom() - e.position.y) / r.getHeight() * (float) cnt));
    proc.seqSlice[(size_t) stepAt (e.position.x)].store (s); repaint();
}
void PatternView::mouseDrag (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu()) draw (e); }
void PatternView::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { draw (e); return; }
    const int st = stepAt (e.position.x);
    juce::PopupMenu m; m.addSectionHeader ("STEP " + juce::String (st + 1));
    m.addItem (1, "REST"); m.addItem (2, "TIE (previous slice goes on)"); m.addItem (3, "REVERSE", true, proc.seqRev[(size_t) st].load());
    m.addSectionHeader ("WHOLE PATTERN"); m.addItem (4, "RANDOM"); m.addItem (5, "RANDOM WITH RESTS AND REVERSES"); m.addItem (6, "IN ORDER"); m.addItem (7, "BACKWARDS"); m.addItem (8, "SHUFFLE STEPS"); m.addItem (9, "NO REVERSES");
    juce::Component::SafePointer<PatternView> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [sp, st] (int c)
    {
        if (sp == nullptr || c <= 0) return;
        auto& sl = sp->proc.seqSlice; auto& rv = sp->proc.seqRev; auto& rnd = juce::Random::getSystemRandom();
        const int n = sp->steps(), cnt = std::max (1, sp->proc.sliceCount());
        if (c == 1) sl[(size_t) st].store (tk::Engine::kRest);
        else if (c == 2) sl[(size_t) st].store (tk::Engine::kTie);
        else if (c == 3) rv[(size_t) st].store (! rv[(size_t) st].load());
        else for (int i = 0; i < n; ++i)
        {
            const auto u = (size_t) i;
            if (c == 4 || c == 5) { sl[u].store (rnd.nextInt (cnt)); rv[u].store (false); }
            if (c == 5) { const float x = rnd.nextFloat(); if (x < 0.15f && i > 0) sl[u].store (tk::Engine::kRest); else if (x < 0.25f && i > 0) sl[u].store (tk::Engine::kTie); else rv[u].store (x > 0.85f); }
            if (c == 6 || c == 7) { sl[u].store (c == 6 ? i % cnt : (n - 1 - i) % cnt); rv[u].store (false); }
            if (c == 8) { const auto j = (size_t) rnd.nextInt (n); const int a = sl[u].load(); const bool b = rv[u].load(); sl[u].store (sl[j].load()); rv[u].store (rv[j].load()); sl[j].store (a); rv[j].store (b); }
            if (c == 9) rv[u].store (false);
        }
        sp->repaint();
    });
}

void EnvView::paint (juce::Graphics& g)
{
    const auto& p = pal (area);
    auto b = getLocalBounds().toFloat();
    kh::ui::glowFrame (g, b.reduced (1.0f), p.dim, false, 3.0f);
    const juce::String n (k + 1);
    tk::EnvP e;
    e.type = juce::roundToInt (rawP (proc, "e" + n + "type"));
    e.adsr = { rawP (proc, "a" + n), rawP (proc, "d" + n), rawP (proc, "s" + n), rawP (proc, "r" + n) };
    e.x1 = rawP (proc, "e" + n + "x1"); e.x2 = rawP (proc, "e" + n + "x2"); e.loop = rawP (proc, "e" + n + "loop") > 0.5f;
    const double fs = 2000.0, total = 2.0, hold = 1.4;
    tk::EnvGen gen; gen.prepare (fs); gen.setup (e); gen.on();
    auto r = b.reduced (6.0f);
    const int W = std::max (2, (int) r.getWidth()), N = (int) (fs * total);
    std::vector<float> col ((size_t) W, 0.0f);
    for (int i = 0; i < N; ++i)
    {
        if (i == (int) (hold * fs)) gen.off();
        const float v = (float) gen.tick();
        auto& c = col[(size_t) std::min (W - 1, i * W / N)];
        c = std::max (c, v);
    }
    juce::Path path;
    path.startNewSubPath (r.getX(), r.getBottom());
    for (int x = 0; x < W; ++x) path.lineTo (r.getX() + (float) x, r.getBottom() - col[(size_t) x] * r.getHeight());
    path.lineTo (r.getRight(), r.getBottom()); path.closeSubPath();
    g.setColour (p.mid.withAlpha (0.35f)); g.fillPath (path);
    g.setColour (p.bright); g.strokePath (path, juce::PathStrokeType (1.2f));
    const float xr = r.getX() + r.getWidth() * (float) (hold / total);
    g.setColour (p.dim.brighter (0.3f)); g.fillRect (xr, r.getY(), 1.0f, r.getHeight());
    g.setFont (mono (10.0f, true)); g.setColour (p.mid);
    g.drawText ("KEY UP", juce::Rectangle<float> (xr + 3.0f, r.getY(), 60.0f, 12.0f), juce::Justification::centredLeft, false);
}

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
    // sarakkeet: sivu, alue (väriteemoissa oma väri), paikka ja osiot ylhäältä alas
    struct Col { int page, area, x, y; std::vector<const char*> sections; int w = 192; };
    const int x0 = 12, colW = 192, gap = 11, rowH = 20, headH = 24;
    auto cx = [&] (int i) { return x0 + i * (colW + gap); };
    const std::vector<Col> cols = {
        { 0, 0, cx (0), 262, { "SAMPLE" } }, { 0, 1, cx (1), 262, { "LOOP", "FLATTEN", "SLICE" } }, { 0, 2, cx (2), 262, { "ENGINE" } },
        { 0, 3, cx (3), 262, { "FILTER" } }, { 0, 4, cx (4), 262, { "ENV 1" } }, { 0, 5, cx (5), 262, { "OUTPUT", "MACROS" } },
        { 1, 0, cx (0), 60, { "ENV 2" } }, { 1, 1, cx (1), 60, { "ENV 3" } }, { 1, 2, cx (2), 60, { "LFO 1" } },
        { 1, 3, cx (3), 60, { "LFO 2" } }, { 1, 4, cx (4), 60, { "LFO 3" } }, { 1, 5, cx (5), 60, { "MACROS" } },
        { 2, 1, 12, 60, { "FX 1" }, 290 }, { 2, 2, 12 + 303, 60, { "FX 2" }, 290 }, { 2, 3, 12 + 606, 60, { "FX 3" }, 290 }, { 2, 4, 12 + 909, 60, { "FX 4" }, 290 } };
    for (const auto& c : cols)
    {
        int y = c.y;
        for (auto* sec : c.sections)
        {
            const int top = y;
            y += headH;
            for (const auto& d : tk::defs())
                if (juce::String (d.section) == sec)
                {
                    auto r = std::make_unique<tkui::Row> (proc, d, c.area);
                    r->page = c.page;
                    static const juce::StringArray fresh { "mode", "stAlgo", "stWindow", "stHits", "cyLen", "cyFade", "cyKey", "digiRate", "digiBits", "digiChip", "digiClock", "digiCrunch", "digiBad", "digiHiss",
                                                           "sliceMode", "sliceSens", "sliceGrid", "sliceKey", "slicePlay", "sliceRnd",
                                                           "seqOn", "seqRate", "seqSteps", "fit", "warpOn", "stForm", "grFb", "grFbPitch", "morph", "morphType", "digiTone",
                                                           "filterOn", "grFbFilt", "amRate", "amBits", "amModel", "amLed", "amHot", "amMono" };   // v0.4.0   // v0.2.0: NEW, kunnes kehittäjä antaa luvan poistaa
                    r->fresh = fresh.contains (d.id);
                    r->setBounds (c.x, y, c.w, rowH - 2);
                    addChildComponent (*r);
                    rows.push_back (std::move (r));
                    y += rowH;
                }
            sections.push_back ({ sec, { c.x, top, c.w, y - top }, c.area, c.page });
            y += 14;
        }
    }
    // matriisi (MOD-sivun alaosa): 8 riviä, FROM x AMOUNT -> TO (x VIA)
    for (int m = 0; m < tk::kRows; ++m)
    {
        const juce::String sec = "MATRIX " + juce::String (m + 1);
        const int y = 400 + m * 30;
        static const int fx[4] = { 46, 334, 622, 930 }, fw[4] = { 280, 280, 300, 298 };
        static const char* lab[4] = { "FROM", "AMOUNT", "TO", "VIA" };
        int f = 0;
        for (const auto& d : tk::defs())
            if (juce::String (d.section) == sec && f < 4)
            {
                auto r = std::make_unique<tkui::Row> (proc, d, m % 6);
                r->page = 1; r->label = lab[f];
                r->setBounds (fx[f], y, fw[f], 24);
                addChildComponent (*r);
                rows.push_back (std::move (r));
                ++f;
            }
    }
    // verhojen muoto ja LFO-näkymät
    envViews.push_back (std::make_unique<tkui::EnvView> (proc, 0, 4)); envViews.back()->setBounds (cx (4), 262 + 24 + 8 * 20 + 8, colW, 100);
    envViews.push_back (std::make_unique<tkui::EnvView> (proc, 1, 0)); envViews.back()->setBounds (cx (0), 60 + 24 + 8 * 20 + 8, colW, 110);
    envViews.push_back (std::make_unique<tkui::EnvView> (proc, 2, 1)); envViews.back()->setBounds (cx (1), 60 + 24 + 8 * 20 + 8, colW, 110);
    for (auto& v : envViews) addChildComponent (*v);
    for (int k = 0; k < tk::kLfos; ++k)
    {
        lfoViews.push_back (std::make_unique<tkui::LfoView> (proc, k, 2 + k));
        lfoViews.back()->setBounds (cx (2 + k), 60 + 24 + 8 * 20 + 8, colW, 110);
        addChildComponent (*lfoViews.back());
    }
    pattern = std::make_unique<tkui::PatternView> (proc, 2); pattern->setBounds (cx (2), 552, colW * 2 + gap, 132); addChildComponent (*pattern);
    for (int k = 0; k < tk::kFxSlots; ++k)
        for (int d = -1; d <= 1; d += 2)
        {
            if ((k == 0 && d < 0) || (k == tk::kFxSlots - 1 && d > 0)) continue;
            auto b = std::make_unique<juce::TextButton> (d < 0 ? juce::String::fromUTF8 ("◀ MOVE") : juce::String::fromUTF8 ("MOVE ▶"));
            b->setBounds (12 + k * 303 + (d < 0 ? 0 : 290 - 86), 60 + 24 + 5 * 20 + 10, 86, 22);
            b->setTooltip (juce::String::fromUTF8 ("Vaihda tämän efektipaikan paikkaa viereisen kanssa (järjestys sarjassa)."));
            b->onClick = [this, k, d] { proc.swapFx (k, k + d); layoutDynamic (true); };
            addChildComponent (*b);
            moveBtns.push_back (std::move (b));
        }
    for (auto* b : { &loadBtn, &loopBtn, &themeBtn, &mainBtn, &modBtn, &fxBtn, &editBtn, &undoBtn, &presetBtn }) addAndMakeVisible (*b);
    editBtn.setTooltip (juce::String::fromUTF8 ("Samplen muokkaus: rajaus, hiljaisuuden poisto, normalisointi, häivytys, kääntö, saumaton looppi, äärivenytys, RESAMPLE (nykyinen ääni uudeksi sampleksi) ja WAV-vienti. Muokattu sample tallentuu projektin mukana, alkuperäinen tiedosto ei muutu."));
    undoBtn.setTooltip (juce::String::fromUTF8 ("Kumoaa viimeisen EDIT-toiminnon: sample ja säädöt palaavat sitä edeltäneeseen tilaan (8 askelta)."));
    addChildComponent (bBtn);
    addAndMakeVisible (recBtn);
    recBtn.setTooltip (juce::String::fromUTF8 ("Äänittää Taikinan sisääntulosta uuden samplen: REC virittää, äänitys alkaa ensimmäisestä äänestä ja loppuu STOPista tai 60 sekunnin jälkeen. Isännässä ääni pitää reitittää Taikinan sisääntuloon. UNDO palauttaa entisen samplen."));
    recBtn.onClick = [this] { const auto m = proc.toggleRecord(); if (m.isNotEmpty()) status (m); };
    presetBtn.setTooltip (juce::String::fromUTF8 ("Valmiit lähtökohdat: vaihtaa säädöt, ei samplea eikä sen alue- ja looppikohtia. UNDO palauttaa entiset säädöt."));
    presetBtn.onClick = [this] { showPresetMenu(); };
    bBtn.setTooltip (juce::String::fromUTF8 ("MORPHin toinen sample. Myös EDIT-valikosta: nykyinen sample B:ksi ja A:n ja B:n vaihto."));
    bBtn.onClick = [this] { chooseFileB(); };
    editBtn.onClick = [this] { showEditMenu(); };
    undoBtn.onClick = [this] { status (proc.undo()); wave.repaint(); };
    undoBtn.setEnabled (proc.canUndo());
    fxBtn.setTooltip (juce::String::fromUTF8 ("Efektit: neljä vapaata paikkaa sarjassa ja niiden jälkeen efektimoduuli: väri, liike, outo, viive ja kaiku (63 efektiä)."));
    fxBtn.onClick = [this] { setPage (2); };
    loadBtn.setTooltip (juce::String::fromUTF8 ("Lataa sample (WAV, AIFF, FLAC, OGG, MP3). Tiedoston voi myös vetää ikkunaan."));
    loopBtn.setTooltip (juce::String::fromUTF8 ("AUTO LOOP: hakee nykyisten LOOP START- ja LOOP END -kohtien läheltä kohdat, joissa aaltomuoto jatkuu samassa vaiheessa (naksahdukseton looppi). Sävelkorkeisella samplella loopin pituus pyöristetään kokonaisiin värähtelyjaksoihin. Kytkee loopin päälle."));
    themeBtn.setTooltip (juce::String::fromUTF8 ("Väriteema (koneen asetus, sama kaikissa projekteissa)."));
    mainBtn.setTooltip (juce::String::fromUTF8 ("Pääsivu: sample, looppi, moottori, suodin, VCA-verho, ulostulo ja makrot."));
    modBtn.setTooltip (juce::String::fromUTF8 ("Modulaatio: ENV 2-3, LFO 1-3 (STEP SEQ piirretään täällä) ja 8-rivinen modulaatiomatriisi."));
    loadBtn.onClick = [this] { chooseFile(); };
    loopBtn.onClick = [this] { status (proc.autoLoop()); wave.repaint(); };
    mainBtn.onClick = [this] { setPage (0); };
    modBtn.onClick = [this] { setPage (1); };
    themeBtn.onClick = [this]
    {
        juce::PopupMenu m;
        for (int t = 0; t < kh::ui::numThemes(); ++t) m.addItem (t + 1, kh::ui::themeNames()[t], true, t == proc.theme());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&themeBtn), [this] (int r) { if (r > 0) { proc.setTheme (r - 1); applyTheme(); } });
    };
    addChildComponent (module); module.setBounds (12, 276, kW - 24, 412); module.asetaFontti (tkui::mono (12.0f));
    setSize (kW, kH);
    layoutEngine();
    layoutDynamic (true);
    setPage (0);
    setWantsKeyboardFocus (false);
    startTimerHz (30);
    if (proc.lastError.isNotEmpty()) status (proc.lastError);
}
TaikinaEditor::~TaikinaEditor() { setLookAndFeel (nullptr); }

void TaikinaEditor::setPage (int pg)
{
    page = juce::jlimit (0, 2, pg);
    for (auto& r : rows) r->setVisible (r->page == page && r->shown);
    wave.setVisible (page == 0); shownStep = -2;
    for (int k = 0; k < (int) envViews.size(); ++k) envViews[(size_t) k]->setVisible (k == 0 ? page == 0 : page == 1);
    for (auto& b : moveBtns) b->setVisible (page == 2);
    module.setVisible (page == 2);
    fxBtn.setToggleState (page == 2, juce::dontSendNotification);
    for (auto& v : lfoViews) v->setVisible (page == 1);
    mainBtn.setToggleState (page == 0, juce::dontSendNotification);
    modBtn.setToggleState (page == 1, juce::dontSendNotification);
    repaint();
}

// ENGINE-sarake: vain valitun moottorin säätimet, ylhäältä alas
void TaikinaEditor::layoutEngine()
{
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("mode")->load());
    if (m == shownMode) return;
    shownMode = m;
    static const std::vector<std::vector<const char*>> show = {
        {},                                                                                          // CLASSIC
        { "stAlgo", "scan", "speed", "fit", "warpOn", "formant", "stForm", "stWindow", "stHits" },                              // STRETCH
        { "scan", "speed", "fit", "warpOn", "grSize", "grDensity", "grSpray", "grPitchRnd", "grPanRnd", "grReverse", "grFb", "grFbPitch", "grFbFilt" },  // GRAIN
        { "scan", "speed", "fit", "warpOn", "blur", "shimmer" },                                                      // FREEZE
        { "scan", "speed", "fit", "warpOn", "rsPartials", "rsWave", "rsGlide", "blur", "rsStretch", "rsSlice" },      // RESYNTH
        { "digiRate", "digiBits", "digiChip", "digiClock", "digiCrunch", "digiTone", "digiBad", "digiHiss" },    // C64 DIGI
        { "scan", "speed", "fit", "warpOn", "cyLen", "cyFade", "cyKey" },                             // CYCLIC
        { "morph", "morphType", "scan", "speed", "fit", "warpOn", "blur", "shimmer" },               // MORPH
        { "amRate", "amBits", "amModel", "amLed", "amHot", "amMono" } };                             // AMIGA
    const auto& list = show[(size_t) juce::jlimit (0, (int) show.size() - 1, m)];
    juce::Rectangle<int> area;
    for (auto& s : sections) if (s.name == "ENGINE") area = s.r;
    int y = area.getY() + 24;
    for (auto& r : rows)
    {
        if (juce::String (r->def.section) != "ENGINE") continue;
        int at = -1; for (size_t i = 0; i < list.size(); ++i) if (juce::String (list[i]) == r->def.id) at = (int) i;
        r->shown = at >= 0;
        r->setVisible (r->shown && r->page == page);
        if (at >= 0) r->setTopLeftPosition (area.getX(), y + at * 20);
    }
    repaint();
}

// verhot ja LFO:t: rivit ja niiden nimet tyypin mukaan
void TaikinaEditor::layoutDynamic (bool force)
{
    static const char* secs[10] = { "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "LFO 3", "FX 1", "FX 2", "FX 3", "FX 4" };
    bool any = false;
    for (int j = 0; j < 10; ++j)
    {
        const int k = j < 6 ? j % 3 : j - 6;
        const int kind = j < 3 ? 0 : j < 6 ? 1 : 2;
        const juce::String tid = (kind == 0 ? "e" : kind == 1 ? "l" : "fx") + juce::String (k + 1) + "type";
        const int type = juce::roundToInt (proc.apvts.getRawParameterValue (tid)->load());
        if (! force && type == dynTypes[j]) continue;
        dynTypes[j] = type; any = true;
        const auto list = kind == 0 ? tk::envRows (k, type) : kind == 1 ? tk::lfoRows (k, type) : tk::fxRows (k, type);
        for (const auto& s : sections)
        {
            if (s.name != secs[j]) continue;
            for (auto& r : rows)
            {
                if (juce::String (r->def.section) != secs[j] || r->page != s.page) continue;
                int at = -1; for (size_t i = 0; i < list.size(); ++i) if (list[i].id == r->def.id) at = (int) i;
                r->shown = at >= 0;
                if (at >= 0 && kind == 2)
                {
                    const juce::String id (r->def.id);
                    const int field = id.endsWith ("a") ? 1 : id.endsWith ("b") ? 2 : id.endsWith ("c") ? 3 : 0;
                    if (field > 0) r->fmt = [type, field] (float v) { return tk::u8 (tk::fxText (type, field, v).c_str()); };
                    else r->fmt = nullptr;
                }
                if (at >= 0) { r->label = list[(size_t) at].label; r->bi = list[(size_t) at].bi; r->setTopLeftPosition (s.r.getX(), s.r.getY() + 24 + at * 20); r->repaint(); }
                r->setVisible (r->shown && r->page == page);
            }
        }
    }
    if (any) repaint();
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
    mainBtn.setBounds (440, 14, 62, 24);
    modBtn.setBounds (508, 14, 62, 24);
    fxBtn.setBounds (576, 14, 62, 24);
    undoBtn.setBounds (loadBtn.getX() - 8 - 64, 14, 64, 24);
    editBtn.setBounds (undoBtn.getX() - 8 - 64, 14, 64, 24);
    presetBtn.setBounds (editBtn.getX() - 8 - 78, 14, 78, 24);
    recBtn.setBounds (presetBtn.getX() - 8 - 68, 14, 68, 24);
    bBtn.setBounds (418 + 126, 262 + 24 + 8 * 20 + 8, 66, 22);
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
    for (auto* b : { &recBtn, &presetBtn, &editBtn, &undoBtn })   // NEW-merkki napin yläreunaan
        kh::ui::newBadge (g, p, juce::Rectangle<float> ((float) b->getRight() - 26.0f, (float) b->getY() - 11.0f, 26.0f, 9.0f), tkui::mono (8.5f, true), false);
    // osiot
    for (const auto& s : sections)
    {
        if (s.page != page) continue;
        const auto& sp = tkui::pal (s.area);
        g.setColour (sp.colored ? sp.mid : sp.dim.brighter (0.4f)); g.setFont (tkui::mono (13.0f, true));
        g.drawText (s.name, s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomLeft);
        g.setColour (sp.dim); g.fillRect (s.r.getX(), s.r.getY() + 19, s.r.getWidth(), 1);
    }
    // ENGINE-sarakkeen otsikko ja ohje (CLASSIC: ei omia säätimiä)
    for (const auto& s : sections)
        if (s.name == "ENGINE" && page == 0)
        {
            const auto& sp = tkui::pal (s.area);
            g.setFont (tkui::mono (13.0f, true)); g.setColour (sp.bright);
            g.drawText (tk::u8 (tk::modeNames()[(size_t) juce::jlimit (0, tk::emCount - 1, shownMode)]), s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomRight);
            if (shownMode == tk::emClassic)
            {
                g.setFont (tkui::mono (12.0f)); g.setColour (sp.mid);
                g.drawFittedText (juce::String::fromUTF8 ("Pitch and speed together,\nlike a classic sampler.\n\nSTRETCH: pitch and time\nseparately (formants kept).\nGRAIN: grain cloud.\nFREEZE: held spectrum.\nRESYNTH: oscillator bank.\nC64 DIGI: 4-bit $D418 grit.\nCYCLIC: metallic old-school\ntime stretch.\nMORPH: melts into sample B.\nAMIGA: 8-bit tracker disk."), s.r.getX() + 4, s.r.getY() + 28, s.r.getWidth() - 8, 200, juce::Justification::topLeft, 12);
            }
        }
    if (page == 0 && shownMode == tk::emAmiga)
        if (const auto S = proc.currentSample())
        {
            const auto v = [this] (const char* id) { return (double) proc.apvts.getRawParameterValue (id)->load(); };
            const double by = amiga::diskBytes (std::abs (v ("end") - v ("start")) * S->length / S->rate, v ("amRate"), v ("amMono") > 0.5, S->channels);
            g.setFont (tkui::mono (12.0f)); g.setColour (tkui::pal (2).mid);
            g.drawFittedText ("SIZE " + juce::String (by / 1024.0, 1) + " KB\n" + (by <= amiga::kDisk ? "fits on a floppy (880 KB)" : juce::String (by / amiga::kDisk, 1) + " floppies!"), 422, 262 + 24 + 6 * 20 + 8, 184, 34, juce::Justification::topLeft, 2);
        }
    if (page == 0 && shownMode == tk::emMorph)
    {
        const auto& sp = tkui::pal (2); const auto B = proc.currentSampleB();
        g.setFont (tkui::mono (12.0f)); g.setColour (B ? sp.bright : sp.mid);
        g.drawFittedText (B ? "B: " + tk::u8 (B->name.c_str()) + (B->rootHz > 20.0 ? "  " + tk::noteName (juce::roundToInt (B->rootNote)) : juce::String()) : juce::String ("B: empty (only A is heard)"), 423, 262 + 24 + 8 * 20 + 6, 118, 28, juce::Justification::centredLeft, 2);
    }
    if (page == 1)
    {
        // LFO:jen otsikossa tyyppi, matriisin otsikko ja rivinumerot
        for (const auto& s : sections)
            if (s.page == 1 && (s.name.startsWith ("LFO") || s.name.startsWith ("ENV")))
            {
                const auto& sp = tkui::pal (s.area);
                const juce::String tid = (s.name.startsWith ("ENV") ? "e" : "l") + s.name.getLastCharacters (1) + "type";
                const int t = juce::roundToInt (proc.apvts.getRawParameterValue (tid)->load());
                const auto& nm = s.name.startsWith ("ENV") ? tk::envTypeNames() : tk::lfoTypeNames();
                g.setFont (tkui::mono (13.0f, true)); g.setColour (sp.bright);
                g.drawText (tk::u8 (nm[(size_t) juce::jlimit (0, (int) nm.size() - 1, t)]), s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomRight);
            }
        g.setFont (tkui::mono (13.0f, true)); g.setColour (p.colored ? p.mid : p.dim.brighter (0.4f));
        g.drawText ("MOD MATRIX", 12, 374, 300, 18, juce::Justification::bottomLeft);
        g.setColour (p.dim); g.fillRect (12, 393, kW - 24, 1);
        g.setFont (tkui::mono (12.0f)); g.setColour (p.mid);
        g.drawText (juce::String::fromUTF8 ("FROM × AMOUNT → TO   (× VIA: e.g. MOD WHEEL sets the depth)"), 320, 374, 700, 18, juce::Justification::bottomLeft);
        for (int m = 0; m < tk::kRows; ++m)
        {
            const auto& sp = tkui::pal (m % 6);
            g.setFont (tkui::mono (14.0f, true)); g.setColour (sp.bright);
            g.drawText (juce::String (m + 1), 12, 400 + m * 30, 28, 24, juce::Justification::centred);
        }
        // makrosarakkeen ohje
        for (const auto& s : sections)
            if (s.page == 1 && s.name == "MACROS")
            {
                g.setFont (tkui::mono (12.0f)); g.setColour (tkui::pal (s.area).mid);
                g.drawFittedText (juce::String::fromUTF8 ("Macros are matrix sources.\nOne macro can move many\ntargets: map it in the\nmatrix below, automate it\nin the host."), s.r.getX() + 4, s.r.getBottom() + 8, s.r.getWidth() - 8, 90, juce::Justification::topLeft, 6);
            }
    }
    if (page == 2)
    {
        for (const auto& s : sections)
            if (s.page == 2)
            {
                const auto& sp = tkui::pal (s.area);
                const int t = juce::roundToInt (proc.apvts.getRawParameterValue ("fx" + s.name.getLastCharacters (1) + "type")->load());
                g.setFont (tkui::mono (13.0f, true)); g.setColour (sp.bright);
                g.drawText (tk::u8 (tk::fxTypeNames()[(size_t) juce::jlimit (0, tk::fxCount - 1, t)]), s.r.getX(), s.r.getY(), s.r.getWidth(), 18, juce::Justification::bottomRight);
            }
        // signaalitie
        const int y = 228;
        const juce::StringArray box { "SAMPLE", "ENGINE", "FILTER", "ENV 1", "FX 1", "FX 2", "FX 3", "FX 4", "MODULE", "OUT" };
        const int bw = 100, gp = (kW - 24 - box.size() * bw) / (box.size() - 1);
        for (int i = 0; i < box.size(); ++i)
        {
            const int x = 12 + i * (bw + gp);
            juce::String txt = box[i];
            int area = -1;
            if (i >= 4 && i <= 7)
            {
                const int t = juce::roundToInt (proc.apvts.getRawParameterValue ("fx" + juce::String (i - 3) + "type")->load());
                txt = t == tk::fxOff ? juce::String ("-") : tk::u8 (tk::fxTypeNames()[(size_t) juce::jlimit (0, tk::fxCount - 1, t)]);
                area = i - 3;
            }
            const auto& sp = tkui::pal (area);
            kh::ui::glowFrame (g, juce::Rectangle<float> ((float) x, (float) y, (float) bw, 40.0f), sp.mid, i >= 4 && i <= 7 && txt != "-", 3.0f);
            g.setFont (tkui::mono (12.0f, true)); g.setColour (sp.bright);
            g.drawFittedText (txt, x + 4, y, bw - 8, 40, juce::Justification::centred, 2);
            if (txt == "MODULE") kh::ui::newBadge (g, p, juce::Rectangle<float> ((float) (x + bw) - 27.0f, (float) y - 4.0f, 26.0f, 9.0f), tkui::mono (8.5f, true), false);
            if (i + 1 < box.size()) { g.setColour (p.mid); g.fillRect (x + bw + 4, y + 20, gp - 8, 1); g.drawText (">", x + bw + gp - 10, y + 12, 10, 16, juce::Justification::centred); }
        }
        g.setFont (tkui::mono (12.0f)); g.setColour (p.mid);
    }
    // tilarivi
    g.setColour (p.dim); g.fillRect (0, kH - 28, kW, 1);
    g.setFont (tkui::mono (12.5f)); g.setColour (p.mid);
    const bool fresh = statusAt != 0 && juce::Time::getMillisecondCounter() - statusAt < 8000;
    g.drawText (fresh ? statusText : page == 1 ? juce::String ("draw STEP SEQ steps with the mouse   right-click a step view = random / ramps / clear   drag rows   double-click = default")
                                               : juce::String ("drag S / E / LS / LE in the waveform   drag rows   double-click = default   right-click = list   shift = fine"),
                14, kH - 26, kW - 200, 24, juce::Justification::centredLeft);
    g.setColour (p.bright);
    g.drawText ("VOICES " + juce::String (juce::jmax (0, seenVoices)), kW - 150, kH - 26, 136, 24, juce::Justification::centredRight);
    if (dropHover) { g.setColour (p.bright.withAlpha (0.25f)); g.fillRect (getLocalBounds()); g.setColour (p.bright); g.setFont (tkui::mono (20.0f, true)); g.drawText ("DROP TO LOAD", getLocalBounds(), juce::Justification::centred); }
}

void TaikinaEditor::timerCallback()
{
    if (page == 0 && shownMode == tk::emAmiga) repaint (422, 414, 184, 34);   // levykkeen koko seuraa säätimiä
    const int v = proc.sampleVersion.load();
    if (v != seenVersion) { seenVersion = v; wave.repaint(); undoBtn.setEnabled (proc.canUndo()); if (shownMode == tk::emMorph) repaint(); }
    if (const float pp = proc.playPos.load(); std::abs (pp - seenPos) > 1e-5f) { seenPos = pp; if (page == 0) wave.repaint(); }
    {
        // palojen rajat ja himmeät rivit, kun SLICE-säädöt muuttuvat (myös automaatiosta)
        auto rv = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        const int m = juce::roundToInt (rv ("sliceMode"));
        const int key = m + 4 * juce::roundToInt (rv ("sliceSens") * 1000.0f) + 8192 * juce::roundToInt (rv ("sliceGrid")) + 65536 * juce::roundToInt (rv ("sliceKey"));
        if (key != shownSlice) { shownSlice = key; wave.repaint(); }
        const auto smp = proc.currentSample();
        const int algo = juce::roundToInt (rv ("stAlgo")); const bool poly = smp != nullptr && (algo == tk::saPoly || smp->marks.empty() || (algo == tk::saAuto && ! smp->melodic()));
        for (auto& r : rows)
        {
            const juce::String id (r->def.id); bool dim;
            if (id == "seqOn") dim = m == tk::slOff;
            else if (id == "seqRate" || id == "seqSteps") dim = m == tk::slOff || rv ("seqOn") < 0.5f;
            else if (id == "stForm") dim = ! poly;
            else if (id == "sliceSens") dim = m != tk::slHits;
            else if (id == "sliceGrid") dim = m != tk::slGrid;
            else if (id == "sliceKey" || id == "slicePlay" || id == "sliceRnd") dim = m == tk::slOff;
            else if (id == "formant") dim = poly && rv ("stForm") < 0.5f;
            else if (id == "stWindow" || id == "stHits") dim = ! poly;
            else if (id == "keytrack") dim = m != tk::slOff;
            else if (id == "fkey") dim = m != tk::slOff || rv ("filterOn") < 0.5f;
            else if (id == "grFbFilt") dim = rv ("filterOn") < 0.5f;
            else continue;
            if (dim != r->dimmed) { r->dimmed = dim; r->repaint(); }
        }
    }
    if (const int jv = proc.jobVersion.load(); jv != seenJob) { seenJob = jv; if (proc.jobMsg.isNotEmpty()) status (proc.jobMsg); undoBtn.setEnabled (proc.canUndo()); }
    {
        const int rs = proc.recState.load(), key = rs * 1000 + (rs == 2 ? (int) (proc.recSeconds() * 2.0) : 0);
        if (key != shownRec) { shownRec = key; recBtn.setButtonText (rs == 1 ? "WAIT" : rs == 2 ? "STOP " + juce::String ((int) proc.recSeconds()) : "REC"); }
        const int fo = proc.apvts.getRawParameterValue ("filterOn")->load() > 0.5f ? 1 : 0;
        if (fo != shownFilt)
        {
            shownFilt = fo;
            for (auto& r : rows) if (juce::String (r->def.section) == "FILTER" && juce::String (r->def.id) != "filterOn" && juce::String (r->def.id) != "luonne" && juce::String (r->def.id) != "fkey") { r->dimmed = fo == 0; r->repaint(); }
        }
    }
    const int vo = proc.voicesLit.load();
    if (vo != seenVoices) { seenVoices = vo; repaint (kW - 160, kH - 28, 160, 28); }
    // CHARACTER himmeänä, kun suodin ei käytä sitä
    const int ft = juce::roundToInt (proc.apvts.getRawParameterValue ("ftype")->load());
    for (auto& r : rows)
        if (juce::String (r->def.id) == "luonne") { const bool d = ! kh::Suodin::usesLuonne (ft) || proc.apvts.getRawParameterValue ("filterOn")->load() < 0.5f; if (d != r->dimmed) { r->dimmed = d; r->repaint(); } }
        else if (juce::String (r->def.id) == "root") { const bool d = proc.apvts.getRawParameterValue ("autoRoot")->load() > 0.5f; if (d != r->dimmed) { r->dimmed = d; r->repaint(); } }
    layoutEngine();
    layoutDynamic();
    {
        auto rv = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        const bool pv = page == 0 && rv ("seqOn") > 0.5f && rv ("sliceMode") > 0.5f;
        if (pattern->isVisible() != pv) pattern->setVisible (pv);
        const int st = proc.seqShown.load() + 100 * juce::roundToInt (rv ("seqSteps")) + 10000 * juce::roundToInt (rv ("sliceGrid")) + 100000 * juce::roundToInt (rv ("sliceMode"));
        if (pv && st != shownStep) { shownStep = st; pattern->repaint(); }
        const bool mb = page == 0 && shownMode == tk::emMorph;
        if (bBtn.isVisible() != mb) { bBtn.setVisible (mb); repaint(); }
        const int wk = rv ("warpOn") > 0.5f ? 1 : 0; if (wk != shownWarp) { shownWarp = wk; wave.repaint(); }
    }
    if (page == 1) for (auto& lv : lfoViews) lv->push();
    for (auto& ev : envViews) if (ev->isVisible()) ev->repaint();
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
void TaikinaEditor::showPresetMenu()
{
    juce::PopupMenu m; juce::String grp;
    m.addSectionHeader ("MUTATE (random changes to the current sound)");
    m.addItem (1001, "MUTATE A LITTLE"); m.addItem (1002, "MUTATE A LOT");
    const auto& ps = tk::presets();
    for (int i = 0; i < (int) ps.size(); ++i)
    {
        if (grp != ps[(size_t) i].group) { grp = ps[(size_t) i].group; m.addSectionHeader (grp); }
        m.addItem (i + 1, ps[(size_t) i].name);
    }
    juce::Component::SafePointer<TaikinaEditor> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [sp] (int r)
    {
        if (sp == nullptr || r <= 0) return;
        sp->status (r == 1001 ? sp->proc.mutate (0.07f) : r == 1002 ? sp->proc.mutate (0.25f) : sp->proc.applyPreset (r - 1)); sp->undoBtn.setEnabled (sp->proc.canUndo()); sp->wave.repaint();
    });
}
void TaikinaEditor::chooseFileB()
{
    chooser = std::make_unique<juce::FileChooser> ("Load sample B", proc.samplePath.existsAsFile() ? proc.samplePath.getParentDirectory() : juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<TaikinaEditor> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (sp != nullptr && f.existsAsFile()) sp->status (sp->proc.loadSampleB (f) ? "SAMPLE B: " + f.getFileName() : sp->proc.lastError);
    });
}
void TaikinaEditor::showEditMenu()
{
    using P = TaikinaProcessor;
    const bool has = proc.currentSample() != nullptr;
    juce::PopupMenu m, st, rs;
    st.addItem (P::edExtreme4 + 1, "x4"); st.addItem (P::edExtreme8 + 1, "x8"); st.addItem (P::edExtreme16 + 1, "x16");
    for (int i : { 1, 2, 4, 8, 16 }) { rs.addItem (100 + i, "HOLD " + juce::String (i) + " s, WITH FX"); }
    rs.addSeparator();
    for (int i : { 1, 2, 4, 8, 16 }) { rs.addItem (200 + i, "HOLD " + juce::String (i) + " s, WITHOUT FX"); }
    m.addSectionHeader ("SAMPLE");
    m.addItem (P::edCrop + 1, "CROP TO S - E", has); m.addItem (P::edTrim + 1, "TRIM SILENCE", has);
    m.addItem (P::edNormalize + 1, "NORMALIZE", has); m.addItem (P::edFade + 1, "FADE EDGES", has); m.addItem (P::edReverse + 1, "REVERSE", has);
    m.addSectionHeader ("SPECTRUM");
    m.addItem (P::edKeepTone + 1, "KEEP TONE (hits and clicks out)", has); m.addItem (P::edKeepHits + 1, "KEEP HITS (tones out)", has);
    m.addItem (P::edGate + 1, "SPECTRAL GATE (noise and tails out)", has); m.addItem (P::edBlur + 1, "SPECTRAL BLUR", has);
    m.addSectionHeader ("CREATE");
    m.addItem (P::edSeamless + 1, "SEAMLESS LOOP (whole sample)", has);
    m.addSubMenu ("EXTREME STRETCH", st, has); m.addSubMenu ("RESAMPLE CURRENT SOUND", rs, has);
    m.addSectionHeader ("SAMPLE B (MORPH)");
    m.addItem (310, "LOAD B..."); m.addItem (311, "USE THIS SAMPLE AS B", has); m.addItem (312, "SWAP A AND B", has && proc.currentSampleB() != nullptr);
    m.addSectionHeader ("FILE");
    m.addItem (300, "EXPORT WAV (next number)", has); m.addItem (302, "EXPORT SLICES + GROOVE MIDI (kit folder)", has); m.addItem (301, "OPEN EXPORT FOLDER", proc.exportDir().isDirectory());
    juce::Component::SafePointer<TaikinaEditor> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&editBtn), [sp] (int r)
    {
        if (sp == nullptr || r <= 0) return;
        auto& p = sp->proc;
        if (r == 301) { p.exportDir().revealToUser(); return; }
        if (r == 310) { sp->chooseFileB(); return; }
        // raskaat työt taustalle: ikkuna ei jäädy, valmis viesti tulee ajastimen kautta
        const auto msg = r == 311 ? p.copyToB() : r == 312 ? p.swapAB() : r == 300 ? p.exportWav() : r == 302 ? p.exportSlices()
                       : r > 200 ? p.resample (r - 200, false, true) : r > 100 ? p.resample (r - 100, true, true) : p.edit ((P::EditOp) (r - 1), true);
        sp->status (msg);
    });
}
void TaikinaEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load sample", proc.samplePath.existsAsFile() ? proc.samplePath.getParentDirectory() : juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp = juce::Component::SafePointer<TaikinaEditor> (this)] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (sp != nullptr && f.existsAsFile()) sp->status (sp->proc.loadSample (f) ? "LOADED " + f.getFileName() : sp->proc.lastError);
    });
}
