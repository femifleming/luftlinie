// One processor, built three ways: Luftlinie (LL_LOTSE=0, LL_CONTRAIL=1: MIDI instrument that generates notes,
// with its own voice), Luftline MIDI (LL_LOTSE=0, LL_CONTRAIL=0: the same, pure MIDI out) and Lotse (LL_LOTSE=1:
// a MIDI effect that transforms incoming notes). All read the same flight engine.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "flight/Engine.h"
#include "midi/Lanes.h"
#include "midi/Memory.h"
#if ! LL_LOTSE && LL_CONTRAIL
 #include "synth/Contrail.h"
#endif

#ifndef LL_LOTSE
 #define LL_LOTSE 0
#endif
#ifndef LL_CONTRAIL
 #define LL_CONTRAIL 1
#endif

namespace ll
{
class Processor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    Processor();
    ~Processor() override;

    static constexpr bool isLotse = LL_LOTSE != 0;
    static constexpr bool hasVoice = ! isLotse && LL_CONTRAIL != 0;   // Luftlinie's own Contrail voice

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return isLotse; }
    double getTailLengthSeconds() const override { return isLotse ? 0.0 : 1.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- shared with the editor
    juce::AudioProcessorValueTreeState apvts;
    Engine engine;
    Generator gen;
    Lotse lotse;
    Memory memory;
    Lanes lanes;
    std::atomic<uint32_t> picked { 0 };          // aircraft chosen on screen (Lotse focus "picked", highlight)
    std::atomic<double> bpmNow { 120 }, beatNow { 0 };
    std::atomic<bool> playingNow { false };
    std::atomic<int> notesOut { 0 }, eventsOut { 0 }, soundingNow { 0 };
#if LL_CONTRAIL && ! LL_LOTSE
    std::atomic<int> voicesNow { 0 };
    std::atomic<float> peakL { 0 }, peakR { 0 };
#endif
    std::atomic<int> lastInNote { -1 };

    EngineSettings engineSettings() const { return engine.settings(); }
    void setEngineSettings (const EngineSettings& s);   // stores in state + configures the engine

    MapParams mapParams() { MapParams m; GenParams g; LotseParams l; readParams (m, g, l); return m; }
    GenParams genParams() { MapParams m; GenParams g; LotseParams l; readParams (m, g, l); return g; }
    LotseParams lotseParams() { MapParams m; GenParams g; LotseParams l; readParams (m, g, l); return l; }
    juce::String virtualPortName() const { return midiPortName; }
    int recentOutCount (double seconds) const;

    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

private:
    void handleAsyncUpdate() override {}
    double sr = 48000;
    int64_t sampleClock = 0;
    double internalBeat = 0;
    bool wasPlaying = false;
    EventQueue queue;
    Emitter emitter;
#if LL_CONTRAIL && ! LL_LOTSE
    Contrail synth;
#endif
    std::vector<InEv> inBuf;
    std::unique_ptr<juce::MidiOutput> virtualOut;
    juce::String midiPortName;
    juce::MidiBuffer portBuf;
    int lastMode = -1;
    bool lastArp = false;

    void readParams (MapParams&, GenParams&, LotseParams&);
    void readLanes();
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
};
}
