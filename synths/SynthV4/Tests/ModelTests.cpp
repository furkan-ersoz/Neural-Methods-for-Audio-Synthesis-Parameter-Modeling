#include "Clip.h"
#include "GuiRig.h"
#include "Model/TargetAudio.h"

#pragma clang diagnostic ignored "-Wfloat-equal"

namespace {

using Status = NeuralFlow::Status;
constexpr double kRate = 44100;
constexpr int kSamples = 176400;

juce::File modelFolder() { return juce::File(SSV4_MODEL_DIR); }

// model.json with changes; the ONNX files stay where they are.
juce::File changedModel(const TempFolder& temp, const std::function<void(juce::DynamicObject&)>& change) {
    const auto json = juce::JSON::parse(modelFolder().getChildFile("model.json"));
    for (const auto& f : json["files"].getDynamicObject()->getProperties()) f.value.getDynamicObject()->setProperty("file", modelFolder().getChildFile(f.value["file"].toString()).getFullPathName());
    change(*json.getDynamicObject());
    const auto folder = temp.folder.getNonexistentChildFile("model", "");
    folder.createDirectory();
    folder.getChildFile("model.json").replaceWithText(juce::JSON::toString(json));
    return folder;
}

void fewSteps(juce::DynamicObject& json) { json.setProperty("times", juce::Array<juce::var>{0.0, 0.25, 0.5, 0.75, 1.0}); }

juce::File writeWav(const juce::File& file, const juce::AudioBuffer<float>& audio, double rate, int bits) {
    file.getParentDirectory().createDirectory();
    std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
    const auto writer = juce::WavAudioFormat().createWriterFor(out, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(audio.getNumChannels()).withBitsPerSample(bits)
        .withSampleFormat(bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint : juce::AudioFormatWriterOptions::SampleFormat::automatic));
    CHECK(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
    return file;
}

double tone(double t) { return t < 0 ? 0 : std::exp(-t) * (0.4 * std::sin(1382.300767 * t) + 0.2 * std::sin(2764.601535 * t) + 0.1 * std::sin(4146.902302 * t)); } // 220 Hz: note 57, A2 where middle C is C3

juce::File toneFile(const TempFolder& temp, const char* name = "tone.wav") {
    juce::AudioBuffer<float> audio(1, 88200);
    for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample(0, i, (float) tone(i / kRate));
    return writeWav(temp.folder.getChildFile(name), audio, kRate, 24);
}

bool waitFor(Rig& rig, const std::function<bool()>& done, int ms = 60000) {
    for (const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; juce::Time::getMillisecondCounter() < end;) {
        if (done()) return true;
        rig.pump(3);
        if (rig.editor) rig.editor->refresh(rig.now += 0.003);
    }
    return done();
}

Patch knobs(Rig& rig) {
    Patch p{};
    for (size_t i = 0; i < p.size(); ++i) p[i] = rig.plugin.value((ParamId) i);
    return p;
}

} // namespace

// The clips of deneme-100. Three of them start below -80 dB for 5 ms or more; those lose that start and nothing else.
TEST(Target, trainingClipsPassBitForBit) {
    const TempFolder temp;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    datagen::ClipMaker maker;
    int cut = 0;
    for (std::uint64_t i = 0; i < 100; ++i) {
        const auto clip = maker.make(4, i, Character::dataGen, 1);
        juce::AudioBuffer<float> audio(1, kSamples);
        std::vector<int> whole((size_t) kSamples); // as integers, so that writing rounds nothing
        for (int k = 0; k < kSamples; ++k) {
            audio.setSample(0, k, (float) clip.audio[(size_t) k] / 32768.0f);
            whole[(size_t) k] = (int) clip.audio[(size_t) k] * 65536;
        }
        const auto file = temp.folder.getChildFile("clip" + juce::String((int) i) + ".wav");
        temp.folder.createDirectory();
        {
            std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
            const auto writer = juce::WavAudioFormat().createWriterFor(out, juce::AudioFormatWriterOptions{}.withSampleRate(kRate).withNumChannels(1).withBitsPerSample(16));
            const int* channels[] = {whole.data(), nullptr};
            CHECK(writer != nullptr && writer->write(channels, kSamples));
        }
        const auto data = TargetSound::read(formats, file);
        CHECK(data != nullptr);
        if (data == nullptr) return;
        const auto ready = prepareTarget(data->mono, data->rate, kRate, kSamples, -1);
        const float top = audio.getMagnitude(0, kSamples);
        int start = 0;
        while (std::abs(audio.getSample(0, start)) < 1e-4f * top) ++start;
        if (start < 221) start = 0; // 5 ms
        cut += start > 0;
        CHECK_NEAR(ready.skipped, start / kRate, 1e-9);
        CHECK_EQ(ready.sound.size(), (size_t) kSamples);
        int changed = 0;
        for (int k = 0; k < kSamples; ++k) changed += ready.sound[(size_t) k] != (k + start < kSamples ? audio.getSample(0, k + start) : 0.0f);
        CHECK_MSG(changed == 0, "klip " + std::to_string(i) + ": " + std::to_string(changed));
        if (i == 45) CHECK_NEAR(ready.skipped, 0.0137, 0.0001); // 256 ms below -60 dB are its attack, not silence
    }
    CHECK_EQ(cut, 3);
}

TEST(Target, silenceInFrontChangesNothing) {
    datagen::ClipMaker maker;
    for (std::uint64_t i = 0; i < 20; ++i) {
        const auto clip = maker.make(4, i, Character::dataGen, 1);
        std::vector<float> sound((size_t) kSamples);
        for (int k = 0; k < kSamples; ++k) sound[(size_t) k] = (float) clip.audio[(size_t) k] / 32768.0f;
        std::vector<float> first;
        for (const int pad : {441, 1323, 3528}) { // 10, 30 and 80 ms
            auto late = sound;
            late.insert(late.begin(), (size_t) pad, 0.0f);
            const auto ready = prepareTarget(late, kRate, kRate, kSamples, -1);
            CHECK(ready.skipped >= pad / kRate && ready.skipped < pad / kRate + 0.005);
            if (first.empty()) first = ready.sound;
            CHECK(ready.sound == first);
        }
    }
    const std::vector<float> beep(1000, 0.5f);
    for (const int pad : {220, 221}) {
        auto late = beep;
        late.insert(late.begin(), (size_t) pad, 0.0f);
        CHECK_NEAR(prepareTarget(late, kRate, kRate, kSamples, -1).skipped, pad == 221 ? 221 / kRate : 0.0, 1e-9);
    }
}

TEST(Target, otherFilesAreBroughtToTheModelsFormat) {
    const TempFolder temp;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const double rate : {48000.0, 96000.0, 22050.0}) {
        juce::AudioBuffer<float> audio(2, (int) (5 * rate));
        for (int i = 0; i < audio.getNumSamples(); ++i) { // half a second of silence, the right side quieter
            const double v = tone(i / rate - 0.5);
            audio.setSample(0, i, (float) v);
            audio.setSample(1, i, (float) (0.5 * v));
        }
        const auto data = TargetSound::read(formats, writeWav(temp.folder.getChildFile("stereo" + juce::String(rate) + ".wav"), audio, rate, 24));
        CHECK(data != nullptr);
        if (data == nullptr) return;
        CHECK_EQ(data->note, 57);
        const auto ready = prepareTarget(data->mono, data->rate, kRate, kSamples, -1);
        CHECK_NEAR(ready.skipped, 0.5, 0.0005);
        CHECK_EQ(ready.sound.size(), (size_t) kSamples);
        float peak = 0;
        for (float v : ready.sound) peak = std::max(peak, std::abs(v));
        CHECK_NEAR(20 * std::log10(peak), -1, 0.001);
        double error = 0, energy = 0, gain = 0, own = 0;
        const double late = ready.skipped - 0.5; // it starts between two samples of the model's rate
        for (int k = 0; k < kSamples; ++k) { const double want = tone(k / kRate + late); gain += want * (double) ready.sound[(size_t) k]; own += want * want; }
        gain /= own;
        for (int k = 0; k < kSamples; ++k) { const double want = gain * tone(k / kRate + late), d = (double) ready.sound[(size_t) k] - want; error += d * d; energy += want * want; }
        CHECK_MSG(10 * std::log10(error / energy) < -50, std::to_string(rate) + " Hz: " + std::to_string(10 * std::log10(error / energy)) + " dB");
    }

