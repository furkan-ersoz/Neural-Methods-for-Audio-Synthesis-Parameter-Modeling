#include "Gui/Editor.h"
#include "TestFramework.h"
#include <CoreFoundation/CoreFoundation.h>
#include <thread>

#pragma clang diagnostic ignored "-Wfloat-equal"

using namespace ssv4;
using namespace ssv4::gui;

namespace {

struct TempFolder {
    juce::File folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("ssv4-test", "");
    ~TempFolder() { folder.deleteRecursively(); }
};

struct Rig {
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder temp;
    PluginProcessor plugin{temp.folder};
    std::unique_ptr<Editor> editor;
    juce::AudioBuffer<float> audio{2, 512};
    double now = 1;

    Rig() {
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
    void pump(int ms) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, ms / 1000.0, false); }
};

void visit(juce::Component& c, const std::function<void(juce::Component&)>& f) {
    for (auto* child : c.getChildren()) { f(*child); visit(*child, f); }
}

juce::Component* findId(juce::Component& root, const juce::String& id) {
    juce::Component* found = nullptr;
    visit(root, [&](juce::Component& c) { if (c.getComponentID() == id) found = &c; });
    return found;
}

void save(juce::Component& c, const char* name) {
    if (const char* folder = std::getenv("SSV4_SNAPSHOT")) {
        juce::File file = juce::File(folder).getChildFile(juce::String(name) + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), out);
    }
}

int difference(const juce::Image& a, const juce::Image& b) {
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt(x, y) != b.getPixelAt(x, y);
    return n;
}

} // namespace

TEST(Gui, everyParameterHasAWorkingControl) {
    Rig rig;
    for (const auto& p : kParams) {
        auto* c = findId(*rig.editor, p.id);
        CHECK_MSG(c != nullptr && c->isShowing() == rig.editor->isShowing() && c->getWidth() > 0, p.id);
        if (c == nullptr) continue;
        if (auto* slider = dynamic_cast<juce::Slider*>(c)) {
            const float target = p.curve == Curve::integer ? p.max : ParamCodec::toValue(p.param, 0.73f);
            slider->setValue(target, juce::sendNotificationSync);
            CHECK_MSG(std::abs(rig.plugin.value(p.param) - target) < 1e-3f * (std::abs(target) + 1), p.id);
            rig.set(p.param, p.min);
            CHECK_MSG(std::abs((float) slider->getValue() - p.min) < 1e-3f * (std::abs(p.min) + 1), p.id);
        } else if (auto* box = dynamic_cast<juce::ComboBox*>(c)) {
            CHECK_EQ(box->getNumItems(), p.numChoices);
            box->setSelectedItemIndex(p.numChoices - 1, juce::sendNotificationSync);
            CHECK_EQ((int) rig.plugin.value(p.param), p.numChoices - 1);
            rig.set(p.param, 1);
            CHECK_EQ(box->getSelectedItemIndex(), 1);
        } else CHECK_MSG(false, p.id);
    }
}

TEST(Gui, valuesCanBeTyped) {
    Rig rig;
    auto* knob = dynamic_cast<Knob*>(findId(*rig.editor, "filter_cutoff")->getParentComponent());
    CHECK(knob != nullptr);
    if (knob == nullptr) return;
    juce::Label* value = nullptr;
    visit(*knob, [&](juce::Component& c) { if (auto* l = dynamic_cast<juce::Label*>(&c)) value = l; });
    value->setText("1.2 kHz", juce::sendNotificationSync);
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 1200, 1);
    value->setText("440", juce::sendNotificationSync);
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 440, 1);
    value->setText("abc", juce::sendNotificationSync);
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 440, 1);
    CHECK(value->getText() == "440 Hz");
}

