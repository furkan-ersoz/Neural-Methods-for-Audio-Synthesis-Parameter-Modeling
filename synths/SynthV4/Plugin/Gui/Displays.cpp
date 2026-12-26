#include "Displays.h"
#include <complex>

namespace ssv4::gui {

namespace {
constexpr float kLowHz = 20.0f, kHighHz = 20000.0f;
float toDb(float x) { return 20.0f * std::log10(std::max(x, 1e-5f)); }
float hzAt(float t) { return kLowHz * std::pow(kHighHz / kLowHz, t); }

ParamId plus(ParamId id, int offset) { return (ParamId) ((int) id + offset); }

// Meters fall smoothly instead of flickering.
bool glide(float& shown, float goal) {
    const float next = goal > shown ? goal : shown + 0.12f * (goal - shown);
    const bool moved = std::abs(next - shown) > 0.004f;
    if (moved) shown = next;
    return moved;
}
}

void Display::paint(juce::Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(colour::screen);
    g.fillRoundedRectangle(r, 3.0f);
    g.reduceClipRegion(getLocalBounds().reduced(1));
    draw(g, r.reduced(6.0f, 5.0f));
}

void Display::line(juce::Graphics& g, const juce::Path& p, juce::Rectangle<float> area, bool fill) const {
    if (fill) {
        juce::Path shape(p);
        shape.lineTo(shape.getCurrentPosition().x, area.getBottom());
        shape.lineTo(p.getBounds().getX(), area.getBottom());
        shape.closeSubPath();
        g.setColour(accent.withAlpha(active ? 0.12f : 0.04f));
        g.fillPath(shape);
    }
    g.setColour(accent.withAlpha(active ? 1.0f : 0.35f));
    g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ─── Oscillator ──────────────────────────────────────────────────────────────
WaveDisplay::WaveDisplay(juce::Colour c, bool isB) : Display(c), isB_(isB), a_(std::make_unique<Oscillator>()), b_(std::make_unique<Oscillator>()), work_(std::make_unique<CycleWorkspace>()) {
    a_->prepare(44100, WavetableBank::shared());
    b_->prepare(44100, WavetableBank::shared());
    key_.fill(-1);
}

void WaveDisplay::update(const Frame& f) {
    using P = ParamId;
    const bool onA = f[P::osc_a_level] > info(P::osc_a_level).min, fm = onA && (WarpA) (int) f[P::osc_a_warp_type] == WarpA::fm;
    const bool onB = f[P::osc_b_level] > info(P::osc_b_level).min || fm;
    setActive(isB_ ? onB : onA);
    // The engine hands over the periods it plays. FM only exists in the running sound, so that one is calculated here
    // from the live values, by the same oscillator code. The same goes for a preview when no note sounds.
    if (f.live != nullptr && active && (isB_ || !fm)) {
        key_.fill(-1);
        if (changed(wave_, isB_ ? f.live->waveB : f.live->waveA)) repaint();
        return;
    }
    const auto* v = f.live != nullptr ? &f.live->voice : nullptr;
    const float positionA = v ? v->positionA : f[P::osc_a_position] / 100, warpA = v ? v->warpA : f[P::osc_a_warp_amt] / 100, positionB = v ? v->positionB : f[P::osc_b_position] / 100;
    if (!changed(key_, {f[P::osc_a_table], positionA, f[P::osc_a_warp_type], warpA, f[P::osc_b_table], positionB, f[P::osc_b_warp_type], f[P::osc_b_warp_amt], f[P::osc_b_coarse] - f[P::osc_a_coarse]})) return;
    constexpr float hz = 130.8128f;
    calculate({(Table) (int) f[P::osc_a_table], positionA, (WarpA) (int) f[P::osc_a_warp_type], warpA, hz, 0},
              {(Table) (int) f[P::osc_b_table], positionB, (WarpA) (int) f[P::osc_b_warp_type], f[P::osc_b_warp_amt] / 100, hz * std::exp2((f[P::osc_b_coarse] - f[P::osc_a_coarse]) / 12), 0});
    repaint();
}

void WaveDisplay::calculate(const OscSettings& a, const OscSettings& b) {
    const bool fm = a.warp == WarpA::fm;
    b_->start();
    b_->control(b, *work_, fm);
    if (isB_) { b_->copyCycle(wave_.data(), UiState::kCycle); return; }
    a_->start();
    a_->control(a, *work_, false, fm ? b_.get() : nullptr);
    a_->copyCycle(wave_.data(), UiState::kCycle);
    if (!fm) return;
    const int total = (int) (kOversampling * 44100 / a.frequency); // one period
    std::array<float, 1024> out{}, right{};
    std::array<float, kControlTick> mod;
    for (int i = 0; i < total; i += kControlTick) {
        b_->control(b, *work_, true);
        b_->renderModulator(mod.data(), kControlTick);
        a_->control(a, *work_, false, b_.get());
        a_->render(&out[(size_t) i], &right[(size_t) i], kControlTick, mod.data());
        b_->skip(kControlTick);
    }
    for (size_t i = 0; i < wave_.size(); ++i) wave_[i] = out[i * (size_t) total / wave_.size()];
}

void WaveDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(colour::edge);
    g.drawHorizontalLine((int) r.getCentreY(), r.getX(), r.getRight());
    float top = 0.05f;
    for (float v : wave_) top = std::max(top, std::abs(v));
    juce::Path p;
    for (size_t i = 0; i <= wave_.size(); ++i) {
        const float x = r.getX() + r.getWidth() * (float) i / (float) wave_.size(), y = r.getCentreY() - 0.48f * r.getHeight() * wave_[i % wave_.size()] / top;
        i == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
    }
    line(g, p, r, false);
}

// ─── Noise ───────────────────────────────────────────────────────────────────
void NoiseDisplay::update(const Frame& f) {
    setActive(f[ParamId::noise_level] > -60);
    const bool moved = glide(level_, f.live != nullptr && f[ParamId::noise_level] > -60 ? f.live->voice.env1 : 0.0f);
    const bool newRate = changed(rate_, f.sampleRate);
    if (newRate) { // takes milliseconds
        if (colors_ == nullptr) colors_ = std::make_unique<NoiseColors>();
        colors_->prepare(f.sampleRate);
    }
    if (!changed(color_, f[ParamId::noise_color]) && !newRate) { if (moved) repaint(); return; }
    const auto c = colors_->at(color_ / 100);
    const double rate = f.sampleRate * kOversampling;
    for (size_t i = 0; i < db_.size(); ++i) { // response of the same two one-pole filters the noise runs through
        const std::complex<double> z = std::polar(1.0, -juce::MathConstants<double>::twoPi * hzAt((float) i / (float) (db_.size() - 1)) / rate);
        const auto low = (double) c.lowPass / (1.0 - (1.0 - c.lowPass) * z);
        const auto high = 1.0 - (double) c.highPass / (1.0 - (1.0 - c.highPass) * z);
        db_[i] = toDb((float) std::abs(low * high));
    }
    repaint();
}

void NoiseDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    const float top = *std::max_element(db_.begin(), db_.end());
    juce::Random random(4);
    for (int x = 0; x < (int) r.getWidth(); x += 3) {
        const float at = (float) x / r.getWidth() * (float) (db_.size() - 1);
        const float level = juce::jmap(juce::jlimit(-42.0f, 0.0f, db_[(size_t) at] - top), -42.0f, 0.0f, 0.04f, 0.92f) * (0.78f + 0.22f * random.nextFloat());
        g.setColour(accent.withAlpha(active ? 0.45f + 0.55f * level_ : 0.22f));
        g.fillRect(r.getX() + (float) x, r.getBottom() - level * r.getHeight(), 1.6f, level * r.getHeight());
    }
}