    // What the lower rate cannot hold must not fold back.
    std::vector<float> high(96000);
    for (size_t i = 0; i < high.size(); ++i) high[i] = (float) (0.5 * std::sin(6.283185307 * 1000 * (double) i / 96000) + 0.5 * std::sin(6.283185307 * 30000 * (double) i / 96000));
    const auto ready = prepareTarget(high, 96000, kRate, kSamples, -1);
    double rest = 0, all = 0;
    for (int k = 2000; k < 42000; ++k) {
        const double v = ready.sound[(size_t) k], w = 6.283185307 * 1000 / kRate;
        const double notched = v - 2 * std::cos(w) * (double) ready.sound[(size_t) k - 1] + (double) ready.sound[(size_t) k - 2];
        rest += notched * notched;
        all += v * v;
    }
    CHECK_MSG(10 * std::log10(rest / all) < -50, std::to_string(10 * std::log10(rest / all)));
}

TEST(Target, silentAndTinySoundsAreRefused) {
    CHECK(prepareTarget({}, kRate, kRate, kSamples, -1).sound.empty());
    CHECK(prepareTarget(std::vector<float>(1000), kRate, kRate, kSamples, -1).sound.empty());
    CHECK(prepareTarget(std::vector<float>(1000, 1e-6f), 48000, kRate, kSamples, -1).sound.empty());
    CHECK_EQ(prepareTarget({0.5f, -0.5f}, 48000, kRate, kSamples, -1).sound.size(), (size_t) kSamples);
}

