#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <array>
#include <deque>
#include <functional>
#include <thread>
#include <memory>
#include <vector>
#include "Engine.h"
#include "Efektit.h"
#include "Params.h"
#include "SafetyChain.h"
#include "ui/EfektiPaneeli.h"

class TaikinaProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    TaikinaProcessor();
    ~TaikinaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Taikina"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Taikina"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- sample (viestisäie)
    bool loadSample (const juce::File& f);              // lukee tiedoston ja rakentaa soitettavan version
    bool loadSampleData (std::vector<float> L, std::vector<float> R, int channels, double rate, const juce::String& name);   // testit
    juce::String lastError;
    std::shared_ptr<const tk::Sample> currentSample() const { return published; }
    juce::File samplePath;
    // EDIT: muokkaukset alkuperäiseen dataan, palauttavat tilarivin tekstin. UNDO palauttaa samplen ja kaikki säädöt.
    enum EditOp { edCrop = 0, edTrim, edNormalize, edFade, edReverse, edSeamless, edExtreme4, edExtreme8, edExtreme16,
                  edKeepTone, edKeepHits, edGate, edBlur };
    // async = true: raskas työ tehdään taustasäikeessä, ikkuna ei jäädy. Paluuarvo on silloin "WORKING ...", ja valmis viesti
    // tulee jobMsg:ään (jobVersion kasvaa). async = false: valmis heti (testit).
    juce::String edit (EditOp op, bool async = false);
    juce::String resample (double holdSec, bool withFx, bool async = false);
    bool busy() const { return job != nullptr; }
    void pollNow() { timerCallback(); }                  // ajastimen kierros heti (testit)
    std::atomic<int> jobVersion { 0 }; juce::String jobMsg;
    juce::String exportSlices();                         // palat numeroituina WAVeina + iskujen ajoitus MIDI-tiedostona (Pumin kitiksi)
    juce::String mutate (float amount);                  // muuntelee soiton säätöjä satunnaisesti (UNDO palauttaa)
    // äänitys sisääntulosta: REC virittää, äänitys alkaa signaalista, STOP tai 60 s lopettaa ja tekee siitä samplen
    juce::String toggleRecord();
    std::atomic<int> recState { 0 };                     // 0 = ei, 1 = odottaa signaalia, 2 = äänittää, 3 = valmis (ajastin hakee)
    std::atomic<int> recLen { 0 };
    double recSeconds() const { return recLen.load() / recRate; }  // soittaa juurisävelen kaikkine säätöineen uudeksi sampleksi ja nollaa säädöt
    juce::String undo();
    // sample B (MORPH)
    struct Raw { std::vector<float> L, R; int ch = 1; double rate = 48000.0, rootHz = -1.0; juce::String name; bool edited = false; juce::File path; };
    bool loadSampleB (const juce::File& f);
    juce::String copyToB();                              // nykyinen sample B:ksi
    juce::String swapAB();
    std::shared_ptr<const tk::Sample> currentSampleB() const { return publishedB; }
    juce::String applyPreset (int index);                // UNDO palauttaa
    // WARP-merkit ja SLICE-kuvio: käyttöliittymä kirjoittaa, äänisäie lukee; tallentuvat tilaan
    std::atomic<int> warpN { 0 }; std::array<std::atomic<float>, tk::kWarp> warpPos {}; std::array<std::atomic<float>, tk::kWarp + 1> warpSpd {};
    tk::Warp warp() const;
    void setWarp (const tk::Warp& w);
    std::array<std::atomic<int>, tk::kSeqSteps> seqSlice {}; std::array<std::atomic<bool>, tk::kSeqSteps> seqRev {};
    std::atomic<int> seqShown { -1 };                    // soiva askel (-1 = kuvio ei soi)
    int sliceCount() const;                              // palojen määrä nykyisillä säädöillä
    bool canUndo() const { return ! undos.empty(); }
    juce::String exportWav();                            // seuraava vapaa numero, ei ikkunoita: Musiikki/Taikina/<nimi>_001.wav
    juce::File exportDir() const;
    juce::String autoLoop();                            // AUTO LOOP: hakee saumattomat kohdat ja asettaa LOOP START / END
    void rebuildNow();
    void syncFx (bool force);                            // efektipaikat: uusi olio, kun tyyppi vaihtuu (viestisäie, ajastin kutsuu)
    void swapFx (int a, int b);                          // efektipaikkojen järjestys: vaihtaa kahden paikan kaikki arvot                                  // FLATTEN-muutos heti (muuten ajastin, viive 250 ms)
    std::atomic<int> sampleVersion { 0 };               // kasvaa, kun sample vaihtuu (käyttöliittymä)
    std::atomic<int> voicesLit { 0 };
    std::atomic<float> playPos { -1.0f };               // viimeisimmän äänen lukukohta 0..1 (-1 = hiljaa)

    // STEP SEQ -kuviot (LFO 1-3, 32 askelta, -1..1): käyttöliittymä kirjoittaa, äänisäie lukee; tallentuvat tilaan
    std::array<std::array<std::atomic<float>, tk::kSteps>, tk::kLfos> steps;
    void randomizeSteps (int lfo, int quant);
    std::atomic<float> lfoShown[tk::kLfos] {}, lfoPhaseShown[tk::kLfos] {};   // LFO:n nykyarvo ja vaihe (käyttöliittymä)

    // asetukset (koneen omat): teema
    int theme() const { return themeIdx; }
    void setTheme (int t);

    juce::AudioProcessorValueTreeState apvts;

