#include "VoiceManager.h"
#include <algorithm>

namespace ssv4 {

void VoiceManager::prepare(double sampleRate) {
    for (auto& s : slots_) s.voice.prepare(sampleRate);
    reset();
}

void VoiceManager::reset(std::uint32_t noteSeed) noexcept {
    for (auto& s : slots_) {
        s.voice.reset();
        s.keyDown = s.pedalled = false;
        s.offset = 0;
    }
    counter_ = noteSeed;
    pedal_ = false;
}

// Released notes go first, quietest first; then notes held only by the pedal; then keys, oldest first.
VoiceManager::Slot* VoiceManager::chooseVictim() noexcept {
    Slot* best = nullptr;
    const auto rank = [](const Slot& s) { return s.voice.released() ? 0 : s.keyDown ? 2 : 1; };
    for (auto& s : slots_) {
        if (!s.counts()) continue;
        if (best == nullptr || rank(s) < rank(*best)) { best = &s; continue; }
        if (rank(s) > rank(*best)) continue;
        const bool better = rank(s) == 0 ? s.voice.loudness() < best->voice.loudness() : s.age < best->age;
        if (better) best = &s;
    }
    return best;
}

VoiceManager::Slot& VoiceManager::freeSlot() noexcept {
    Slot* oldest = &slots_[0];
    for (auto& s : slots_) {
        if (!s.voice.active()) return s;
        if (s.voice.stolen() && (!oldest->voice.stolen() || s.age < oldest->age)) oldest = &s;
    }
    return *oldest; // only reachable with more than 16 steals within 4 ms
}

void VoiceManager::noteOn(int note, float velocity, int offset) noexcept {
    for (auto& s : slots_)
        if (s.counts() && !s.voice.released() && s.voice.note() == note) {
            s.keyDown = s.pedalled = false;
            s.voice.release();
        }
    if (sounding() >= kMaxNotes)
        if (Slot* victim = chooseVictim()) {
            victim->voice.steal();
            victim->keyDown = victim->pedalled = false;
        }
    Slot& s = freeSlot();
    ++counter_;
    s.voice.start(note, velocity, counter_, (int) (counter_ % 8));
    s.age = counter_;
    s.offset = std::clamp(offset, 0, kControlTick - 1);
    s.keyDown = true;
    s.pedalled = false;
}

void VoiceManager::noteOff(int note) noexcept {
    for (auto& s : slots_) {
        if (!s.counts() || !s.keyDown || s.voice.note() != note) continue;
        s.keyDown = false;
        s.pedalled = pedal_;
        if (!pedal_) s.voice.release();
    }
}

void VoiceManager::setPedal(bool down) noexcept {
    pedal_ = down;
    if (down) return;
    for (auto& s : slots_)
        if (s.pedalled) {
            s.pedalled = false;
            if (s.counts()) s.voice.release();
        }
}

void VoiceManager::releaseAll() noexcept {
    for (auto& s : slots_) {
        s.keyDown = s.pedalled = false;
        if (s.counts()) s.voice.release();
    }
}

void VoiceManager::silenceAll() noexcept {
    for (auto& s : slots_) {
        s.keyDown = s.pedalled = false;
        if (s.voice.active()) s.voice.steal();
    }
}

void VoiceManager::render(float* left, float* right, const PatchValues& patch, VoiceContext& context) noexcept {
    for (auto& s : slots_) {
        if (!s.voice.active()) continue;
        s.voice.render(left + s.offset, right + s.offset, kControlTick - s.offset, patch, context);
        s.offset = 0;
    }
}

bool VoiceManager::idle() const noexcept {
    return std::none_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.voice.active(); });
}

int VoiceManager::sounding() const noexcept {
    return (int) std::count_if(slots_.begin(), slots_.end(), [](const Slot& s) { return s.counts(); });
}

bool VoiceManager::isSounding(int note) const noexcept {
    return std::any_of(slots_.begin(), slots_.end(), [note](const Slot& s) { return s.counts() && s.voice.note() == note; });
}

bool VoiceManager::isHeld(int note) const noexcept {
    return std::any_of(slots_.begin(), slots_.end(), [note](const Slot& s) { return s.counts() && (s.keyDown || s.pedalled) && s.voice.note() == note; });
}

const Voice* VoiceManager::newest() const noexcept {
    const Slot* best = nullptr;
    for (const auto& s : slots_)
        if (s.counts() && (best == nullptr || s.age > best->age)) best = &s;
    return best != nullptr ? &best->voice : nullptr;
}

} // namespace ssv4
