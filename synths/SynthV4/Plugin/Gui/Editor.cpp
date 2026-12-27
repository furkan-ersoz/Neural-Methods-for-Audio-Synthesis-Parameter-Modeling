#include "Editor.h"

namespace ssv4::gui {

using P = ParamId;

Editor::Editor(PluginProcessor& p)
    : AudioProcessorEditor(p), processor_(p),
      oscA_(p, "OSC A", colour::oscA, {P::osc_a_table, P::osc_a_warp_type},
            {{P::osc_a_position, "Position"}, {P::osc_a_warp_amt, "Warp"}, {P::osc_a_coarse, "Coarse"}, {P::osc_a_fine, "Fine"}, {P::osc_a_unison, "Unison"}, {P::osc_a_level, "Level"}},
            std::make_unique<WaveDisplay>(colour::oscA, false)),
      oscB_(p, "OSC B", colour::oscB, {P::osc_b_table, P::osc_b_warp_type},
            {{P::osc_b_position, "Position"}, {P::osc_b_warp_amt, "Warp"}, {P::osc_b_coarse, "Coarse"}, {P::osc_b_fine, "Fine"}, {P::osc_b_unison, "Unison"}, {P::osc_b_level, "Level"}},
            std::make_unique<WaveDisplay>(colour::oscB, true)),
      noise_(p, "NOISE", colour::noise, {}, {{P::noise_color, "Color"}, {P::noise_level, "Level"}}, std::make_unique<NoiseDisplay>(colour::noise)),
      filter_(p, "FILTER", colour::filter, {P::filter_type},
              {{P::filter_cutoff, "Cutoff"}, {P::filter_resonance, "Resonance"}, {P::filter_drive, "Drive"}, {P::filter_keytrack, "Keytrack"}},
              std::make_unique<FilterDisplay>(colour::filter)),
      lfo1_(p, "LFO 1", colour::lfo1, {P::lfo1_shape, P::lfo1_target}, {{P::lfo1_rate, "Rate"}, {P::lfo1_amount, "Amount"}}, std::make_unique<LfoDisplay>(colour::lfo1, 1)),
      lfo2_(p, "LFO 2", colour::lfo2, {P::lfo2_shape, P::lfo2_target}, {{P::lfo2_rate, "Rate"}, {P::lfo2_amount, "Amount"}}, std::make_unique<LfoDisplay>(colour::lfo2, 2)),
      env2_(p, "ENV 2", colour::env2, {P::env2_target},
            {{P::env2_attack, "Attack"}, {P::env2_decay, "Decay"}, {P::env2_sustain, "Sustain"}, {P::env2_release, "Release"}, {P::env2_amount, "Amount"}},
            std::make_unique<EnvDisplay>(colour::env2, 2)),
      env1_(p, "ENV 1  AMP", colour::env1, {},
            {{P::env1_attack, "Attack"}, {P::env1_decay, "Decay"}, {P::env1_sustain, "Sustain"}, {P::env1_release, "Release"}}, std::make_unique<EnvDisplay>(colour::env1, 1)),
      delay_(p, "DELAY", colour::effect, {}, {{P::delay_time, "Time"}, {P::delay_feedback, "Feedback"}, {P::delay_mix, "Mix"}}, std::make_unique<DelayDisplay>(colour::effect)),
      reverb_(p, "REVERB", colour::effect, {}, {{P::reverb_decay, "Decay"}, {P::reverb_tone, "Tone"}, {P::reverb_mix, "Mix"}}, std::make_unique<ReverbDisplay>(colour::effect)),
      output_(p, "OUTPUT", colour::signal, {},
              {{P::master_volume, "Volume"}, {P::master_tune, "Tune"}, {P::bend_range, "Bend"}, {P::velocity_amount, "Velocity"}}, std::make_unique<OutputDisplay>(colour::signal)),
      target_(p), random_(p), keyboard_(p, keyboardState_),
      vblank_(this, [this] {
          const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
          if (now - lastFrame_ > 0.014) refresh(now);
      }) {
    setLookAndFeel(&theme_);
    setOpaque(true);
    addAndMakeVisible(content_);
    content_.setSize(kWidth, kHeight);
    content_.addAndMakeVisible(flow_); // first, so that the modules cover it
    for (juce::Component* c : std::initializer_list<juce::Component*>{&header_, &oscA_, &oscB_, &noise_, &filter_, &lfo1_, &lfo2_, &env2_, &env1_, &target_, &random_, &delay_, &reverb_, &output_, &keyboard_})
        content_.addAndMakeVisible(c);
    content_.addAndMakeVisible(jacks_);
    layOut();

    processor_.setUiEnabled(true);
    processor_.glide().setAnimated(true);
    processor_.match().setWatched(true);
    refresh(0);

    setResizable(true, true);
    if (auto* limits = getConstrainer()) {
        limits->setFixedAspectRatio((double) kWidth / kHeight);
        limits->setSizeLimits(kWidth * 3 / 4, kHeight * 3 / 4, kWidth * 2, kHeight * 2);
    }
    const double scale = juce::jlimit(0.75, 2.0, (double) processor_.state().state.getProperty("uiScale", 1.0));
    setSize(juce::roundToInt(kWidth * scale), juce::roundToInt(kHeight * scale));
}

Editor::~Editor() {
    processor_.match().setWatched(false);
    processor_.glide().setAnimated(false);
    processor_.setUiEnabled(false);
    setLookAndFeel(nullptr);
}

void Editor::layOut() {
    constexpr int x = 24, w = kWidth - 48, gap = 12, right = 280, wide = 372;
    constexpr int y1 = 60, h1 = 214, y2 = y1 + h1 + 24, h2 = 172, y3 = y2 + h2 + 24, h3 = 172, yk = y3 + h3 + 16;
    header_.setBounds(0, 0, kWidth, 46);
    flow_.setBounds(0, 0, kWidth, kHeight);
    jacks_.setBounds(0, 0, kWidth, kHeight);
    const int xr = x + w - right;
    oscA_.setBounds(x, y1, wide, h1);
    oscB_.setBounds(x + wide + gap, y1, wide, h1);
    noise_.setBounds(x + 2 * (wide + gap), y1, w - 2 * (wide + gap) - gap - right, h1);
    filter_.setBounds(xr, y1, right, h1);
    lfo1_.setBounds(x, y2, 252, h2);
    lfo2_.setBounds(x + 252 + gap, y2, 252, h2);
    env2_.setBounds(x + 2 * (252 + gap), y2, w - 2 * (252 + gap) - gap - right, h2);
    env1_.setBounds(xr, y2, right, h2);
    target_.setBounds(x, y3, 252, h3);
    random_.setBounds(x + 252 + gap, y3, 156, h3);
    const int effect = (xr - random_.getRight() - 3 * gap) / 2;
    delay_.setBounds(random_.getRight() + gap, y3, effect, h3);
    reverb_.setBounds(delay_.getRight() + gap, y3, effect, h3);
    output_.setBounds(xr, y3, right, h3);
    keyboard_.setBounds(x, yk, w, kHeight - yk - 10);
    keyboard_.setKeyWidth((float) w / 52.0f);

    using F = FlowLayer;
    const auto f = [](int v) { return (float) v; };
    const float bus1 = f(y1 + h1) + 8.0f, bus2 = f(y2 + h2) + 11.0f, filterIn = f(xr) + 36.0f, down = f(xr + right) - 48.0f;
    const auto drop = [&](juce::Component& c, F::Wire wire) { const float at = f(c.getBounds().getCentreX()); flow_.setWire(wire, {{at, f(c.getBottom()) - 1}, {at, bus1}, {filterIn - 14, bus1}}); };
    drop(oscA_, F::fromA);
    drop(oscB_, F::fromB);
    drop(noise_, F::fromNoise);
    flow_.setWire(F::toFilter, {{filterIn - 14, bus1}, {filterIn, bus1}, {filterIn, f(filter_.getBottom())}});
    flow_.setWire(F::toAmp, {{down, f(filter_.getBottom())}, {down, f(env1_.getY())}});
    const float delayIn = f(delay_.getX()) + 40.0f;
    flow_.setWire(F::toDelay, {{down, f(env1_.getBottom())}, {down, bus2}, {delayIn, bus2}, {delayIn, f(delay_.getY())}});
    const float across = f(y3) + 62.0f;
    flow_.setWire(F::toReverb, {{f(delay_.getRight()), across}, {f(reverb_.getX()), across}});
    flow_.setWire(F::toOutput, {{f(reverb_.getRight()), across}, {f(output_.getX()), across}});

    const float side = 12.0f, start = f(y3) + 40.0f, top = f(y1) - 8.0f, low = f(y2) - 7.0f, under = f(y3 + h3) + 8.0f;
    const auto range = [](P first, P last) { std::vector<P> v; for (int i = (int) first; i <= (int) last; ++i) v.push_back((P) i); return v; };
    std::vector<F::Branch> branches;
    const float fromTarget = f(target_.getBounds().getCentreX()), fromRandom = f(random_.getBounds().getCentreX()), floor = f(target_.getBottom()) - 1;
    const float fromPreset = f(header_.preset.getBounds().getCentreX()), headerEdge = f(header_.getBottom()) - 1;
    using G = PatchGlide::Source;
    const auto along = [&](juce::Component& c, bool first, std::vector<P> ids) {
        const float bus = first ? top : low;
        const float at = f(c.getX()) + 60.0f, end = f(c.getY()) + 1;
        branches.push_back({{{fromRandom, floor}, {fromRandom, under}, {side, under}, {side, bus}, {at, bus}, {at, end}}, ids, G::random});
        if (first) branches.push_back({{{fromPreset, headerEdge}, {fromPreset, top}, {at, top}, {at, end}}, ids, G::preset});
        else branches.push_back({{{fromPreset, headerEdge}, {fromPreset, top}, {side, top}, {side, bus}, {at, bus}, {at, end}}, ids, G::preset});
        branches.push_back({{{f(x), start}, {side, start}, {side, bus}, {at, bus}, {at, end}}, std::move(ids), G::model});
    };
    const auto above = [&](juce::Component& c, std::vector<P> ids) { along(c, true, std::move(ids)); };
    const auto middle = [&](juce::Component& c, std::vector<P> ids) { along(c, false, std::move(ids)); };
    const auto below = [&](juce::Component& c, std::vector<P> ids) {
        const float at = f(c.getBounds().getCentreX());
        branches.push_back({{{fromRandom, floor}, {fromRandom, under}, {at, under}, {at, floor}}, ids, G::random});
        branches.push_back({{{fromPreset, headerEdge}, {fromPreset, top}, {side, top}, {side, under}, {at, under}, {at, floor}}, ids, G::preset});
        branches.push_back({{{fromTarget, floor}, {fromTarget, under}, {at, under}, {at, floor}}, std::move(ids), G::model});
    };
    above(oscA_, range(P::osc_a_table, P::osc_a_level));
    above(oscB_, range(P::osc_b_table, P::osc_b_level));
    above(noise_, range(P::noise_color, P::noise_level));
    above(filter_, range(P::filter_type, P::filter_keytrack));
    middle(lfo1_, range(P::lfo1_rate, P::lfo1_target));
    middle(lfo2_, range(P::lfo2_rate, P::lfo2_target));
    middle(env2_, range(P::env2_attack, P::env2_amount));
    middle(env1_, range(P::env1_attack, P::env1_release));
    below(delay_, range(P::delay_time, P::delay_mix));
    below(reverb_, range(P::reverb_decay, P::reverb_mix));
    flow_.setBranches(std::move(branches));
    for (const auto& p : kParams) for (auto s : {G::preset, G::random, G::model}) processor_.glide().setArrival(s, p.param, flow_.arrival(s, p.param));
}

void Editor::paint(juce::Graphics& g) { g.fillAll(colour::background); }

void Editor::resized() {
    // Hosts may ignore the fixed proportions; then the design is centred instead of cut.
    const float scale = std::min((float) getWidth() / kWidth, (float) getHeight() / kHeight);
    content_.setTransform(juce::AffineTransform::scale(scale).translated(0.5f * ((float) getWidth() - scale * kWidth), 0.5f * ((float) getHeight() - scale * kHeight)));
    processor_.state().state.setProperty("uiScale", scale, nullptr);
}

void Editor::refresh(double seconds) {
    lastFrame_ = seconds;
    if (processor_.ui().fetch()) {
        meters_ = processor_.ui().front();
        lastNews_ = seconds;
    } else if (seconds - lastNews_ > 0.25) { // the host stopped calling us
        meters_.playing = false;
        meters_.voices = 0;
        meters_.held = {};
        meters_.voicePeak = meters_.delayPeak = meters_.reverbPeak = meters_.outputPeak = 0;
        meters_.limiterGain = 1;
        meters_.scope.fill(0);
    }
    auto& glide = processor_.glide();
    glide.advance(seconds);
    processor_.match().update();
    for (const auto& p : kParams) frame_.values[(size_t) p.param] = processor_.value(p.param);
    frame_.meters = &meters_;
    frame_.live = meters_.playing ? &meters_ : nullptr;
    frame_.sampleRate = processor_.getSampleRate() > 0 ? processor_.getSampleRate() : 44100.0;

    const auto& neural = processor_.neuralFlow();
    for (auto* panel : {&oscA_, &oscB_, &noise_, &filter_, &lfo1_, &lfo2_, &env2_, &env1_, &delay_, &reverb_, &output_}) panel->update(frame_, neural, glide);
    random_.update(frame_);
    target_.update();
    flow_.update(frame_, neural, glide, seconds);
    keyboard_.update(meters_, true);
    header_.update(meters_, frame_.live != nullptr);

    // Knobs that something is modulating show where the engine has moved them.
    const auto targeted = [&](ModTarget t) {
        const auto on = [&](P target, P amount) { return (ModTarget) (int) frame_[target] == t && std::abs(frame_[amount]) > 1e-3f; };
        return on(P::env2_target, P::env2_amount) || on(P::lfo1_target, P::lfo1_amount) || on(P::lfo2_target, P::lfo2_amount);
    };
    const auto show = [&](Panel& panel, P id, bool active, float value) { panel.knob(id)->setLive(frame_.live != nullptr && active ? std::optional(ParamCodec::toNorm(id, value)) : std::nullopt); };
    const auto& v = meters_.voice;
    show(oscA_, P::osc_a_position, targeted(ModTarget::oscAPosition), 100 * v.positionA);
    show(oscA_, P::osc_a_warp_amt, targeted(ModTarget::oscAWarp), 100 * v.warpA);
    show(oscB_, P::osc_b_position, targeted(ModTarget::oscBPosition), 100 * v.positionB);
    show(filter_, P::filter_cutoff, targeted(ModTarget::cutoff) || frame_[P::filter_keytrack] > 0, v.cutoff);
}

// ─── Header ──────────────────────────────────────────────────────────────────
Editor::Header::Header(Editor& e) : editor(e) {
    setOpaque(true);
    previous.setTitle("Previous preset");
    next.setTitle("Next preset");
    preset.setComponentID("preset");
    preset.setTooltip("Choose a preset");
    save.setTooltip("Save the knobs as your own preset");
    previous.onClick = [this] { editor.processor_.presets().step(-1); };
    next.onClick = [this] { editor.processor_.presets().step(1); };
    preset.onClick = [this] { showMenu(); };
    save.onClick = [this] { askForName(); };
    for (auto* b : {&previous, &preset, &next, &save}) { b->setWantsKeyboardFocus(false); addAndMakeVisible(b); }
}

void Editor::Header::resized() {
    previous.setBounds(430, 11, 28, 26);
    preset.setBounds(464, 11, 260, 26);
    next.setBounds(730, 11, 28, 26);
    save.setBounds(770, 11, 56, 26);
}

void Editor::Header::update(const UiState& s, bool) {
    auto& presets = editor.processor_.presets();
    const auto name = presets.currentName() + (presets.modified() && !editor.processor_.glide().busy() ? " *" : "");
    if (name != shown) { shown = name; preset.setButtonText(name); }
    if (voices != s.voices) { voices = s.voices; repaint(getWidth() - 180, 0, 180, getHeight()); }
}

void Editor::Header::paint(juce::Graphics& g) {
    g.fillAll(colour::background);
    g.setColour(colour::text);
    g.setFont(font(19.0f, true));
    g.drawText("SynthV4", 24, 0, 160, getHeight() + 2, juce::Justification::centredLeft, false);
    g.setFont(font(11.5f));
    const auto key = [&](int x, juce::Colour c, const char* label) {
        g.setColour(c);
        g.fillRect(x, 23, 16, 2);
        g.setColour(colour::dim);
        g.drawText(label, x + 22, 0, 100, getHeight() + 2, juce::Justification::centredLeft, false);
    };
    key(860, colour::signal, "Audio");
    key(930, colour::neural, "Knob values");
    g.setColour(voices > 0 ? colour::text : colour::dim);
    g.drawText(juce::String(voices) + " / 16 voices", getWidth() - 174, 0, 150, getHeight() + 2, juce::Justification::centredRight, false);
}

void Editor::Header::showMenu() {
    auto& presets = editor.processor_.presets();
    presets.rescan();
    juce::PopupMenu menu;
    menu.addItem("Init", true, presets.current() < 0 && presets.currentName() == "Init", [this] { editor.processor_.presets().loadInit(); });
    menu.addSeparator();
    juce::StringArray categories;
    for (const auto& e : presets.entries()) categories.addIfNotAlreadyThere(e.category);
    for (const auto& category : categories) {
        juce::PopupMenu sub;
        bool here = false;
        for (int i = 0; i < (int) presets.entries().size(); ++i) {
            const auto& e = presets.entries()[(size_t) i];
            if (e.category != category) continue;
            here |= i == presets.current();
            sub.addItem(e.name, true, i == presets.current(), [this, i] { editor.processor_.presets().load(i); });
        }
        menu.addSubMenu(category, sub, true, nullptr, here);
    }
    menu.setLookAndFeel(&editor.theme_);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(preset).withMinimumWidth(preset.getWidth()));
}

void Editor::Header::askForName() {
    editor.dialog_ = std::make_unique<juce::AlertWindow>("Save preset", "Name", juce::MessageBoxIconType::NoIcon, &editor);
    auto& d = *editor.dialog_;
    d.setLookAndFeel(&editor.theme_);
    const auto& presets = editor.processor_.presets();
    const bool own = presets.current() >= 0 && presets.entries()[(size_t) presets.current()].factory < 0;
    d.addTextEditor("name", own ? presets.currentName() : juce::String());
    d.addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    d.addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    d.enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Editor>(&editor)](int result) {
        if (safe == nullptr || safe->dialog_ == nullptr) return;
        const auto name = safe->dialog_->getTextEditorContents("name");
        safe->dialog_->setLookAndFeel(nullptr);
        safe->dialog_ = nullptr;
        if (result != 1) return;
        if (const auto saved = safe->processor_.presets().save(name); saved.failed())
            juce::AlertWindow::showAsync(juce::MessageBoxOptions().withTitle("Preset not saved").withMessage(saved.getErrorMessage()).withButton("OK").withAssociatedComponent(safe), nullptr);
    }));
}

} // namespace ssv4::gui
