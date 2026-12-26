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
    void settle() { for (int i = 0; i < 200 && plugin.glide().busy(); ++i) editor->refresh(now += 1.0 / 60); } // until the knobs have arrived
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
    for (auto* c : content.getChildren()) if (c != &rig.editor->flow() && c != &rig.editor->jacks()) modules.push_back(c);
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
    CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::random), 0.0f);
    for (int c = 0; c < kNumCharacters; ++c) {
        menu->setSelectedItemIndex(c, juce::sendNotificationSync);
        CHECK(rig.plugin.random().character() == (Character) c);
        PresetManager::Values before{};
        for (size_t i = 0; i < before.size(); ++i) before[i] = rig.plugin.value((ParamId) i);
        roll->onClick();
        CHECK(rig.plugin.glide().busy());
        for (size_t i = 0; i < before.size(); ++i) CHECK_MSG(rig.plugin.value((ParamId) i) == before[i], "nothing may jump on the press");
        rig.run(1);
        CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::random), 1.0f); // the signal leaves at once
        for (int i = 0; i < 400 && rig.plugin.glide().waiting(); ++i) { rig.pump(5); rig.editor->refresh(rig.now += 0.005); }
        CHECK(!rig.plugin.glide().waiting());
        const auto shot = [&](const char* when) { if (c == (int) Character::pad) save(*rig.editor, (juce::String("random_") + when).toRawUTF8()); };
        // Every knob travels: over many frames, in one direction, without a leap.
        std::array<float, kNumPatchParams> last{}, step{}, from{};
        std::array<int, kNumPatchParams> frames{};
        const auto norm = [&](size_t i) { return rig.plugin.parameter((ParamId) i).getValue(); };
        for (size_t i = 0; i < last.size(); ++i) from[i] = last[i] = norm(i);
        int n = 0;
        for (; n < 200 && rig.plugin.glide().busy(); ++n) {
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
        CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::random), 0.0f);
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
TEST(Gui, presetsGlideAsWell) {
    Rig rig;
    using G = PatchGlide::Source;
    auto& presets = rig.plugin.presets();
    auto& flow = rig.editor->flow();
    rig.run(2);
    const auto norm = [&](ParamId id) { return rig.plugin.parameter(id).getValue(); };
    const float before = norm(ParamId::filter_cutoff), goal = ParamCodec::toNorm(ParamId::filter_cutoff, 900);
    presets.step(1); // Sub Round
    CHECK(presets.currentName() == "Sub Round");
    CHECK_EQ(norm(ParamId::filter_cutoff), before); // nothing jumps on the press
    int frames = 0, moving = 0;
    float last = before, largest = 0;
    for (; frames < 200 && rig.plugin.glide().busy(); ++frames) {
        rig.editor->refresh(rig.now += 1.0 / 60);
        if (frames == 0) {
            CHECK_EQ(flow.glideLevel(G::preset), 1.0f); // the preset's cable, not the Random module's and not the model's
            CHECK_EQ(flow.glideLevel(G::random), 0.0f);
            CHECK_EQ(flow.neuralLevel(), 0.0f);
        }
        if (frames == 10) save(*rig.editor, "preset_travelling");
        const float now = norm(ParamId::filter_cutoff);
        CHECK(now <= last + 1e-6f); // from 20 kHz down, without turning back
        largest = std::max(largest, last - now);
        moving += now < last;
        last = now;
    }
    CHECK_MSG(frames > 40 && frames < 80, std::to_string(frames));
    CHECK(moving >= 25 && largest < 0.08f * (before - goal));
    CHECK_NEAR(last, goal, 1e-4);
    CHECK(!presets.modified());

    for (int i = 0; i < 5; ++i) { presets.step(1); for (int k = 0; k < 6; ++k) rig.editor->refresh(rig.now += 1.0 / 60); } // fast clicks: the last one counts
    rig.settle();
    CHECK_EQ(presets.current(), 5);
    CHECK(!presets.modified());

    presets.load(0); // saving on the way saves the whole preset
    for (int k = 0; k < 20; ++k) rig.editor->refresh(rig.now += 1.0 / 60);
    CHECK(rig.plugin.glide().busy());
    CHECK(presets.save("Copy").wasOk());
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 900, 1);

    rig.editor = nullptr; // nobody watches: at once
    presets.load(2);
    CHECK(!rig.plugin.glide().busy() && !presets.modified());
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 260, 1);
}

TEST(Gui, everyCableEndsInAJack) {
    Rig rig;
    // Amber: 3 sources, filter in and out, amp in and out, delay in and out, reverb in and out, output. Blue: 10 modules,
    // the preset menu, Random, and the target sound's two.
    CHECK_EQ(rig.editor->flow().numJacks(), 12 + 14);
}

