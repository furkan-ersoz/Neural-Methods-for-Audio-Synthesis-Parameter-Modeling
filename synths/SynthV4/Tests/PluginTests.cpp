#include "ParamCodec.h"
#include "PluginProcessor.h"
#include "TestFramework.h"

using namespace ssv4;

namespace {
juce::RangedAudioParameter* find(PluginProcessor& p, const char* id) { return p.state().getParameter(id); }
}

TEST(Plugin, exposesEveryParameterInRealUnits) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    CHECK_EQ(plugin.getParameters().size(), kNumParams);
    for (const auto& p : kParams) {
        auto* param = find(plugin, p.id);
        CHECK_MSG(param != nullptr, p.id);
        if (param == nullptr) continue;
        for (float norm : {0.0f, 0.3f, 0.5f, 0.8f, 1.0f}) {
            param->setValueNotifyingHost(norm);
            const float expected = ParamCodec::toValue(p.param, norm);
            const float actual = plugin.state().getRawParameterValue(p.id)->load();
            CHECK_MSG(std::abs(actual - expected) <= 1e-4f * (std::abs(expected) + 1.0f), p.id);
            char text[32];
            ParamCodec::toText(p.param, actual, text, sizeof text);
            CHECK_EQ(param->getCurrentValueAsText().toStdString(), std::string(text));
        }
    }
}

TEST(Plugin, startsAtSchemaDefaults) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    for (const auto& p : kParams)
        CHECK_MSG(std::abs(plugin.state().getRawParameterValue(p.id)->load() - p.def) <= 1e-3f * (std::abs(p.def) + 1.0f), p.id);
}

TEST(Plugin, stateRoundTrip) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor a, b;
    juce::Random random(7);
    for (auto* p : a.getParameters()) p->setValueNotifyingHost(random.nextFloat());
    juce::MemoryBlock data;
    a.getStateInformation(data);
    b.setStateInformation(data.getData(), (int) data.getSize());
    for (const auto& p : kParams) {
        const float x = a.state().getRawParameterValue(p.id)->load(), y = b.state().getRawParameterValue(p.id)->load();
        CHECK_MSG(std::abs(x - y) <= 1e-4f * (std::abs(x) + 1.0f), p.id);
    }
    b.setStateInformation("bozuk", 5);
}

TEST(Plugin, onlyStereoOutputIsAccepted) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    juce::AudioProcessor::BusesLayout stereo, mono;
    stereo.outputBuses.add(juce::AudioChannelSet::stereo());
    mono.outputBuses.add(juce::AudioChannelSet::mono());
    CHECK(plugin.checkBusesLayoutSupported(stereo));
    CHECK(!plugin.checkBusesLayoutSupported(mono));
}

TEST(Plugin, processBlockDoesNotAllocate) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    plugin.setPlayConfigDetails(0, 2, 44100.0, 512);
    plugin.prepareToPlay(44100.0, 512);
    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 10);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 300);
    plugin.processBlock(audio, midi);
    int seen = 0;
    {
        test::AllocationCounter counter;
        plugin.processBlock(audio, midi);
        seen = counter.count();
    }
    CHECK_EQ(seen, 0);
}

TEST(Plugin, playsNotes) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    plugin.setPlayConfigDetails(0, 2, 44100.0, 512);
    plugin.prepareToPlay(44100.0, 512);
    CHECK(plugin.getLatencySamples() > 0);
    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    plugin.processBlock(audio, midi);
    CHECK(audio.getMagnitude(0, 512) <= 0.0f);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0);
    for (int i = 0; i < 20; ++i) { plugin.processBlock(audio, midi); midi.clear(); }
    CHECK_MSG(audio.getRMSLevel(0, 0, 512) > 0.03f, std::to_string(audio.getRMSLevel(0, 0, 512)));
}

TEST(Plugin, editorOpens) {
    juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor plugin;
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin.createEditor());
    CHECK(editor != nullptr);
    if (editor == nullptr) return;
    CHECK(editor->getWidth() > 0 && editor->getHeight() > 0);
    if (const char* path = std::getenv("SSV4_SNAPSHOT")) {
        editor->setSize(560, 2400);
        juce::FileOutputStream out{juce::File(path)};
        juce::PNGImageFormat().writeImageToStream(editor->createComponentSnapshot(editor->getLocalBounds()), out);
    }
}