TEST(Target, brokenFilesAreNotAudio) {
    const TempFolder temp;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::AudioBuffer<float> audio(1, 5000);
    for (int i = 0; i < 5000; ++i) audio.setSample(0, i, (float) tone(i / kRate));
    audio.setSample(0, 1000, std::numeric_limits<float>::quiet_NaN());
    CHECK(TargetSound::read(formats, writeWav(temp.folder.getChildFile("nan.wav"), audio, kRate, 32)) == nullptr);
    const auto text = temp.folder.getChildFile("text.wav");
    text.replaceWithText("no audio here");
    CHECK(TargetSound::read(formats, text) == nullptr);
    juce::MemoryBlock start;
    toneFile(temp).loadFileAsData(start);
    start.setSize(60);
    const auto cut = temp.folder.getChildFile("cut.wav");
    cut.replaceWithData(start.getData(), start.getSize());
    const auto data = TargetSound::read(formats, cut); // a header and 8 bytes: whatever comes out, it must not crash
    if (data != nullptr) prepareTarget(data->mono, data->rate, kRate, kSamples, -1);
    CHECK(TargetSound::read(formats, temp.folder.getChildFile("missing.wav")) == nullptr);
}

TEST(Model, everythingComesFromModelJson) {
    const TempFolder temp;
    PatchModel::Spec spec;
    CHECK(PatchModel::read(modelFolder(), spec).isEmpty());
    CHECK_EQ(spec.steps(), 32);
    CHECK_EQ(spec.stateSize, 203);
    CHECK_EQ(spec.guidance, 2.0f);
    CHECK_EQ(spec.playable(-1), 60);
    CHECK_EQ(spec.playable(23), 35);
    CHECK_EQ(spec.playable(90), 78);
    CHECK_EQ(spec.playable(57), 57);

    CHECK(PatchModel::read(changedModel(temp, fewSteps), spec).isEmpty());
    CHECK_EQ(spec.steps(), 4);
    CHECK(PatchModel::read(changedModel(temp, [](auto& j) { j.setProperty("guidance", 3); j.getProperty("params").getArray()->swap(0, 46); }), spec).isEmpty());
    CHECK_EQ(spec.guidance, 3.0f);
    CHECK(spec.order.front() == ParamId::reverb_mix && spec.order.back() == ParamId::osc_a_table);

    const auto reason = [&](const std::function<void(juce::DynamicObject&)>& change) { PatchModel::Spec s; return PatchModel::read(changedModel(temp, change), s); };
    CHECK(reason([](auto& j) { j.setProperty("schema_digest", "other"); }) == "Model is for another parameter schema");
    CHECK(reason([](auto& j) { j.setProperty("model", "regression"); }) == "Not a SynthV4 flow model");
    CHECK(reason([](auto& j) { j.getProperty("params").getArray()->remove(3); }) == "Model has other parameters");
    CHECK(reason([](auto& j) { j.getProperty("params").getArray()->set(3, "osc_a_table"); }) == "Model has other parameters");
    CHECK(reason([](auto& j) { j.getProperty("audio").getDynamicObject()->setProperty("sample_rate", 48000); }) == "Model needs another sound format");
    CHECK(reason([](auto& j) { j.removeProperty("times"); }) == "model.json is damaged");
    CHECK(reason([](auto& j) { j.getProperty("files").getDynamicObject()->removeProperty("distance"); }) == "Model file missing: distance.onnx");
    CHECK(PatchModel::read(temp.folder.getChildFile("nowhere"), spec) == "Model not found");
    const auto damaged = temp.folder.getChildFile("damaged");
    damaged.createDirectory();
    damaged.getChildFile("model.json").replaceWithText("{ \"model\": ");
    CHECK(PatchModel::read(damaged, spec) == "model.json is damaged");
}

