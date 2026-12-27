// Loads the built VST3 bundle the way a DAW does.
#include "ParamCodec.h"
#include "TestFramework.h"
#include <juce_audio_processors/juce_audio_processors.h>

using namespace ssv4;

TEST(Host, vst3LoadsWithEveryParameter) {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, SSV4_VST3_PATH);
    CHECK_EQ(found.size(), 1);
    if (found.isEmpty()) return;
    CHECK(found[0]->isInstrument);
    CHECK_EQ(found[0]->name.toStdString(), std::string("SynthV4"));

    juce::String error;
    auto plugin = format.createInstanceFromDescription(*found[0], 48000.0, 256, error);
    CHECK_MSG(plugin != nullptr, error.toStdString());
    if (plugin == nullptr) return;

    for (const auto& p : kParams) {
        juce::AudioProcessorParameter* match = nullptr;
        for (auto* q : plugin->getParameters()) if (q->getName(64) == p.name) match = q;
        CHECK_MSG(match != nullptr, p.name);
        if (match == nullptr) continue;
        char text[32];
        ParamCodec::toText(p.param, p.def, text, sizeof text);
        CHECK_EQ(match->getCurrentValueAsText().toStdString(), std::string(text));
    }

    if (juce::File(SSV4_MODEL_DIR).getChildFile("model.json").existsAsFile())
        for (const char* name : {"model.json", "encoder.onnx", "flow_step.onnx", "decode.onnx", "distance.onnx"})
            CHECK_MSG(juce::File(SSV4_VST3_PATH).getChildFile("Contents/Resources/model").getChildFile(name).hasIdenticalContentTo(juce::File(SSV4_MODEL_DIR).getChildFile(name)), name);

    plugin->prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> audio(juce::jmax(2, plugin->getTotalNumOutputChannels()), 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0);
    for (int i = 0; i < 20; ++i) { plugin->processBlock(audio, midi); midi.clear(); }
    CHECK_MSG(audio.getRMSLevel(0, 0, 256) > 0.03f, std::to_string(audio.getRMSLevel(0, 0, 256)));

    CHECK(plugin->hasEditor());
    const std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
    CHECK(editor != nullptr);
    if (editor != nullptr) CHECK_MSG(editor->getWidth() >= 930 && editor->getHeight() >= 570, std::to_string(editor->getWidth()) + " x " + std::to_string(editor->getHeight()));
    plugin->releaseResources();
}
