#pragma once
#include "Voice.h"

namespace ssv4 {

// 16 notes sound at once. A stolen note fades out in its own slot while the new one starts immediately in a spare slot,
// so nothing is ever queued, delayed or cut.
class VoiceManager {
public:
    static constexpr int kMaxNotes = 16, kSlots = 32;

    void prepare(double sampleRate);
    void reset(std::uint32_t noteSeed = 0) noexcept;

    void noteOn(int note, float velocity, int offset) noexcept; // offset: oversampled samples into the coming tick
    void noteOff(int note) noexcept;
    void setPedal(bool down) noexcept;
    void releaseAll() noexcept;
    void silenceAll() noexcept;

    // Adds one tick of kControlTick oversampled samples.
    void render(float* left, float* right, const PatchValues&, VoiceContext&) noexcept;

    bool idle() const noexcept;
    int sounding() const noexcept;
    bool isSounding(int note) const noexcept;
    bool isHeld(int note) const noexcept;
    const Voice* newest() const noexcept; // the voice the displays follow

private:
    struct Slot {
        Voice voice;
        std::uint32_t age = 0;
        int offset = 0;
        bool keyDown = false, pedalled = false;
        bool counts() const noexcept { return voice.active() && !voice.stolen(); }
    };
    Slot* chooseVictim() noexcept;
    Slot& freeSlot() noexcept;

    std::array<Slot, kSlots> slots_;
    std::uint32_t counter_ = 0;
    bool pedal_ = false;
};

} // namespace ssv4
