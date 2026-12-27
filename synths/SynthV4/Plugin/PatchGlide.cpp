#include "PatchGlide.h"

namespace ssv4 {

PatchGlide::PatchGlide(juce::AudioProcessorValueTreeState& state) {
    for (size_t i = 0; i < parameters_.size(); ++i) parameters_[i] = state.getParameter(kParams[i].id);
    start_.fill(-1);
}

int PatchGlide::depart(Source source) {
    ++departures_;
    if (cancelled_.exchange(false)) stop();
    source_ = source;
    departedAt_ = -1;
    next_.reset();
    waiting_ = true;
    if (!moving_) start_.fill(-1); // a glide under way goes on until the next patch is known
    return ++ticket_;
}

bool PatchGlide::go(int ticket, const Patch& patch) {
    if (cancelled_.exchange(false)) stop();
    if (ticket != ticket_ || !waiting_) return false;
    waiting_ = false;
    next_ = patch;
    if (animated_) startTimer(300);
    else finish();
    return true;
}

void PatchGlide::abandon(int ticket) {
    if (ticket == ticket_) waiting_ = false;
}

void PatchGlide::begin(const Patch& patch) {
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
        start_[i] = std::max(now_, departedAt_ + arrival_[(size_t) source_][i]);
    }
    moving_ = true;
}

void PatchGlide::set(size_t i, float norm) {
    auto& p = parameter(i);
    if (std::abs(norm - p.getValue()) > 1e-7f) p.setValueNotifyingHost(norm);
    moves_[i].last = p.getValue();
}

void PatchGlide::advance(double seconds) {
    now_ = seconds;
    if (cancelled_.exchange(false)) stop();
    if (!busy()) return;
    if (departedAt_ < 0) departedAt_ = seconds;
    if (next_) {
        begin(*next_);
        next_.reset();
    }
    if (!moving_) return;
    startTimer(300);

    bool more = false;
    for (size_t i = 0; i < moves_.size(); ++i) {
        auto& m = moves_[i];
        if (!m.active) continue;
        const auto t = (float) ((seconds - start_[i]) / kGlide);
        if (std::abs(parameter(i).getValue() - m.last) > 1e-5f) { m.active = false; continue; } // the host moved it
        if (start_[i] >= 0 && t < 0) { more = true; continue; }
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
    if (more) return;
    for (size_t i = 0; i < moves_.size(); ++i) if (std::exchange(moves_[i].gesture, false)) parameter(i).endChangeGesture();
    moving_ = false;
    stopTimer();
}

void PatchGlide::finish() {
    advance(now_);
    for (size_t i = 0; i < start_.size(); ++i) if (moves_[i].active) start_[i] = now_ - 2 * kGlide;
    if (moving_) advance(now_);
}

void PatchGlide::stop() {
    for (size_t i = 0; i < moves_.size(); ++i) if (moves_[i].gesture) parameter(i).endChangeGesture();
    moves_.fill({});
    start_.fill(-1);
    ++ticket_; // a patch still on its way is not wanted any more
    next_.reset();
    waiting_ = moving_ = false;
    departedAt_ = -1;
    stopTimer();
}

void PatchGlide::cancel() {
    ++departures_;
    if (juce::MessageManager::existsAndIsCurrentThread()) stop();
    else cancelled_ = true;
}

void PatchGlide::release(ParamId id) {
    if (!isPatch(id)) return;
    auto& m = moves_[(size_t) id];
    m.active = false;
    if (std::exchange(m.gesture, false)) parameter((size_t) id).endChangeGesture();
}

void PatchGlide::setAnimated(bool on) {
    animated_ = on;
    if (!on) finish();
}

float PatchGlide::arriving(ParamId id) const {
    if (!isPatch(id) || start_[(size_t) id] < 0) return 0;
    const double t = now_ - start_[(size_t) id];
    return t < 0 ? 0.0f : (float) juce::jlimit(0.0, 1.0, 1 - (t - kGlide) / kFade);
}

float PatchGlide::signal(Source source, ParamId id) const {
    if (!isPatch(id) || source != source_) return 0;
    if (waiting_ || next_ || (start_[(size_t) id] >= 0 && now_ < start_[(size_t) id])) return 1;
    return arriving(id);
}

void PatchGlide::writeTargets(juce::ValueTree& tree) const {
    if (cancelled_ || !juce::MessageManager::existsAndIsCurrentThread()) return;
    const auto write = [&](size_t i, float value) { if (auto child = tree.getChildWithProperty("id", kParams[i].id); child.isValid()) child.setProperty("value", value, nullptr); };
    for (size_t i = 0; i < moves_.size(); ++i) {
        if (next_) write(i, (*next_)[i]);
        else if (moves_[i].active && std::abs(parameter(i).getValue() - moves_[i].last) < 1e-5f) write(i, parameter(i).convertFrom0to1(moves_[i].to));
    }
}

} // namespace ssv4