private:
    void timerCallback() override;
    tk::Params readParams() const;
    tk::FlattenOpts flattenOpts() const;
    void publish (std::shared_ptr<tk::Sample> s);

    std::unique_ptr<tk::Engine> engine;
    std::vector<std::atomic<float>*> raw;
    kh::ui::EfektiSilta module { apvts };                // efektimoduuli (kirjasto) neljän paikan jälkeen
    std::array<int, 8> heldNotes {}; int heldN = 0;      // äänisäie: moduulin sointuefektit
    void held (int note, bool on);
    kh::SafetyChain safety;
    bool prepared = false;

    // alkuperäinen sample (FLATTENin pohja) ja julkaistu (soitettava)
    std::vector<float> origL, origR; int origCh = 1; double origRate = 48000.0; double origRootHz = -1.0; juce::String origName;
    std::shared_ptr<tk::Sample> published;
    std::deque<std::shared_ptr<tk::Sample>> keep;        // vanhat säilyvät hetken (äänisäie voi vielä lukea)
    std::atomic<const tk::Sample*> pending { nullptr };
    const tk::Sample* active = nullptr;                  // äänisäikeen oma
    tk::FlattenOpts builtWith;
    juce::uint32 flatChangedAt = 0;
    std::atomic<double> shownBpm { 120.0 };
    bool edited = false;                                 // muokattu sample tallennetaan projektin sisään
    mutable juce::String embedded; mutable int embeddedFor = -1; int origVersion = 0;   // pakattu versio, tehdään vain kun data on muuttunut
    struct Undo { std::vector<float> L, R; int ch; double rate, rootHz; juce::String name; bool edited; juce::File path; std::shared_ptr<const Raw> b; juce::ValueTree state; };
    std::deque<Undo> undos;
    std::shared_ptr<const Raw> rawB; std::shared_ptr<tk::Sample> publishedB; std::deque<std::shared_ptr<tk::Sample>> keepB;
    std::atomic<const tk::Sample*> pendingB { nullptr };
    mutable juce::String packedB; mutable std::shared_ptr<const Raw> packedBFor;
    void setB (std::shared_ptr<const Raw> r);
    bool readFile (const juce::File& f, Raw& out);
    static juce::String pack (const std::vector<float>& L, const std::vector<float>& R, int ch, double rate);
    bool unpack (const juce::String& data, Raw& out);
    void writeExtras (juce::ValueTree& t) const;         // kuviot ja merkit tilaan / tilasta
    void readExtras (const juce::ValueTree& t);
    // taustatyö
    using Apply = std::function<juce::String()>;                                    // viestisäikeessä, palauttaa tilarivin tekstin
    using Work = std::function<Apply (const std::atomic<bool>& cancel)>;            // taustasäikeessä
    struct Job { std::thread th; std::atomic<bool> done { false }, cancel { false }; Apply apply; };
    std::unique_ptr<Job> job;
    juce::String runJob (const juce::String& name, Work w, bool async);
    void cancelJob();
    struct Built { std::vector<float> L, R; int ch = 1; double rate = 48000.0; juce::String name; std::shared_ptr<tk::Sample> built; tk::FlattenOpts fo; };
    void adopt (Built& b, bool isEdited);
    std::vector<float> recL, recR; double recRate = 48000.0; int recCount = 0; bool recSeen = false;
    void finishRecording();
    std::vector<float> filterSeen;                       // FILTER kytkeytyy päälle, kun suotimen säätö muuttuu
    std::vector<float> filterNow() const;
    void pushUndo();
    void setOriginal (std::vector<float> L, std::vector<float> R, int ch, double rate, double rootHz, const juce::String& name, bool isEdited);
    const juce::String& embeddedAudio() const;
    int themeIdx = 0;
    // efektit: viestisäie omistaa, äänisäie vaihtaa versionumeron muuttuessa
    struct FxSlot
    {
        std::unique_ptr<tk::FxUnit> owned; int builtType = -1;
        std::atomic<tk::FxUnit*> pending { nullptr }; std::atomic<int> version { 0 };
        tk::FxUnit* active = nullptr; int seen = -1;    // äänisäie
    };
    std::array<FxSlot, tk::kFxSlots> fx;
    std::deque<std::pair<std::unique_ptr<tk::FxUnit>, juce::uint32>> fxGrave;   // vanhat vapautetaan 1 s:n päästä
    double rate = 48000.0;
    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TaikinaProcessor)
};
