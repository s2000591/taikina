#pragma once
// Taikina: käyttöliittymä Pumin päätetyyliin (teemat kirjaston ui/Teemat.h:sta).
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "ui/Tooltip.h"
#include "ui/Teemat.h"

namespace tkui
{
const kh::ui::Pal& pal (int area = -1);   // nykyisen teeman paletti alueelle (sarake)
void setTheme (int t);
juce::Font mono (float h, bool medium = false);
juce::Font title (float h);

// parametririvi: nimi vasemmalla, arvo oikealla, palkki taustalla (Pumin BarRow)
class Row : public juce::Component, public juce::SettableTooltipClient
{
public:
    Row (TaikinaProcessor& p, const tk::Def& d, int area);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    const tk::Def& def;
    bool fresh = false;      // NEW-merkki (uusi ominaisuus testattavaksi)
    bool dimmed = false;     // ei vaikutusta nykyisillä valinnoilla
    juce::String label;      // näyttönimi tyypin mukaan (tyhjä = def.name)
    bool bi = false;         // 0..1-arvo näytetään -100..+100
    int page = 0;            // sivu (0 = MAIN, 1 = MOD)
    bool shown = true;       // dynaaminen näkyvyys (tyypin mukaan)
    std::function<juce::String (float)> fmt;   // arvon näyttö tyypin mukaan (tyhjä = oletus)
private:
    float value() const;
    void setValue (float v);
    void step (int d);
    juce::RangedAudioParameter* prm;
    std::unique_ptr<juce::ParameterAttachment> att;
    int area;
    float dragStartNorm = 0.0f;
    bool dragging = false;
};

// aaltomuoto, alku / loppu ja loopin merkit (vedettävät)
class WaveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WaveView (TaikinaProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // WARP: merkki lisää / pois
    std::function<void()> onLoad;
private:
    float get (const char* id) const;
    void set (const char* id, float v);
    int hit (float x) const;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (8.0f, 22.0f).withTrimmedBottom (-12.0f); }
    TaikinaProcessor& proc;
    int dragging = -1;
    juce::RangedAudioParameter* dragPrm = nullptr;
    // WARP
    bool warpOn() const;
    int warpHit (float x) const;      // merkin numero tai -1
    int warpSeg = -1, warpMark = -1; float spdStart = 1.0f;
};

// SLICE-kuvio: askeleet vaakaan, palat pystyyn. Vedä = piirrä, oikea klikkaus = tauko, sidos, takaperin ja valmiit kuviot.
class PatternView : public juce::Component, public juce::SettableTooltipClient
{
public:
    PatternView (TaikinaProcessor& p, int area);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    int steps() const;
    int stepAt (float x) const;
    void draw (const juce::MouseEvent&);
    juce::Rectangle<float> grid() const { return getLocalBounds().toFloat().reduced (6.0f).withTrimmedTop (14.0f); }
    TaikinaProcessor& proc; int area;
};

// LFO:n näkymä: STEP SEQ -kuvion piirto (vedä = piirrä, oikea klikkaus = valikko) tai muilla tyypeillä arvon jälki
class LfoView : public juce::Component, public juce::SettableTooltipClient
{
public:
    LfoView (TaikinaProcessor& p, int k, int area);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void push();   // ajastimelta: uusi arvo jälkeen
private:
    bool isSteps() const;
    int numSteps() const;
    void draw (const juce::MouseEvent&);
    TaikinaProcessor& proc;
    int k, area, lastStep = -1;
    std::array<float, 160> hist {}; int head = 0;
};

// verhon muoto (simuloitu nykyisillä säädöillä: 1,5 s pidetty, sitten päästö)
class EnvView : public juce::Component
{
public:
    EnvView (TaikinaProcessor& p, int kk, int a) : proc (p), k (kk), area (a) {}
    void paint (juce::Graphics&) override;
private:
    TaikinaProcessor& proc;
    int k, area;
};

class Look : public juce::LookAndFeel_V4
{
public:
    Look() { refresh(); }
    void refresh();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> p, juce::Rectangle<int> a) override { return kh::ui::tooltipBounds (t, p, a); }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override { kh::ui::drawTooltip (*this, g, t, w, h); }
    juce::Font getPopupMenuFont() override { return mono (15.0f); }
    // efektimoduulin osat (kirjaston EfektiPaneeli): väri paikan alueesta
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawGroupComponentOutline (juce::Graphics&, int w, int h, const juce::String&, const juce::Justification&, juce::GroupComponent&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return mono (13.0f); }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return mono (13.0f, true); }
};
} // namespace tkui

class TaikinaEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit TaikinaEditor (TaikinaProcessor&);
    ~TaikinaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    static constexpr int kW = 1240, kH = 720;
    void layoutEngine();   // ENGINE-sarakkeen rivit valitun moottorin mukaan
    void layoutDynamic (bool force = false);   // verhojen ja LFO:jen rivit tyypin mukaan
    void setPage (int p);
    int shownMode = -1, page = 0;
    void status (const juce::String& s) { statusText = s; statusAt = juce::Time::getMillisecondCounter(); repaint (0, kH - 28, kW, 28); }
    void applyTheme();
    void refreshNow() { timerCallback(); }   // kuvakaappaukset: ajastin ei ehdi käydä

private:
    void timerCallback() override;
    void chooseFile();
    TaikinaProcessor& proc;
    tkui::Look look;
    juce::TooltipWindow tips { this, 600 };
    tkui::WaveView wave;
    std::vector<std::unique_ptr<tkui::Row>> rows;
    struct Section { juce::String name; juce::Rectangle<int> r; int area; int page; };
    std::vector<Section> sections;
    juce::TextButton loadBtn { "LOAD" }, loopBtn { "AUTO LOOP" }, themeBtn { "THEME" }, mainBtn { "MAIN" }, modBtn { "MOD" }, fxBtn { "FX" }, editBtn { "EDIT" }, undoBtn { "UNDO" }, presetBtn { "PRESETS" }, bBtn { "LOAD B" }, recBtn { "REC" };
    int seenJob = 0, shownRec = -1, shownFilt = -1;
    std::unique_ptr<tkui::PatternView> pattern; int shownStep = -2, shownWarp = -1;
    void showPresetMenu();
    void chooseFileB();
    void showEditMenu();
    kh::ui::EfektiPaneeli module { proc.apvts };               // efektimoduuli FX-sivun alaosassa
    std::vector<std::unique_ptr<juce::TextButton>> moveBtns;   // efektipaikan siirto vasemmalle / oikealle
    std::vector<std::unique_ptr<tkui::LfoView>> lfoViews;
    std::vector<std::unique_ptr<tkui::EnvView>> envViews;
    int dynTypes[10] { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String statusText; juce::uint32 statusAt = 0;
    int seenVersion = -1, seenVoices = -1, shownSlice = -1; float seenPos = -1.0f;
    bool dropHover = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TaikinaEditor)
};
