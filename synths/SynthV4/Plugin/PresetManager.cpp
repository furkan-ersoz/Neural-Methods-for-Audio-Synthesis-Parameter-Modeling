#include "PresetManager.h"
#include "Presets.gen.h"

namespace ssv4 {

namespace {
constexpr const char* kExtension = ".ssv4preset";
constexpr const char* kUserCategory = "User";
}

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& state, juce::File folder) : state_(state), folder_(std::move(folder)) { rescan(); }

juce::File PresetManager::defaultFolder() {
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Audio/Presets/SmartSynth/SynthV4");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("SmartSynth/SynthV4/Presets");
#endif
}

void PresetManager::rescan() {
    entries_.clear();
    for (int i = 0; i < kNumFactoryPresets; ++i) entries_.push_back({kFactoryPresets[i].name, kFactoryPresets[i].category, i, {}});
    auto files = folder_.findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
    files.removeIf([](const juce::File& f) { return f.getFileName().startsWith("."); });
    files.sort();
    for (const auto& f : files) entries_.push_back({f.getFileNameWithoutExtension(), kUserCategory, -1, f});
    current_ = -1;
    for (int i = 0; i < (int) entries_.size(); ++i) if (entries_[(size_t) i].name == name_) current_ = i;
}

PresetManager::Values PresetManager::defaults() {
    Values v{};
    for (int i = 0; i < kNumPatchParams; ++i) v[(size_t) i] = kParams[i].def;
    return v;
}

PresetManager::Values PresetManager::read() const {
    Values v{};
    for (int i = 0; i < kNumPatchParams; ++i) v[(size_t) i] = state_.getRawParameterValue(kParams[i].id)->load();
    return v;
}

void PresetManager::apply(const Values& values) {
    if (beforeChange) beforeChange();
    for (int i = 0; i < kNumPatchParams; ++i) {
        auto* p = state_.getParameter(kParams[i].id);
        const float norm = p->convertTo0to1(values[(size_t) i]);
        if (std::abs(norm - p->getValue()) < 1e-7f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost(norm);
        p->endChangeGesture();
    }
    loaded_ = read();
}

void PresetManager::setCurrent(int index, const juce::String& name) {
    current_ = index;
    name_ = name;
}

juce::String PresetManager::currentName() const { return name_; }

bool PresetManager::modified() const {
    const auto now = read();
    for (size_t i = 0; i < now.size(); ++i)
        if (std::abs(ParamCodec::toNorm(kParams[i].param, now[i]) - ParamCodec::toNorm(kParams[i].param, loaded_[i])) > 1e-4f) return true;
    return false;
}

bool PresetManager::load(int index) {
    if (index < 0 || index >= (int) entries_.size()) return false;
    const auto entry = entries_[(size_t) index];
    auto values = defaults();
    if (entry.factory >= 0) {
        const auto& p = kFactoryPresets[entry.factory];
        for (int i = 0; i < p.numValues; ++i) values[(size_t) p.values[i].id] = p.values[i].value;
    } else {
        const auto xml = juce::parseXML(entry.file);
        if (xml == nullptr || !xml->hasTagName("SynthV4Preset")) return false;
        for (int i = 0; i < kNumPatchParams; ++i)
            values[(size_t) i] = ParamCodec::clamp(kParams[i].param, (float) xml->getDoubleAttribute(kParams[i].id, kParams[i].def));
    }
    apply(values);
    setCurrent(index, entry.name);
    return true;
}

void PresetManager::loadInit() {
    apply(defaults());
    setCurrent(-1, "Init");
}

void PresetManager::announce(const juce::String& name, const Values& values) {
    loaded_ = values;
    setCurrent(-1, name);
}

void PresetManager::step(int direction) {
    const int n = (int) entries_.size();
    const int from = current_ >= 0 ? current_ : direction > 0 ? -1 : 0;
    for (int tries = 1; tries <= n; ++tries)
        if (load((from + direction * tries % n + n) % n)) return; // skips files that cannot be read
}

juce::Result PresetManager::save(const juce::String& wanted) {
    const auto name = juce::File::createLegalFileName(wanted).trim();
    if (name.isEmpty()) return juce::Result::fail("Type a name first.");
    for (const auto& e : entries_)
        if (e.factory >= 0 && e.name.equalsIgnoreCase(name)) return juce::Result::fail("A factory preset already uses this name.");
    if (const auto made = folder_.createDirectory(); made.failed()) return made;

    juce::XmlElement xml("SynthV4Preset");
    xml.setAttribute("schemaVersion", kSchemaVersion);
    const auto values = read();
    for (int i = 0; i < kNumPatchParams; ++i) xml.setAttribute(kParams[i].id, (double) values[(size_t) i]);
    if (!xml.writeTo(folder_.getChildFile(name + kExtension))) return juce::Result::fail("The preset could not be written.");
    loaded_ = values;
    name_ = name;
    rescan();
    return juce::Result::ok();
}

void PresetManager::writeTo(juce::ValueTree& tree) const {
    tree.setProperty("preset", name_, nullptr);
    juce::StringArray values;
    for (float v : loaded_) values.add(juce::String(v, 6));
    tree.setProperty("presetValues", values.joinIntoString(" "), nullptr);
}

void PresetManager::readFrom(const juce::ValueTree& tree) {
    name_ = tree.getProperty("preset", "Init").toString();
    const auto values = juce::StringArray::fromTokens(tree.getProperty("presetValues").toString(), false);
    if (values.size() == kNumPatchParams) for (int i = 0; i < kNumPatchParams; ++i) loaded_[(size_t) i] = values[i].getFloatValue();
    else loaded_ = read();
    rescan();
}

} // namespace ssv4
