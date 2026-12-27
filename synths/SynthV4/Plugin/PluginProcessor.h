#pragma once
#include "Model/PatchMatch.h"
#include "NeuralFlow.h"
#include "PresetManager.h"
#include "RandomPatch.h"
#include "SynthEngine.h"
#include "TargetSound.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ssv4 {

class PluginProcessor final : public juce::AudioProcessor {
public:
    PluginProcessor();

    explicit PluginProcessor(juce::File presetFolder, const juce::File& modelFolder = PatchModel::bundledFolder());

    juce::AudioProcessorValueTreeState& state() { return state_; }
    juce::RangedAudioParameter& parameter(ParamId id) { return *state_.getParameter(info(id).id); }
    float value(ParamId id) const { return values_[(size_t) id]->load(std::memory_order_relaxed); }
    PatchGlide& glide() { return glide_; }
    PresetManager& presets() { return presets_; }
    RandomPatch& random() { return random_; }
    NeuralFlow& neuralFlow() { return neuralFlow_; }
    TargetSound& target() { return target_; }
    PatchMatch& match() { return match_; }

    // For the editor, message thread only.
    TripleBuffer<UiState>& ui() { return engine_.ui(); }
    void setUiEnabled(bool on) { engine_.setUiEnabled(on); }
    void playFromUi(int note, float velocity); // velocity 0 stops the note

    void prepareToPlay(double sampleRate, int maxBlockSize) override;
    void releaseResources() override {}
    void reset() override { engine_.reset(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported(const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tail_.load(std::memory_order_relaxed); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

private:
    juce::AudioProcessorValueTreeState state_;
    std::array<std::atomic<float>*, kNumParams> values_{};
    PatchGlide glide_{state_};
    PresetManager presets_;
    RandomPatch random_{state_, glide_, presets_};
    NeuralFlow neuralFlow_;
    TargetSound target_;
    PatchMatch match_;
    juce::AbstractFifo uiNotes_{256};
    std::array<std::array<juce::uint8, 2>, 256> uiNoteData_{};
    SynthEngine engine_;
    std::atomic<double> tail_{0.0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};

} // namespace ssv4