TEST(Gui, everythingFitsAtEverySize) {
    Rig rig;
    for (const auto& size : {std::pair{930, 570}, {1240, 760}, {1860, 1140}, {2480, 1520}, {1000, 900}, {1700, 600}}) {
        rig.editor->setSize(size.first, size.second);
        const auto whole = rig.editor->getLocalBounds().expanded(1);
        CHECK_MSG(whole.contains(rig.editor->getLocalArea(&rig.editor->content(), rig.editor->content().getLocalBounds())), std::to_string(size.first));
    }
    // Inside the fixed design nothing leaves its parent, nothing overlaps, and no text is cut.
    auto& content = rig.editor->content();
    visit(content, [&](juce::Component& c) {
        if (!c.isVisible()) return;
        CHECK_MSG(c.getParentComponent()->getLocalBounds().contains(c.getBounds()), (c.getComponentID() + " " + c.getName() + " " + c.getBounds().toString()).toStdString());
        if (auto* label = dynamic_cast<juce::Label*>(&c)) {
            const float needs = textWidth(label->getFont(), label->getText());
            CHECK_MSG(needs <= (float) label->getWidth() + 0.5f, (label->getText() + " " + juce::String(needs) + " / " + juce::String(label->getWidth())).toStdString());
        }
        if (auto* knob = dynamic_cast<Knob*>(&c)) {
            CHECK_MSG(textWidth(font(11.0f), knob->label()) <= (float) knob->getWidth(), knob->label().toStdString());
            CHECK(knob->slider().getWidth() >= 40);
        }
    });
    std::vector<juce::Component*> modules;
    for (auto* c : content.getChildren()) if (c != &rig.editor->flow()) modules.push_back(c);
    for (size_t i = 0; i < modules.size(); ++i)
        for (size_t k = i + 1; k < modules.size(); ++k) CHECK(!modules[i]->getBounds().intersects(modules[k]->getBounds()));
    for (const auto& p : kParams) // longest texts at the ends of each range
        for (float v : {p.min, p.max, ParamCodec::toValue(p.param, 0.377f)}) {
            char text[32];
            ParamCodec::toText(p.param, v, text, sizeof text);
            auto* c = findId(content, p.id);
            CHECK_MSG(textWidth(font(11.5f), text) <= (float) c->getParentComponent()->getWidth(), std::string(p.id) + " " + text);
        }
}

TEST(Gui, screensShowThePlayingSound) {
    Rig rig;
    rig.set(ParamId::osc_b_level, -12);
    rig.set(ParamId::noise_level, -30);
    rig.set(ParamId::filter_cutoff, 900);
    rig.set(ParamId::lfo1_target, (float) ModTarget::cutoff);
    rig.set(ParamId::lfo1_amount, 60);
    rig.set(ParamId::lfo1_rate, 3);
    rig.set(ParamId::env2_target, (float) ModTarget::oscBPosition);
    rig.set(ParamId::env2_amount, -50);
    rig.set(ParamId::lfo2_target, (float) ModTarget::oscAPosition);
    rig.set(ParamId::lfo2_amount, 60);
    rig.set(ParamId::delay_mix, 30);
    rig.set(ParamId::delay_time, 100); // the default echo would come after the picture is taken
    rig.set(ParamId::reverb_mix, 30);
    rig.run(4);
    const auto quiet = rig.editor->createComponentSnapshot(rig.editor->getLocalBounds());
    for (int w = 0; w < FlowLayer::numWires; ++w) CHECK_EQ(rig.editor->flow().level((FlowLayer::Wire) w), 0.0f);
    rig.run(30, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110), juce::MidiMessage::noteOn(1, 64, (juce::uint8) 110)});
    const auto playing = rig.editor->createComponentSnapshot(rig.editor->getLocalBounds());
    save(*rig.editor, "playing");
    CHECK(difference(quiet, playing) > 4000);
    for (int w = 0; w < FlowLayer::numWires; ++w) CHECK_MSG(rig.editor->flow().level((FlowLayer::Wire) w) > 0.1f, std::to_string(w));
    // Every module's own area must have changed, not just the meters.
    visit(rig.editor->content(), [&](juce::Component& c) {
        if (dynamic_cast<Display*>(&c) == nullptr) return;
        const auto r = rig.editor->getLocalArea(&c, c.getLocalBounds());
        CHECK_MSG(difference(quiet.getClippedImage(r), playing.getClippedImage(r)) > 5, r.toString().toStdString());
    });
    rig.run(4);
    CHECK(difference(playing, rig.editor->createComponentSnapshot(rig.editor->getLocalBounds())) > 500);

    rig.run(200, {juce::MidiMessage::allNotesOff(1)});
    rig.editor->refresh(rig.now += 1);
    for (int i = 0; i < 100; ++i) rig.editor->refresh(rig.now += 0.016);
    for (int w = 0; w < FlowLayer::numWires; ++w) CHECK_EQ(rig.editor->flow().level((FlowLayer::Wire) w), 0.0f);
}