TEST(Gui, rejectedPatchesNeverReachTheKnobsOrTheEngine) {
    struct Writes final : juce::AudioProcessorParameter::Listener { // every value anything sets, not only what a frame shows
        std::array<std::vector<float>, kNumParams> all;
        void parameterValueChanged(int i, float v) override { all[(size_t) i].push_back(v); }
        void parameterGestureChanged(int, bool) override {}
        bool empty() const { return std::all_of(all.begin(), all.end(), [](const auto& v) { return v.empty(); }); }
    };
    Randomiser judge;
    struct Case { Character character; double silent; }; // the last three are hardly ever silent, so there the test asks for more
    for (const auto [c, silent] : {Case{Character::random, Randomiser::kSilent}, {Character::dataGen, Randomiser::kSilent}, {Character::bass, -20}, {Character::lead, -20}, {Character::pad, -20}}) {
        const int note = kCharacters[(int) c].note;
        const char* name = kCharacters[(int) c].id;
        std::uint64_t seed = 0;
        int rejected = 0;
        Patch accepted{};
        for (; seed < 400 && rejected == 0; ++seed) { // a press whose first candidate is rejected
            Rng rng(seed);
            accepted = draw(c, rng);
            if (judge.loudness(accepted, note) > silent) continue;
            do { accepted = draw(c, rng); ++rejected; } while (rejected < 19 && judge.loudness(accepted, note) <= silent);
            if (judge.loudness(accepted, note) <= silent) rejected = 0;
        }
        CHECK_MSG(rejected > 0, name);
        --seed;

        const auto rigs = std::make_unique<std::array<Rig, 2>>(); // too large for the stack
        Rig &rig = (*rigs)[0], &untouched = (*rigs)[1];
        rig.plugin.random().setCharacter(c);
        for (auto* r : {&rig, &untouched}) r->run(20, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 100)});
        Writes writes;
        std::array<float, kNumParams> start{};
        for (const auto& p : kParams) {
            start[(size_t) p.param] = rig.plugin.parameter(p.param).getValue();
            rig.plugin.parameter(p.param).addListener(&writes);
        }
        const auto wait = [&] {
            int blocks = 0;
            for (; blocks < 2000 && rig.plugin.glide().waiting(); ++blocks) { // while candidates are drawn and rejected
                for (auto* r : {&rig, &untouched}) r->run(1);
                bool same = true;
                for (int ch = 0; ch < 2; ++ch) same &= std::equal(rig.audio.getReadPointer(ch), rig.audio.getReadPointer(ch) + 512, untouched.audio.getReadPointer(ch));
                CHECK_MSG(same && rig.audio.getMagnitude(0, 512) > 1e-3f, name); // the engine plays the old patch, to the bit
                CHECK_MSG(writes.empty(), name);
                rig.pump(1);
            }
            CHECK_MSG(blocks > 0 && !rig.plugin.glide().waiting(), name);
        };

        const auto before = rig.plugin.presets().currentName();
        rig.plugin.random().roll(seed, 100); // every candidate rejected: the old patch stays and the cable goes dark
        wait();
        rig.run(200);
        CHECK_MSG(writes.empty() && !rig.plugin.glide().busy() && rig.plugin.presets().currentName() == before, name);
        CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::random), 0.0f);
        untouched.run(200);

        rig.plugin.random().roll(seed, silent);
        wait();
        rig.settle();
        for (const auto& p : kParams) {
            const auto i = (size_t) p.param;
            const float goal = rig.plugin.parameter(p.param).getValue();
            const bool level = p.param == ParamId::osc_a_level || p.param == ParamId::osc_b_level || p.param == ParamId::noise_level;
            if ((int) i >= kNumPatchParams) CHECK_MSG(writes.all[i].empty(), p.id);
            else if (!level || c == Character::random || c == Character::dataGen) CHECK_MSG(std::abs(goal - ParamCodec::toNorm(p.param, accepted[i])) < 1e-4f, std::string(name) + " " + p.id);
            float last = start[i];
            for (float v : writes.all[i]) { // straight from the old value to the accepted one
                CHECK_MSG(p.curve == Curve::choice ? v == goal : (v - last) * (goal - last) >= -1e-9f && std::abs(goal - v) <= std::abs(goal - last) + 1e-5f, std::string(name) + " " + p.id);
                last = v;
            }
            rig.plugin.parameter(p.param).removeListener(&writes);
        }
    }
}