TEST(Model, pluginsShareOneModel) {
    PatchModel::Spec spec;
    CHECK(PatchModel::read(modelFolder(), spec).isEmpty());
    const auto a = PatchModel::open(spec), b = PatchModel::open(spec);
    CHECK(a == b);
}

TEST(Model, aDroppedSoundSetsTheKnobs) {
    const TempFolder temp;
    Rig rig(changedModel(temp, fewSteps));
    auto& flow = rig.plugin.neuralFlow();
    auto* panel = dynamic_cast<TargetPanel*>(findId(*rig.editor, "target"));
    auto* again = dynamic_cast<juce::Button*>(findId(*rig.editor, "target_again"));
    CHECK(panel != nullptr && again != nullptr);
    if (panel == nullptr || again == nullptr) return;
    rig.set(ParamId::master_volume, -20);
    rig.run(1);
    CHECK(flow.status() == Status::idle && !again->isVisible());
    const auto before = knobs(rig);

    panel->filesDropped({toneFile(temp).getFullPathName()}, 0, 0);
    bool moved = false, dark = false;
    juce::StringArray seen;
    CHECK(waitFor(rig, [&] {
        if (flow.running()) {
            moved |= knobs(rig) != before;
            seen.addIfNotAlreadyThere(TargetPanel::statusText(flow));
            if (flow.status() == Status::deciding && flow.step() == 2) { rig.run(1); dark |= rig.editor->flow().neuralLevel() < 1; save(*rig.editor, "model_step"); }
        }
        return flow.status() == Status::done;
    }));
    CHECK(!moved && !dark); // no candidate ever shows on the knobs
    CHECK_MSG(seen.contains("Listening") && seen.contains("Step 2/4") && seen.contains("Playing 16 candidates"), seen.joinIntoString("|").toStdString());
    CHECK(rig.plugin.match().result().has_value());
    if (!rig.plugin.match().result()) return;
    const auto first = *rig.plugin.match().result();
    rig.editor->refresh(rig.now += 0.01);
    CHECK_EQ(rig.editor->flow().neuralLevel(), 0.0f);
    CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::model), 1.0f);
    CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::preset), 0.0f);
    rig.settle();
    for (size_t i = 0; i < before.size(); ++i) CHECK_NEAR(ParamCodec::toNorm((ParamId) i, rig.plugin.value((ParamId) i)), ParamCodec::toNorm((ParamId) i, first.found.candidates[first.found.best].patch[i]), 1e-4);
    for (const auto& c : first.found.candidates) CHECK(c.db >= first.found.candidates[first.found.best].db);
    for (float a : first.found.agreement) CHECK(a >= 1.0f / 16 - 1e-6f && a <= 1.0f + 1e-6f);
    CHECK_EQ(first.note, 57);
    CHECK_NEAR(rig.plugin.value(ParamId::master_volume), -20, 0.01);
    CHECK(rig.plugin.presets().currentName() == "Match: tone" && !rig.plugin.presets().modified());
    CHECK_MSG(panel->resultText().startsWith("Play A2, ") && panel->resultText().contains(" dB in "), panel->resultText().toStdString());
    rig.run(60);
    CHECK_EQ(rig.editor->flow().glideLevel(PatchGlide::Source::model), 0.0f);
    CHECK_EQ(flow.confidence(ParamId::env1_attack), first.found.agreement[(size_t) ParamId::env1_attack]);
    save(*rig.editor, "model_done");

    CHECK(again->isVisible());
    again->onClick();
    CHECK(flow.running() && !rig.plugin.match().result());
    CHECK(waitFor(rig, [&] { return flow.status() == Status::done; }));
    CHECK(rig.plugin.match().result().has_value());
    if (const auto& r = rig.plugin.match().result()) CHECK(r->found.candidates[0].patch != first.found.candidates[0].patch); // new noise
}