TEST(Gui, fmIsVisibleWhilePlaying) {
    Rig rig;
    rig.set(ParamId::osc_a_position, 0);
    rig.set(ParamId::osc_b_position, 0);
    const auto wave = [&] { // the first screen in the window is oscillator A's
        juce::Component* screen = nullptr;
        visit(rig.editor->content(), [&](juce::Component& c) { if (screen == nullptr && dynamic_cast<WaveDisplay*>(&c) != nullptr) screen = &c; });
        return screen->createComponentSnapshot(screen->getLocalBounds());
    };
    rig.run(20, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110)});
    const auto plain = wave();
    rig.set(ParamId::osc_a_warp_type, (float) WarpA::fm);
    rig.set(ParamId::osc_a_warp_amt, 70);
    rig.run(20);
    CHECK(difference(plain, wave()) > 300);
}

TEST(Gui, mutedSourceStaysDark) {
    Rig rig; // osc B and noise are off by default
    rig.run(20, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110)});
    CHECK(rig.editor->flow().level(FlowLayer::fromA) > 0.5f);
    CHECK_EQ(rig.editor->flow().level(FlowLayer::fromB), 0.0f);
    CHECK_EQ(rig.editor->flow().level(FlowLayer::fromNoise), 0.0f);
}

TEST(Gui, neuralFlowOnlyMovesWithAModel) {
    Rig rig;
    rig.run(20, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110)});
    rig.plugin.presets().load(3);
    rig.run(4);
    CHECK_EQ(rig.editor->flow().neuralLevel(), 0.0f);
    CHECK(rig.plugin.neuralFlow().status() == NeuralFlow::Status::noModel);
    CHECK(TargetPanel::statusText(NeuralFlow::Status::noModel).contains("not trained"));

    rig.plugin.neuralFlow().begin();
    for (auto id : {ParamId::osc_a_table, ParamId::osc_a_position, ParamId::filter_cutoff, ParamId::env2_decay, ParamId::delay_mix}) rig.plugin.neuralFlow().decide(id, 0.9f);
    rig.run(4);
    CHECK_EQ(rig.editor->flow().neuralLevel(), 1.0f);
    save(*rig.editor, "neural_test_only");
}