TEST(Gui, randomGlideGivesWay) {
    Rig rig;
    auto& random = rig.plugin.random();
    auto& glide = rig.plugin.glide();
    random.setCharacter(Character::random);
    const auto start = [&] {
        random.roll();
        for (int i = 0; i < 400 && glide.waiting(); ++i) { rig.pump(5); rig.editor->refresh(rig.now += 0.005); }
        for (int i = 0; i < 36; ++i) rig.editor->refresh(rig.now += 1.0 / 60);
        CHECK(glide.busy());
    };
    const auto settle = [&] { for (int i = 0; i < 120; ++i) rig.editor->refresh(rig.now += 1.0 / 60); CHECK(!glide.busy()); };

    start(); // a preset chosen on the way wins completely
    rig.plugin.presets().load(3);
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

    start(); // pressing again on the way starts from where the knobs are, and nothing jumps while the next patch is drawn
    std::array<float, kNumPatchParams> last{};
    for (size_t i = 0; i < last.size(); ++i) last[i] = rig.plugin.parameter((ParamId) i).getValue();
    random.roll();
    float largest = 0;
    for (int n = 0; n < 400 && glide.busy(); ++n) {
        rig.pump(2);
        rig.editor->refresh(rig.now += 1.0 / 60);
        for (size_t i = 0; i < last.size(); ++i) {
            const float now = rig.plugin.parameter((ParamId) i).getValue();
            if (kParams[i].curve != Curve::choice) largest = std::max(largest, std::abs(now - last[i]));
            last[i] = now;
        }
    }
    CHECK_MSG(largest < 0.08f, std::to_string(largest)); // of the knob's whole way, in one frame
    settle();
    CHECK(!rig.plugin.presets().modified());

    random.roll(); // closed window: the patch still arrives
    rig.editor = nullptr;
    for (int i = 0; i < 100 && glide.busy(); ++i) rig.pump(20);
    CHECK(!glide.busy() && !rig.plugin.presets().modified());
}

TEST(Device, aNewPatchNeverBlocksTheWindow) {
    Rig rig;
    rig.editor->setVisible(true);
    rig.editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    rig.pump(500);
    // The thread's own processor time tells work of ours from waiting for the system.
    struct Busy { double since = 0, cpuSince = 0, longest = 0, itsCpu = 0, itsTime = 0; std::vector<double> stretches; static double cpu() { return (double) clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) * 1e-6; } } busy;
    CFRunLoopObserverContext context{0, &busy, nullptr, nullptr, nullptr};
    const auto observer = CFRunLoopObserverCreate(nullptr, kCFRunLoopEntry | kCFRunLoopAfterWaiting | kCFRunLoopBeforeWaiting | kCFRunLoopExit, true, 1 << 30, []( // last in line: macOS paints from such an observer too
        CFRunLoopObserverRef, CFRunLoopActivity what, void* info) {
        auto& b = *static_cast<Busy*>(info);
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (what == kCFRunLoopEntry || what == kCFRunLoopAfterWaiting) { b.since = now; b.cpuSince = Busy::cpu(); }
        else {
            b.stretches.push_back(now - b.since);
            if (now - b.since > b.longest) { b.longest = now - b.since; b.itsCpu = Busy::cpu() - b.cpuSince; b.itsTime = now; }
        }
    }, &context);
    CFRunLoopAddObserver(CFRunLoopGetCurrent(), observer, kCFRunLoopCommonModes);
    auto* roll = dynamic_cast<juce::Button*>(findId(*rig.editor, "random_roll"));
    struct Round { int character, width; }; // no character: the next preset
    for (const auto [c, width] : std::initializer_list<Round>{{0, 1240}, {1, 1240}, {2, 1240}, {3, 1240}, {4, 1240}, {-1, 1240}, {-1, 1240}, {0, 1736}, {1, 1736}, {-1, 1736}}) {
        if (width != rig.editor->getWidth()) rig.editor->setSize(width, 1064); // 1.4 times the design
        if (c >= 0) rig.plugin.random().setCharacter((Character) c);
        const char* name = c >= 0 ? kCharacters[c].id : "preset";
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
        busy.longest = 0;
        const double pressed = juce::Time::getMillisecondCounterHiRes();
        juce::MessageManager::callAsync([&, preset = c < 0] { if (preset) rig.plugin.presets().step(1); else roll->onClick(); });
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
        std::printf("  %-8s %4d px: en uzun mesgul %.1f ms (islemci %.1f, basistan %.0f ms sonra), 4 ms ustu %d kez; %d kare, en uzun ara %.0f ms\n", name, rig.editor->getWidth(), s.back(), busy.itsCpu, busy.itsTime - pressed, over(4), (int) frames.size(), gap);
        CHECK_MSG(frames.size() > 80 && gap < 40, name); // 60 per second
        CHECK_MSG(s.back() < 16, name);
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
    rig.settle();
    CHECK(presets.currentName() == "Sub Round" && !presets.modified());
    CHECK_NEAR(rig.plugin.value(ParamId::master_volume), -20, 0.01); // play controls stay
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 900, 1);
    presets.step(-1);
    CHECK_EQ(presets.current(), 29);
    rig.settle();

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
    rig.settle();
    CHECK_NEAR(rig.plugin.value(ParamId::filter_cutoff), 20000, 1);
    CHECK(presets.load(30));
    rig.settle();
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
        rig.settle();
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
    rig.settle();
    rig.run(60, {juce::MidiMessage::noteOn(1, 57, (juce::uint8) 110), juce::MidiMessage::noteOn(1, 60, (juce::uint8) 110), juce::MidiMessage::noteOn(1, 64, (juce::uint8) 110)});
    save(*rig.editor, "pad");
    rig.editor->setSize(930, 570);
    save(*rig.editor, "small");
}