// ─── Filter ──────────────────────────────────────────────────────────────────
bool FilterDisplay::Key::operator==(const Key& o) const {
    const auto same = [](const FilterSettings& a, const FilterSettings& b) { return a.type == b.type && juce::exactlyEqual(a.cutoff, b.cutoff) && juce::exactlyEqual(a.resonance, b.resonance); };
    return same(live, o.live) && same(still, o.still) && juce::exactlyEqual(rate, o.rate) && playing == o.playing;
}

void FilterDisplay::update(const Frame& f) {
    using P = ParamId;
    Key k;
    k.still = {(FilterType) (int) f[P::filter_type], f[P::filter_cutoff], f[P::filter_resonance] / 100, f[P::filter_drive]};
    k.live = k.still;
    k.rate = f.sampleRate * kOversampling;
    k.playing = f.live != nullptr;
    if (f.live != nullptr) { k.live.cutoff = f.live->voice.cutoff; k.live.resonance = f.live->voice.resonance; }
    if (changed(key_, k)) repaint();
}

void FilterDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(colour::edge);
    for (float hz : {100.0f, 1000.0f, 10000.0f}) g.drawVerticalLine((int) (r.getX() + r.getWidth() * std::log(hz / kLowHz) / std::log(kHighHz / kLowHz)), r.getY(), r.getBottom());
    const auto curve = [&](const FilterSettings& s) {
        juce::Path p;
        for (int x = 0; x <= (int) r.getWidth(); ++x) {
            const float db = toDb(Filter::magnitude(s, hzAt((float) x / r.getWidth()), (float) key_.rate));
            const float y = juce::jmap(juce::jlimit(-48.0f, 24.0f, db), -48.0f, 24.0f, r.getBottom(), r.getY());
            x == 0 ? p.startNewSubPath(r.getX(), y) : p.lineTo(r.getX() + (float) x, y);
        }
        return p;
    };
    if (key_.playing && std::abs(std::log2(key_.live.cutoff / key_.still.cutoff)) > 0.02f) {
        g.setColour(accent.withAlpha(0.3f));
        g.strokePath(curve(key_.still), juce::PathStrokeType(1.0f));
    }
    line(g, curve(key_.live), r, true);
}