TEST(Gui, randomModuleFillsTheKnobs) {
    Rig rig;
    auto* menu = dynamic_cast<juce::ComboBox*>(findId(*rig.editor, "random_character"));
    auto* roll = dynamic_cast<juce::Button*>(findId(*rig.editor, "random_roll"));
    CHECK(menu != nullptr && roll != nullptr);
    if (menu == nullptr || roll == nullptr) return;
    CHECK_EQ(menu->getNumItems(), kNumCharacters);
    rig.set(ParamId::master_volume, -20);
    rig.run(4);
    CHECK_EQ(rig.editor->flow().randomLevel(), 0.0f);
    for (int c = 0; c < kNumCharacters; ++c) {
        menu->setSelectedItemIndex(c, juce::sendNotificationSync);
        CHECK(rig.plugin.random().character() == (Character) c);
        PresetManager::Values before{};
        for (size_t i = 0; i < before.size(); ++i) before[i] = rig.plugin.value((ParamId) i);
        roll->onClick();
        CHECK(rig.plugin.random().busy());
        for (size_t i = 0; i < before.size(); ++i) CHECK_MSG(rig.plugin.value((ParamId) i) == before[i], "nothing may jump on the press");
        rig.run(1);
        CHECK_EQ(rig.editor->flow().randomLevel(), 1.0f); // the signal leaves at once
        for (int i = 0; i < 400 && rig.plugin.random().drawing(); ++i) { rig.pump(5); rig.editor->refresh(rig.now += 0.005); }
        CHECK(!rig.plugin.random().drawing());
        const auto shot = [&](const char* when) { if (c == (int) Character::pad) save(*rig.editor, (juce::String("random_") + when).toRawUTF8()); };
        // Every knob travels: over many frames, in one direction, without a leap.
        std::array<float, kNumPatchParams> last{}, step{}, from{};
        std::array<int, kNumPatchParams> frames{};
        const auto norm = [&](size_t i) { return rig.plugin.parameter((ParamId) i).getValue(); };
        for (size_t i = 0; i < last.size(); ++i) from[i] = last[i] = norm(i);
        int n = 0;
        for (; n < 200 && rig.plugin.random().busy(); ++n) {
            rig.editor->refresh(rig.now += 1.0 / 60);
            if (n == 8) shot("travelling");
            if (n == 30) shot("gliding");
            for (size_t i = 0; i < last.size(); ++i) {
                const float now = norm(i), d = std::abs(now - last[i]);
                frames[i] += d > 0;
                step[i] = std::max(step[i], d);
                last[i] = now;
            }
        }
        CHECK_MSG(n > 40 && n < 80, std::to_string(n)); // 0.7 to 1.3 s
        for (size_t i = 0; i < last.size(); ++i) {
            const float way = std::abs(last[i] - from[i]);
            if (kParams[i].curve == Curve::choice || kParams[i].curve == Curve::integer || way < 0.05f) continue;
            CHECK_MSG(frames[i] >= 25 && step[i] < 0.08f * way, std::string(kParams[i].id) + " " + std::to_string(frames[i]) + " " + std::to_string(step[i] / way));
        }
        int moved = 0;
        for (size_t i = 0; i < before.size(); ++i) moved += rig.plugin.value((ParamId) i) != before[i];
        CHECK_MSG(moved >= 12, kCharacters[c].id);
        CHECK(rig.plugin.presets().currentName() == juce::String("Random: ") + kCharacters[c].name && !rig.plugin.presets().modified());
        rig.run(4, {juce::MidiMessage::noteOn(1, kCharacters[c].note, (juce::uint8) 100)});
        CHECK_EQ(rig.editor->flow().neuralLevel(), 0.0f); // the model did nothing
        rig.run(30);
        save(*rig.editor, (juce::String("random_") + kCharacters[c].id).toRawUTF8());
        rig.run(140, {juce::MidiMessage::allSoundOff(1)});
        CHECK_EQ(rig.editor->flow().randomLevel(), 0.0f);
    }
    CHECK_NEAR(rig.plugin.value(ParamId::master_volume), -20, 0.01); // play controls stay

    juce::MemoryBlock state;
    rig.plugin.getStateInformation(state);
    const auto other = std::make_unique<PluginProcessor>(rig.temp.folder);
    other->setStateInformation(state.getData(), (int) state.getSize());
    CHECK(other->random().character() == Character::pad);
    CHECK(other->presets().currentName() == "Random: Pad" && !other->presets().modified());
}

TEST(Gui, keyboardPlaysAndShowsNotes) {
    Rig rig;
    rig.plugin.playFromUi(60, 0.8f);
    rig.run(12);
    CHECK(rig.audio.getRMSLevel(0, 0, 512) > 0.02f);
    CHECK(rig.plugin.ui().front().holds(60));
    rig.plugin.playFromUi(60, 0.0f);
    rig.run(60);
    CHECK(rig.audio.getRMSLevel(0, 0, 512) < 1e-4f);
}

