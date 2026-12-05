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
    std::function<void()> onLoad;
private:
    float get (const char* id) const;
    void set (const char* id, float v);
    int hit (float x) const;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (8.0f, 22.0f).withTrimmedBottom (-12.0f); }
    TaikinaProcessor& proc;
    int dragging = -1;
    juce::RangedAudioParameter* dragPrm = nullptr;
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
    int shownMode = -1;
    void status (const juce::String& s) { statusText = s; statusAt = juce::Time::getMillisecondCounter(); repaint (0, kH - 28, kW, 28); }
    void applyTheme();

private:
    void timerCallback() override;
    void chooseFile();
    TaikinaProcessor& proc;
    tkui::Look look;
    juce::TooltipWindow tips { this, 600 };
    tkui::WaveView wave;
    std::vector<std::unique_ptr<tkui::Row>> rows;
    struct Section { juce::String name; juce::Rectangle<int> r; int area; };
    std::vector<Section> sections;
    juce::TextButton loadBtn { "LOAD" }, loopBtn { "AUTO LOOP" }, themeBtn { "THEME" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String statusText; juce::uint32 statusAt = 0;
    int seenVersion = -1, seenVoices = -1;
    bool dropHover = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TaikinaEditor)
};