// ─── Envelopes ───────────────────────────────────────────────────────────────
EnvDisplay::EnvDisplay(juce::Colour c, int number) : Display(c), first_(number == 1 ? ParamId::env1_attack : ParamId::env2_attack), number_(number) {}

void EnvDisplay::update(const Frame& f) {
    if (number_ == 2) setActive((ModTarget) (int) f[ParamId::env2_target] != ModTarget::off && std::abs(f[ParamId::env2_amount]) > 1e-3f);
    std::array<float, 4> norm;
    for (int i = 0; i < 4; ++i) norm[(size_t) i] = f.norm(plus(first_, i));
    bool dirty = changed(norm_, norm);
    dirty |= changed(sustain_, f[plus(first_, 2)] / 100);
    const auto* v = f.live != nullptr ? &f.live->voice : nullptr;
    dirty |= changed(value_, v == nullptr ? 0.0f : number_ == 1 ? v->env1 : v->env2);
    dirty |= changed(stage_, v == nullptr ? Envelope::Stage::idle : number_ == 1 ? v->env1Stage : v->env2Stage);
    if (dirty) repaint();
}

void EnvDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    // Each stage is as wide as its knob is far; inside a stage the curve is the engine's own.
    const float unit = r.getWidth() / 3.6f, attack = std::max(2.0f, norm_[0] * unit), decay = std::max(3.0f, norm_[1] * unit), release = std::max(3.0f, norm_[3] * unit);
    const float x0 = r.getX(), x1 = x0 + attack, x2 = x1 + decay, x3 = r.getRight() - release, bottom = r.getBottom();
    const auto y = [&](float level) { return bottom - level * (r.getHeight() - 2.0f); };
    const float goal = 1.3f, rise = std::log(1.0f - 1.0f / goal), fall = -std::log(1000.0f);
    juce::Path p;
    p.startNewSubPath(x0, bottom);
    for (int i = 1; i <= 24; ++i) p.lineTo(x0 + attack * (float) i / 24, y(goal * (1 - std::exp(rise * (float) i / 24))));
    for (int i = 1; i <= 32; ++i) p.lineTo(x1 + decay * (float) i / 32, y(sustain_ + (1 - sustain_) * std::exp(fall * (float) i / 32)));
    p.lineTo(x3, y(sustain_));
    for (int i = 1; i <= 32; ++i) p.lineTo(x3 + release * (float) i / 32, y(sustain_ * std::exp(fall * (float) i / 32)));
    line(g, p, r, true);

    if (stage_ == Envelope::Stage::idle || !active) return;
    float x = x2;
    const auto falling = [&](float level) { return juce::jlimit(0.0f, 1.0f, std::log(std::max(level, 1e-4f)) / fall); };
    if (stage_ == Envelope::Stage::attack) x = x0 + attack * juce::jlimit(0.0f, 1.0f, std::log(1 - std::min(value_, 1.0f) / goal) / rise);
    else if (stage_ == Envelope::Stage::decay) x = x1 + decay * (sustain_ < 0.999f ? falling((value_ - sustain_) / (1 - sustain_)) : 1.0f);
    else x = x3 + release * falling(sustain_ > 0.001f ? value_ / sustain_ : value_);
    g.setColour(juce::Colours::white);
    g.fillEllipse(juce::Rectangle<float>(6, 6).withCentre({x, y(juce::jlimit(0.0f, 1.0f, value_))}));
}