// Needs a screen with nothing in front of the window, so it runs with the hardware tests instead of ctest.
TEST(Device, clickingAKeyPlaysIt) {
    Rig rig;
    auto* keyboard = dynamic_cast<Keyboard*>(findId(*rig.editor, "keyboard"));
    CHECK(keyboard != nullptr);
    rig.editor->setVisible(true);
    rig.editor->addToDesktop(juce::ComponentPeer::windowIsTemporary); // JUCE only accepts clicks in a real window
    rig.pump(200);
    const auto mouse = [&](juce::Point<float> at) {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, keyboard, keyboard, {}, at, {}, 1, false);
    };
    const auto key = keyboard->getRectangleForKey(60).getCentre().withY((float) keyboard->getHeight() - 8);
    keyboard->mouseDown(mouse(key));
    rig.run(12);
    CHECK(rig.audio.getRMSLevel(0, 0, 512) > 0.02f);
    CHECK(rig.plugin.ui().front().holds(60));
    keyboard->mouseUp(mouse(key));
    rig.run(60);
    CHECK(rig.audio.getRMSLevel(0, 0, 512) < 1e-4f);
}

// How long the interface thread is busy without a break while the Random module works, in a real window.
TEST(Gui, randomGlideGivesWay) {
    Rig rig;
    auto& random = rig.plugin.random();
    random.setCharacter(Character::random);
    const auto start = [&] {
        random.roll();
        for (int i = 0; i < 400 && random.drawing(); ++i) { rig.pump(5); rig.editor->refresh(rig.now += 0.005); }
        for (int i = 0; i < 36; ++i) rig.editor->refresh(rig.now += 1.0 / 60);
        CHECK(random.busy());
    };
    const auto settle = [&] { for (int i = 0; i < 120; ++i) rig.editor->refresh(rig.now += 1.0 / 60); CHECK(!random.busy()); };

    start(); // a preset chosen on the way wins completely
    rig.plugin.presets().load(3);
    CHECK(!random.busy());
    settle();
    CHECK(rig.plugin.presets().currentName() == "FM Growl" && !rig.plugin.presets().modified());

    start(); // so does a knob the host moves
    rig.set(ParamId::env1_attack, 1234);
    settle();
    CHECK_NEAR(rig.plugin.value(ParamId::env1_attack), 1234, 1);

    start(); // a project saved on the way holds the finished patch
    juce::MemoryBlock state;
    rig.plugin.getStateInformation(state);
    settle();
    const auto other = std::make_unique<PluginProcessor>(rig.temp.folder);
    other->setStateInformation(state.getData(), (int) state.getSize());
    for (int i = 0; i < kNumPatchParams; ++i) CHECK_MSG(std::abs(other->parameter((ParamId) i).getValue() - rig.plugin.parameter((ParamId) i).getValue()) < 1e-4f, kParams[i].id);
    CHECK(!other->presets().modified());

    start(); // pressing again on the way starts from where the knobs are
    start();
    settle();
    CHECK(!rig.plugin.presets().modified());

    random.roll(); // closed window: the patch still arrives
    rig.editor = nullptr;
    for (int i = 0; i < 100 && random.busy(); ++i) rig.pump(20);
    CHECK(!random.busy() && !rig.plugin.presets().modified());
}

