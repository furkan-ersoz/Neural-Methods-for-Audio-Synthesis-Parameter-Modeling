#include "RandomPatch.h"

namespace ssv4 {

RandomPatch::RandomPatch(juce::AudioProcessorValueTreeState& state, PresetManager& presets)
    : state_(state), presets_(presets), rng_((std::uint64_t) juce::Random::getSystemRandom().nextInt64()) {
    for (size_t i = 0; i < parameters_.size(); ++i) parameters_[i] = state_.getParameter(kParams[i].id);
    start_.fill(-1);
    presets_.beforeChange = [this] { cancel(); };
}

RandomPatch::~RandomPatch() {
    stopTimer();
    pool_.removeAllJobs(true, 10000);
}

Character RandomPatch::character() const {
    const auto id = state_.state.getProperty("randomCharacter").toString();
    for (int i = 0; i < kNumCharacters; ++i) if (id == kCharacters[i].id) return (Character) i;
    return Character::random;
}

void RandomPatch::setCharacter(Character c) { state_.state.setProperty("randomCharacter", kCharacters[(int) c].id, nullptr); }

void RandomPatch::roll() {
    if (cancelled_.exchange(false)) stop();
    pool_.removeAllJobs(false, 0); // presses that have not been started yet
    drawing_ = true;
    drawn_ = character();
    pressedAt_ = -1;
    if (!moving_) start_.fill(-1);
    pool_.addJob([this, job = ++job_, c = drawn_] {
        const juce::ScopedNoDenormals noDenormals;
        const auto patch = randomiser_.make(c, rng_);
        const juce::ScopedLock lock(lock_);
        result_ = {job, patch};
    });
    startTimer(300);
}

void RandomPatch::begin(const Patch& patch) {
    for (size_t i = 0; i < moves_.size(); ++i) {
        auto& m = moves_[i];
        auto& p = parameter(i);
        const bool choice = kParams[i].curve == Curve::choice;
        const bool had = m.gesture;
        m.from = m.last = p.getValue();
        m.to = p.convertTo0to1(patch[i]);
        m.active = std::abs(m.to - m.from) > 1e-6f;
        m.gesture = m.active && !choice;
        if (m.gesture && !had) p.beginChangeGesture();
        if (!m.gesture && had) p.endChangeGesture();
        start_[i] = std::max(now_, pressedAt_ + arrival_[i]);
    }
    presets_.announce(juce::String("Random: ") + kCharacters[(int) drawn_].name, patch);
    drawing_ = false;
    moving_ = true;
}

void RandomPatch::set(size_t i, float norm) {
    auto& p = parameter(i);
    if (std::abs(norm - p.getValue()) > 1e-7f) p.setValueNotifyingHost(norm);
    moves_[i].last = p.getValue();
}

void RandomPatch::advance(double seconds) {
    now_ = seconds;
    if (cancelled_.exchange(false)) stop();
    if (!busy()) return;
    startTimer(300);
    if (pressedAt_ < 0) pressedAt_ = seconds;
    if (drawing_) {
        const juce::ScopedTryLock lock(lock_);
        if (lock.isLocked() && result_.first == job_) begin(result_.second);
    }

    bool more = false;
    for (size_t i = 0; i < moves_.size(); ++i) {
        auto& m = moves_[i];
        if (!m.active) continue;
        const auto t = (float) ((seconds - start_[i]) / kGlide);
        if (std::abs(parameter(i).getValue() - m.last) > 1e-5f) { m.active = false; continue; } // the host moved it
        if (t < 0) { more = true; continue; }
        if (kParams[i].curve == Curve::choice) {
            parameter(i).beginChangeGesture();
            set(i, m.to);
            parameter(i).endChangeGesture();
            m.active = false;
        } else {
            set(i, t >= 1 ? m.to : m.from + (m.to - m.from) * t * t * (3 - 2 * t));
            m.active = t < 1;
            more |= m.active;
        }
    }
    if (moving_ && !more) {
        for (size_t i = 0; i < moves_.size(); ++i) if (std::exchange(moves_[i].gesture, false)) parameter(i).endChangeGesture();
        moving_ = false;
    }
    if (!busy()) stopTimer();
}

void RandomPatch::finish() {
    if (!busy()) { stopTimer(); return; }
    advance(now_);
    for (size_t i = 0; i < start_.size(); ++i) if (moves_[i].active) start_[i] = now_ - kGlide;
    if (moving_) advance(now_);
}

void RandomPatch::stop() {
    for (size_t i = 0; i < moves_.size(); ++i) if (moves_[i].gesture) parameter(i).endChangeGesture();
    moves_.fill({});
    start_.fill(-1);
    ++job_; // a patch still being drawn is not wanted any more
    drawing_ = moving_ = false;
    pressedAt_ = -1;
    stopTimer();
}

void RandomPatch::cancel() {
    if (juce::MessageManager::existsAndIsCurrentThread()) stop();
    else cancelled_ = true;
}

void RandomPatch::release(ParamId id) {
    if (!isPatch(id)) return;
    auto& m = moves_[(size_t) id];
    m.active = false;
    if (std::exchange(m.gesture, false)) parameter((size_t) id).endChangeGesture();
}

float RandomPatch::arriving(ParamId id) const {
    if (!isPatch(id) || start_[(size_t) id] < 0) return 0;
    const double t = now_ - start_[(size_t) id];
    return t < 0 ? 0.0f : (float) juce::jlimit(0.0, 1.0, 1 - (t - kGlide) / kFade);
}

float RandomPatch::signal(ParamId id) const {
    if (!isPatch(id)) return 0;
    if (drawing_ || (start_[(size_t) id] >= 0 && now_ < start_[(size_t) id])) return 1;
    return arriving(id);
}

void RandomPatch::writeTargets(juce::ValueTree& tree) const {
    if (cancelled_ || !juce::MessageManager::existsAndIsCurrentThread()) return;
    for (size_t i = 0; i < moves_.size(); ++i)
        if (moves_[i].active)
            if (auto child = tree.getChildWithProperty("id", kParams[i].id); child.isValid()) child.setProperty("value", parameter(i).convertFrom0to1(moves_[i].to), nullptr);
}

} // namespace ssv4