// ─── LFO ─────────────────────────────────────────────────────────────────────
LfoDisplay::LfoDisplay(juce::Colour c, int number) : Display(c), number_(number) {}

void LfoDisplay::update(const Frame& f) {
    const auto base = number_ == 1 ? ParamId::lfo1_rate : ParamId::lfo2_rate; // rate, shape, amount, target
    setActive((ModTarget) (int) f[plus(base, 3)] != ModTarget::off && f[plus(base, 2)] > 1e-3f);
    const auto* v = f.live != nullptr ? &f.live->voice : nullptr;
    bool dirty = changed(shape_, (LfoShape) (int) f[number_ == 1 ? ParamId::lfo1_shape : ParamId::lfo2_shape]);
    dirty |= changed(phase_, v == nullptr ? -1.0f : number_ == 1 ? v->lfo1Phase : v->lfo2Phase);
    dirty |= changed(value_, v == nullptr ? 0.0f : number_ == 1 ? v->lfo1 : v->lfo2);
    if (dirty) repaint();
}

void LfoDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(colour::edge);
    g.drawHorizontalLine((int) r.getCentreY(), r.getX(), r.getRight());
    const auto y = [&](float v) { return r.getCentreY() - 0.46f * r.getHeight() * v; };
    const bool steps = shape_ == LfoShape::sampleHold;
    juce::Path p;
    for (int i = 0; i <= 256; ++i) {
        const float t = (float) i / 256, at = steps ? 0.0f : std::min(t, 0.9999f);
        const float v = Lfo::shapeAt(shape_, at, (std::uint32_t) number_, steps ? (std::uint32_t) std::min(7, i / 32) : 0u);
        i == 0 ? p.startNewSubPath(r.getX(), y(v)) : p.lineTo(r.getX() + t * r.getWidth(), y(v));
    }
    line(g, p, r, false);
    if (phase_ < 0 || !active) return;
    g.setColour(juce::Colours::white);
    g.fillEllipse(juce::Rectangle<float>(6, 6).withCentre({steps ? r.getRight() - 3 : r.getX() + phase_ * r.getWidth(), y(value_)}));
}

// ─── Delay and reverb ────────────────────────────────────────────────────────
void DelayDisplay::update(const Frame& f) {
    const bool moved = glide(glow_, std::min(1.0f, 3.0f * f.meters->delayPeak));
    if (changed(key_, {f[ParamId::delay_time], f[ParamId::delay_feedback], f[ParamId::delay_mix]}) || moved) repaint();
}

void DelayDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    const float seconds = 4.0f, mix = key_[2] / 100, wet = std::min(1.0f, 2 * mix), dry = std::min(1.0f, 2 - 2 * mix);
    g.setColour(colour::faint);
    g.setFont(font(9.5f));
    g.drawText("4 s", r, juce::Justification::topRight, false);
    const auto bar = [&](float time, float level, juce::Colour c) {
        g.setColour(c);
        g.fillRect(r.getX() + (r.getWidth() - 2.5f) * time / seconds, r.getBottom() - level * r.getHeight(), 2.5f, level * r.getHeight());
    };
    bar(0, dry, colour::dim);
    float level = wet;
    for (float t = key_[0] / 1000; t < seconds && level > 0.01f; t += key_[0] / 1000, level *= key_[1] / 100) bar(t, level, accent.withAlpha(0.55f + 0.45f * glow_));
}

void ReverbDisplay::update(const Frame& f) {
    const bool moved = glide(glow_, std::min(1.0f, 4.0f * f.meters->reverbPeak));
    if (changed(key_, {f[ParamId::reverb_decay], f[ParamId::reverb_tone], f[ParamId::reverb_mix]}) || moved) repaint();
}

void ReverbDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    // 60 dB of decay over 10 s; a square-root time axis keeps short rooms readable. Darker tones draw finer grain.
    g.setColour(colour::faint);
    g.setFont(font(9.5f));
    g.drawText("10 s", r, juce::Justification::topRight, false);
    const float wet = std::min(1.0f, key_[2] / 50), tone = ParamCodec::toNorm(ParamId::reverb_tone, key_[1]);
    juce::Random random(9);
    juce::Path edge;
    for (int x = 0; x <= (int) r.getWidth(); x += 2) {
        const float t = 10.0f * juce::square((float) x / r.getWidth()), level = std::max(0.0f, 1.0f - t / key_[0]);
        const float height = level * r.getHeight() * (0.25f + 0.75f * wet);
        g.setColour(accent.withAlpha((wet > 0 ? 0.25f : 0.12f) + 0.45f * glow_));
        if (level > 0) g.fillRect(r.getX() + (float) x, r.getBottom() - height * (1.0f - (0.15f + 0.45f * tone) * random.nextFloat()), 1.2f, height);
        x == 0 ? edge.startNewSubPath(r.getX(), r.getBottom() - height) : edge.lineTo(r.getX() + (float) x, r.getBottom() - height);
    }
    g.setColour(accent.withAlpha(wet > 0 ? 1.0f : 0.45f));
    g.strokePath(edge, juce::PathStrokeType(1.4f));
}

// ─── Output ──────────────────────────────────────────────────────────────────
void OutputDisplay::update(const Frame& f) {
    const auto& s = f.meters->scope;
    // Start on a rising zero crossing so that the wave stands still.
    const size_t shown = 900;
    size_t start = s.size() - shown;
    for (size_t i = s.size() - shown; i > 1; --i) if (s[i - 1] < 0 && s[i] >= 0) { start = i; break; }
    std::vector<float> scope(s.begin() + (long) start, s.begin() + (long) (start + shown));
    bool dirty = changed(scope_, scope);
    const float level = std::max(-90.0f, toDb(f.meters->outputPeak));
    const float next = level > level_ ? level : std::max(level, level_ - 1.2f);
    dirty |= changed(level_, next);
    if (level_ >= hold_) { hold_ = level_; holdFrames_ = 60; }
    else if (--holdFrames_ < 0) { hold_ = std::max(level_, hold_ - 1.5f); dirty = true; }
    const float limiting = toDb(f.meters->limiterGain), easing = reduction_ > -0.05f ? 0.0f : reduction_ * 0.94f;
    dirty |= changed(reduction_, std::min(limiting, easing));
    if (dirty) repaint();
}

void OutputDisplay::draw(juce::Graphics& g, juce::Rectangle<float> r) {
    auto meter = r.removeFromRight(8);
    r.removeFromRight(8);
    const auto y = [&](float db) { return juce::jmap(juce::jlimit(-60.0f, 0.0f, db), -60.0f, 0.0f, meter.getBottom(), meter.getY()); };
    g.setColour(colour::track);
    g.fillRect(meter);
    g.setColour(accent);
    g.fillRect(meter.withTop(y(level_)));
    g.setColour(colour::text);
    if (hold_ > -59) g.fillRect(meter.getX(), y(hold_), meter.getWidth(), 1.5f);

    g.setColour(colour::edge);
    g.drawHorizontalLine((int) r.getCentreY(), r.getX(), r.getRight());
    juce::Path p;
    for (size_t i = 0; i < scope_.size(); ++i) {
        const float x = r.getX() + r.getWidth() * (float) i / (float) (scope_.size() - 1), v = juce::jlimit(-1.0f, 1.0f, 1.6f * scope_[i]);
        i == 0 ? p.startNewSubPath(x, r.getCentreY() - 0.5f * r.getHeight() * v) : p.lineTo(x, r.getCentreY() - 0.5f * r.getHeight() * v);
    }
    g.setColour(accent);
    g.strokePath(p, juce::PathStrokeType(1.3f));
    if (reduction_ < -0.1f) {
        g.setColour(colour::text);
        g.setFont(font(10.0f));
        g.drawText("Limiter " + juce::String(reduction_, 1) + " dB", r, juce::Justification::topLeft, false);
    }
}

} // namespace ssv4::gui