TEST(Device, randomiseNeverBlocksTheWindow) {
    Rig rig;
    rig.editor->setVisible(true);
    rig.editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    rig.pump(500);
    struct Busy { double since = 0; std::vector<double> stretches; } busy;
    CFRunLoopObserverContext context{0, &busy, nullptr, nullptr, nullptr};
    const auto observer = CFRunLoopObserverCreate(nullptr, kCFRunLoopEntry | kCFRunLoopAfterWaiting | kCFRunLoopBeforeWaiting | kCFRunLoopExit, true, 1 << 30, []( // last in line: macOS paints from such an observer too
        CFRunLoopObserverRef, CFRunLoopActivity what, void* info) {
        auto& b = *static_cast<Busy*>(info);
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (what == kCFRunLoopEntry || what == kCFRunLoopAfterWaiting) b.since = now;
        else b.stretches.push_back(now - b.since);
    }, &context);
    CFRunLoopAddObserver(CFRunLoopGetCurrent(), observer, kCFRunLoopCommonModes);
    auto* roll = dynamic_cast<juce::Button*>(findId(*rig.editor, "random_roll"));
    for (int round = 0; round < kNumCharacters + 2; ++round) {
        const int c = round % kNumCharacters;
        if (round == kNumCharacters) rig.editor->setSize(1736, 1064); // 1.4 times the design
        rig.plugin.random().setCharacter((Character) c);
        std::atomic<bool> stop{false}; // three held notes, so that every screen and meter moves as well
        std::thread audio([&] {
            juce::MidiBuffer midi;
            for (int n : {57, 60, 64}) midi.addEvent(juce::MidiMessage::noteOn(1, n, (juce::uint8) 100), 0);
            while (!stop) { rig.plugin.processBlock(rig.audio, midi); midi.clear(); std::this_thread::sleep_for(std::chrono::microseconds(11000)); }
            midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
            rig.plugin.processBlock(rig.audio, midi);
        });
        rig.pump(400); // the first moving picture of a new window makes macOS prepare the graphics card, for about 40 ms
        busy.stretches.clear();
        juce::MessageManager::callAsync([roll] { roll->onClick(); });
        std::vector<double> frames;
        {
            const juce::VBlankAttachment screen(rig.editor.get(), [&] { frames.push_back(juce::Time::getMillisecondCounterHiRes()); });
            rig.pump(1500);
        }
        stop = true;
        audio.join();
        double gap = 0;
        for (size_t i = 1; i < frames.size(); ++i) gap = std::max(gap, frames[i] - frames[i - 1]);
        auto& s = busy.stretches;
        std::sort(s.begin(), s.end());
        const auto over = [&](double limit) { return (int) std::count_if(s.begin(), s.end(), [limit](double ms) { return ms > limit; }); };
        std::printf("  %-8s %4d px: en uzun mesgul %.1f ms, 4 ms ustu %d kez; %d kare, en uzun ara %.0f ms\n", kCharacters[c].id, rig.editor->getWidth(), s.back(), over(4), (int) frames.size(), gap);
        CHECK_MSG(frames.size() > 80 && gap < 40, kCharacters[c].id); // 60 per second
        CHECK_MSG(s.back() < 16, kCharacters[c].id);
    }
    CFRunLoopObserverInvalidate(observer);
    CFRelease(observer);
}

TEST(Gui, presetsLoadStepSaveAndSurviveTheHost) {
    Rig rig;
    auto& presets = rig.plugin.presets();
    CHECK_EQ((int) presets.entries().size(), 30);
    CHECK(!presets.modified());
    rig.set(ParamId::master_volume, -20);
    presets.step(1);
    CHECK_EQ(presets.current(), 0);
    CHECK(presets.currentName() == "Sub Round" && !presets.modified());
    CHECK_NEAR(rig.plugin.value(ParamId::master_volume), -20, 0.01); // play controls stay
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 900, 1);
    presets.step(-1);
    CHECK_EQ(presets.current(), 29);

    rig.set(ParamId::filter_cutoff, 1234);
    rig.set(ParamId::osc_a_warp_type, (float) WarpA::fm);
    CHECK(presets.modified());
    CHECK(presets.save("Sub Round").failed());
    CHECK(presets.save("  ").failed());
    CHECK(presets.save("My/Sound").wasOk());
    CHECK(presets.currentName() == "MySound" && !presets.modified());
    CHECK_EQ((int) presets.entries().size(), 31);

    juce::MemoryBlock state;
    rig.plugin.getStateInformation(state);
    presets.loadInit();
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 20000, 1);
    CHECK(presets.load(30));
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 1234, 0.5);
    CHECK_EQ((int) rig.plugin.value(ParamId::osc_a_warp_type), (int) WarpA::fm);

    const auto other = std::make_unique<PluginProcessor>(rig.temp.folder); // too large for the stack
    other->setStateInformation(state.getData(), (int) state.getSize());
    CHECK(other->presets().currentName() == "MySound" && !other->presets().modified());

    rig.temp.folder.getChildFile("Broken.ssv4preset").replaceWithText("not xml");
    presets.rescan();
    CHECK(!presets.load(30));
    for (int i = 0; i < 40; ++i) presets.step(1); // skips the broken file without getting stuck
}

