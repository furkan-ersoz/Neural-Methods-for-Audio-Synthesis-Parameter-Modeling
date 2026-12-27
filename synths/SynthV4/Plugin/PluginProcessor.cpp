#include "PluginProcessor.h"
#include "Gui/Editor.h"

namespace ssv4 {

namespace {

std::unique_ptr<juce::RangedAudioParameter> makeParameter(const ParamInfo& p) {
    const juce::ParameterID pid{p.id, 1};
    const auto id = p.param;

    if (p.curve == Curve::choice)
        return std::make_unique<juce::AudioParameterChoice>(pid, p.name, juce::StringArray(p.choices, p.numChoices), (int) p.def);

    const auto text = [id](float v) {
        char buffer[32];
        ParamCodec::toText(id, v, buffer, sizeof buffer);
        return juce::String(buffer);
    };
    if (p.curve == Curve::integer)
        return std::make_unique<juce::AudioParameterInt>(pid, p.name, (int) p.min, (int) p.max, (int) p.def,
            juce::AudioParameterIntAttributes()
                .withStringFromValueFunction([text](int v, int) { return text((float) v); })
                .withValueFromStringFunction([id](const juce::String& s) { return (int) ParamCodec::fromText(id, s.toRawUTF8()); }));

    const juce::NormalisableRange<float> range(p.min, p.max,
        [id](float, float, float norm) { return ParamCodec::toValue(id, norm); },
        [id](float, float, float value) { return ParamCodec::toNorm(id, value); });
    return std::make_unique<juce::AudioParameterFloat>(pid, p.name, range, p.def,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([text](float v, int) { return text(v); })
            .withValueFromStringFunction([id](const juce::String& s) { return ParamCodec::fromText(id, s.toRawUTF8()); }));
}

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < kNumParams;) {
        const juce::String module = kParams[i].module;
        auto group = std::make_unique<juce::AudioProcessorParameterGroup>(module, kParams[i].moduleName, " | ");
        for (; i < kNumParams && module == kParams[i].module; ++i) group->addChild(makeParameter(kParams[i]));
        layout.add(std::move(group));
    }
    return layout;
}

} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor(PresetManager::defaultFolder()) {}

PluginProcessor::PluginProcessor(juce::File presetFolder, const juce::File& modelFolder)
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state_(*this, nullptr, "SynthV4", makeLayout()),
      presets_(state_, glide_, std::move(presetFolder)),
      match_(target_, glide_, presets_, neuralFlow_, modelFolder) {
    for (const auto& p : kParams) values_[(size_t) p.param] = state_.getRawParameterValue(p.id);
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && layout.getMainInputChannelSet().isDisabled();
}

void PluginProcessor::prepareToPlay(double sampleRate, int maxBlockSize) {
    engine_.prepare(sampleRate, maxBlockSize);
    setLatencySamples(engine_.latencySamples());
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
    const juce::ScopedNoDenormals noDenormals;
    for (const auto& p : kParams)
        engine_.setParam(p.param, values_[(size_t) p.param]->load(std::memory_order_relaxed));

    uiNotes_.read(uiNotes_.getNumReady()).forEach([this](int i) {
        const auto& [note, velocity] = uiNoteData_[(size_t) i];
        engine_.midi(0x90, note, velocity);
    });
    tail_.store(engine_.tailSeconds(), std::memory_order_relaxed);

    auto* left = audio.getWritePointer(0);
    auto* right = audio.getWritePointer(1);
    const int total = audio.getNumSamples();
    int position = 0;
    const auto renderTo = [&](int end) {
        end = juce::jlimit(position, total, end);
        if (end > position) engine_.render(left + position, right + position, end - position);
        position = end;
    };

    for (const auto event : midi) {
        renderTo(event.samplePosition);
        if (event.numBytes >= 1 && event.numBytes <= 3)
            engine_.midi(event.data[0], event.numBytes > 1 ? event.data[1] : (juce::uint8) 0, event.numBytes > 2 ? event.data[2] : (juce::uint8) 0);
    }
    renderTo(total);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new gui::Editor(*this); }

void PluginProcessor::playFromUi(int note, float velocity) {
    uiNotes_.write(1).forEach([&](int i) {
        uiNoteData_[(size_t) i] = {(juce::uint8) note, (juce::uint8) (velocity > 0.0f ? juce::jlimit(1, 127, juce::roundToInt(velocity * 127.0f)) : 0)};
    });
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& data) {
    auto tree = state_.copyState();
    tree.setProperty("schemaVersion", kSchemaVersion, nullptr);
    presets_.writeTo(tree);
    glide_.writeTargets(tree);
    if (const auto xml = tree.createXml()) copyXmlToBinary(*xml, data);
}

void PluginProcessor::setStateInformation(const void* data, int size) {
    if (const auto xml = getXmlFromBinary(data, size); xml != nullptr && xml->hasTagName(state_.state.getType())) {
        const auto tree = juce::ValueTree::fromXml(*xml);
        glide_.cancel();
        state_.replaceState(tree);
        presets_.readFrom(tree);
    }
}

} // namespace ssv4

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ssv4::PluginProcessor(); }