TEST(Model, otherPatchesEndTheSearch) {
    const TempFolder temp;
    Rig rig(modelFolder());
    auto& flow = rig.plugin.neuralFlow();
    auto& match = rig.plugin.match();
    juce::MemoryBlock project;
    rig.plugin.getStateInformation(project);
    rig.plugin.target().load(toneFile(temp));
    CHECK(waitFor(rig, [&] { return flow.status() == Status::deciding; }));
    const std::function<void()> others[] = {[&] { rig.plugin.presets().load(2); }, [&] { rig.plugin.random().roll(); }, [&] { rig.plugin.setStateInformation(project.getData(), (int) project.getSize()); }};
    for (const auto& other : others) {
        CHECK(flow.running());
        other();
        rig.editor->refresh(rig.now += 0.01);
        CHECK(flow.status() == Status::idle && !match.result());
        CHECK(match.canTryAgain());
        waitFor(rig, [&] { return !rig.plugin.glide().busy(); });
        const auto now = knobs(rig);
        waitFor(rig, [] { return false; }, 300); // an ended search must not come back
        CHECK(knobs(rig) == now && flow.status() == Status::idle);
        match.again();
        CHECK(waitFor(rig, [&] { return flow.status() == Status::deciding; }));
    }
    rig.set(ParamId::filter_cutoff, 500); // a knob does not end it
    rig.editor->refresh(rig.now += 0.01);
    CHECK(flow.running());
    rig.plugin.target().clear();
    CHECK(waitFor(rig, [&] { return flow.status() == Status::idle; }, 1000));
}

