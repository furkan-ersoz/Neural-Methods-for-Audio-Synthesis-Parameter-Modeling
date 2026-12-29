#pragma once
#include "Gui/Editor.h"
#include "TestFramework.h"
#include <thread>
#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#else
namespace juce::detail { bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages); } // what JUCE's own loop calls
#endif

#if defined(__clang__)
 #pragma clang diagnostic ignored "-Wfloat-equal"
#endif

using namespace ssv4;
using namespace ssv4::gui;

namespace test_gui {

struct TempFolder {
    juce::File folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("ssv4-test-" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()), "");
    ~TempFolder() { folder.deleteRecursively(); }
};

struct Rig {
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder temp;
    PluginProcessor plugin;
    std::unique_ptr<Editor> editor;
    juce::AudioBuffer<float> audio{2, 512};
    double now = 1;

    explicit Rig(const juce::File& model = {}) : plugin(temp.folder, model) {
        plugin.setPlayConfigDetails(0, 2, 44100, 512);
        plugin.prepareToPlay(44100, 512);
        editor = std::make_unique<Editor>(plugin);
    }
    void set(ParamId id, float v) { auto& p = plugin.parameter(id); p.setValueNotifyingHost(p.convertTo0to1(v)); }
    void run(int blocks, std::vector<juce::MidiMessage> midi = {}) {
        juce::MidiBuffer buffer;
        for (const auto& m : midi) buffer.addEvent(m, 0);
        for (int i = 0; i < blocks; ++i) {
            plugin.processBlock(audio, buffer);
            buffer.clear();
            editor->refresh(now += 512 / 44100.0);
        }
    }
    void settle() { for (int i = 0; i < 200 && plugin.glide().busy(); ++i) editor->refresh(now += 1.0 / 60); } // until the knobs have arrived
    void pump(int ms) {
#if JUCE_MAC
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, ms / 1000.0, false);
#else
        for (const auto end = juce::Time::getMillisecondCounterHiRes() + ms; juce::Time::getMillisecondCounterHiRes() < end;)
            if (!juce::detail::dispatchNextMessageOnSystemQueue(true)) juce::Thread::sleep(1);
#endif
    }
};

inline void visit(juce::Component& c, const std::function<void(juce::Component&)>& f) {
    for (auto* child : c.getChildren()) { f(*child); visit(*child, f); }
}

inline juce::Component* findId(juce::Component& root, const juce::String& id) {
    juce::Component* found = nullptr;
    visit(root, [&](juce::Component& c) { if (c.getComponentID() == id) found = &c; });
    return found;
}

inline void save(juce::Component& c, const char* name) {
    if (const char* folder = std::getenv("SSV4_SNAPSHOT")) {
        juce::File file = juce::File(folder).getChildFile(juce::String(name) + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), out);
    }
}

inline int difference(const juce::Image& a, const juce::Image& b) {
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt(x, y) != b.getPixelAt(x, y);
    return n;
}

} // namespace test_gui
using namespace test_gui;