TEST(Gui, everyFactoryPresetReachesTheParameters) {
    Rig rig;
    for (int i = 0; i < 30; ++i) {
        CHECK(rig.plugin.presets().load(i));
        for (int k = 0; k < kNumPatchParams; ++k) {
            const auto& p = kParams[k];
            CHECK_MSG(rig.plugin.value(p.param) >= p.min - 1e-3f && rig.plugin.value(p.param) <= p.max + 1e-3f, p.id);
        }
        CHECK(!rig.plugin.presets().modified());
    }
}

TEST(Gui, targetSoundIsReadAndMeasured) {
    Rig rig;
    const double rate = 48000;
    juce::AudioBuffer<float> tone(1, 96000);
    for (int i = 0; i < tone.getNumSamples(); ++i) {
        const double t = i / rate, w = juce::MathConstants<double>::twoPi * 220.0 * t;
        tone.setSample(0, i, (float) (std::exp(-t) * (0.5 * std::sin(w) + 0.25 * std::sin(2 * w) + 0.12 * std::sin(3 * w))));
    }
    rig.temp.folder.createDirectory();
    const auto file = rig.temp.folder.getChildFile("tone.wav");
    {
        std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor(out, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(24));
        CHECK(writer != nullptr && writer->writeFromAudioSampleBuffer(tone, 0, tone.getNumSamples()));
    }
    auto& target = rig.plugin.target();
    target.load(file);
    for (int i = 0; i < 100 && target.loading(); ++i) rig.pump(20);
    CHECK(target.data() != nullptr);
    if (target.data() == nullptr) return;
    CHECK_EQ(target.data()->note, 57);
    CHECK_NEAR(target.data()->cents, 0, 5);
    CHECK_NEAR(target.data()->seconds, 2, 0.01);
    CHECK(target.data()->mel.getHeight() == TargetSound::kBands);
    rig.run(1);
    save(*rig.editor, "target");

    const auto broken = rig.temp.folder.getChildFile("broken.wav");
    broken.replaceWithText("no audio here");
    target.load(broken);
    for (int i = 0; i < 100 && target.loading(); ++i) rig.pump(20);
    CHECK(target.error().isNotEmpty());
    target.clear();
    CHECK(target.data() == nullptr && target.error().isEmpty());

    std::vector<float> noise(48000);
    juce::Random random(2);
    for (auto& v : noise) v = random.nextFloat() - 0.5f;
    CHECK_EQ(TargetSound::analyse(noise, rate)->note, -1);
}

TEST(Gui, watchingDoesNotAllocateOnTheAudioThread) {
    Rig rig;
    rig.run(4, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110)});
    juce::MidiBuffer midi;
    int seen = 0;
    rig.plugin.playFromUi(64, 0.5f);
    {
        test::AllocationCounter counter;
        for (int i = 0; i < 20; ++i) rig.plugin.processBlock(rig.audio, midi);
        seen = counter.count();
    }
    CHECK_EQ(seen, 0);
}

TEST(Gui, savesPictures) {
    Rig rig;
    rig.run(1);
    save(*rig.editor, "init");
    rig.plugin.presets().load(11);
    rig.run(60, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110), juce::MidiMessage::noteOn(1, 60, (juce::uint8) 110), juce::MidiMessage::noteOn(1, 64, (juce::uint8) 110)});
    save(*rig.editor, "pad");
    rig.editor->setSize(930, 570);
    save(*rig.editor, "small");
}