TEST(Model, newSoundsAndClosedWindowsEndTheSearch) {
    const TempFolder temp;
    const auto model = changedModel(temp, fewSteps);
    const auto a = toneFile(temp, "a.wav"), b = toneFile(temp, "b.wav");
    {
        Rig rig(model);
        auto& flow = rig.plugin.neuralFlow();
        rig.plugin.target().load(a);
        CHECK(waitFor(rig, [&] { return flow.running(); }));
        for (int i = 0; i < 6; ++i) { rig.plugin.target().load(i % 2 ? b : a); rig.pump(15); } // the last one counts
        CHECK(waitFor(rig, [&] { return flow.status() == Status::done; }));
        CHECK(rig.plugin.presets().currentName() == "Match: b");

        rig.settle();
        rig.plugin.match().again();
        CHECK(flow.running());
        const auto before = knobs(rig);
        rig.editor = nullptr; // the window closes
        CHECK(flow.status() == Status::idle);
        waitFor(rig, [] { return false; }, 500);
        CHECK(knobs(rig) == before);
        rig.plugin.target().load(a); // nobody watches: no search
        waitFor(rig, [] { return false; }, 300);
        CHECK(flow.status() == Status::idle);
        rig.editor = std::make_unique<Editor>(rig.plugin);
        CHECK(rig.plugin.match().canTryAgain());
        rig.plugin.match().again();
        CHECK(flow.running());
    } // the plugin goes while it is searching
    for (int wait : {0, 5, 40}) {
        Rig rig(model);
        rig.plugin.target().load(a);
        waitFor(rig, [&] { return rig.plugin.neuralFlow().running(); });
        rig.pump(wait);
    }
}

TEST(Model, soundsThatCannotBeSearchedAreExplained) {
    const TempFolder temp;
    Rig rig(changedModel(temp, fewSteps));
    auto* panel = dynamic_cast<TargetPanel*>(findId(*rig.editor, "target"));
    if (panel == nullptr) return;
    auto& target = rig.plugin.target();
    const auto before = knobs(rig);
    target.load(writeWav(temp.folder.getChildFile("silent.wav"), [] { juce::AudioBuffer<float> x(1, 44100); x.clear(); return x; }(), kRate, 16));
    CHECK(waitFor(rig, [&] { return rig.plugin.match().problem().isNotEmpty(); }));
    CHECK(panel->resultText() == "This sound is silent");
    rig.run(1);
    save(*rig.editor, "model_silent");
    const auto broken = temp.folder.getChildFile("broken.wav");
    broken.replaceWithText("no audio here");
    target.load(broken);
    CHECK(waitFor(rig, [&] { return !target.loading(); }));
    waitFor(rig, [] { return false; }, 100);
    CHECK(rig.plugin.neuralFlow().status() == Status::idle && target.error().isNotEmpty() && !rig.plugin.match().canTryAgain());
    CHECK(knobs(rig) == before);
}

TEST(Model, damagedOnnxFilesTurnTheModelOff) {
    const TempFolder temp;
    const auto junk = temp.folder.getChildFile("junk.onnx");
    temp.folder.createDirectory();
    junk.replaceWithText("not a network");
    Rig rig(changedModel(temp, [&](auto& j) { j.getProperty("files")["encoder"].getDynamicObject()->setProperty("file", junk.getFullPathName()); }));
    CHECK(rig.plugin.neuralFlow().status() == Status::idle);
    rig.plugin.target().load(toneFile(temp));
    CHECK(waitFor(rig, [&] { return rig.plugin.neuralFlow().status() == Status::noModel; }));
    CHECK(rig.plugin.neuralFlow().reason() == "The model files cannot be opened");
    CHECK(!rig.plugin.match().canTryAgain());
}

TEST(Model, playingGoesOnDuringASearch) {
    const TempFolder temp;
    Rig rig(modelFolder());
    rig.plugin.target().load(toneFile(temp));
    CHECK(waitFor(rig, [&] { return rig.plugin.neuralFlow().status() == Status::deciding; }));
    juce::MidiBuffer note, none;
    note.addEvent(juce::MidiMessage::noteOn(1, 57, (juce::uint8) 100), 0);
    rig.plugin.processBlock(rig.audio, note);
    float quietest = 1;
    int allocations = 0;
    for (int i = 0; i < 40; ++i) {
        {
            const test::AllocationCounter counter;
            rig.plugin.processBlock(rig.audio, none);
            allocations += counter.count();
        }
        if (i > 4) quietest = std::min(quietest, rig.audio.getRMSLevel(0, 0, 512));
        rig.pump(5);
    }
    CHECK(rig.plugin.neuralFlow().running());
    CHECK_EQ(allocations, 0);
    CHECK_MSG(quietest > 0.01f, std::to_string(quietest));
}
