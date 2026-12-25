#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

namespace ssv4::gui {

// One screen refresh: the knob values and, while a note sounds, what the engine is really doing with them.
struct Frame {
    std::array<float, kNumParams> values{}; // real units
    const UiState* live = nullptr;          // null: nothing is playing
    const UiState* meters = nullptr;        // always valid
    double sampleRate = 44100;
    float operator[](ParamId id) const { return values[(size_t) id]; }
    float norm(ParamId id) const { return ParamCodec::toNorm(id, (*this)[id]); }
};

class Display : public juce::Component {
public:
    explicit Display(juce::Colour c) : accent(c) { setInterceptsMouseClicks(false, false); setOpaque(false); }
    virtual void update(const Frame&) = 0;
    void paint(juce::Graphics&) final;

protected:
    virtual void draw(juce::Graphics&, juce::Rectangle<float> area) = 0;
    void line(juce::Graphics&, const juce::Path&, juce::Rectangle<float> area, bool fill) const;
    template <class T> bool changed(T& stored, const T& now) { if (juce::exactlyEqual(stored, now)) return false; stored = now; return true; }
    void setActive(bool on) { if (active != on) { active = on; repaint(); } } // a module that changes nothing is drawn dimly
    juce::Colour accent;
    bool active = true;
};

class WaveDisplay final : public Display { // the period the oscillator is playing, warp included
public:
    WaveDisplay(juce::Colour, bool isB);
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    void calculate(const OscSettings& a, const OscSettings& b);
    bool isB_;
    std::array<float, UiState::kCycle> wave_{};
    std::array<float, 9> key_{};
    std::unique_ptr<Oscillator> a_, b_;
    std::unique_ptr<CycleWorkspace> work_;
};

class NoiseDisplay final : public Display { // spectrum of the chosen colour
public:
    using Display::Display;
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    std::array<float, 48> db_{};
    std::array<float, 3> key_{-1, -1, -1};
    float level_ = 0;
    std::unique_ptr<NoiseColors> colors_;
};

class FilterDisplay final : public Display {
public:
    using Display::Display;
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    struct Key { FilterSettings live, still; double rate = 0; bool playing = false; bool operator==(const Key&) const; } key_;
};

class EnvDisplay final : public Display {
public:
    EnvDisplay(juce::Colour, int number);
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    ParamId first_;
    int number_;
    std::array<float, 4> norm_{};
    float sustain_ = 0, value_ = 0;
    Envelope::Stage stage_ = Envelope::Stage::idle;
};

class LfoDisplay final : public Display {
public:
    LfoDisplay(juce::Colour, int number);
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    int number_;
    LfoShape shape_ = LfoShape::sine;
    float phase_ = -1, value_ = 0;
};

class DelayDisplay final : public Display {
public:
    using Display::Display;
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    std::array<float, 3> key_{-1, -1, -1};
    float glow_ = 0;
};

class ReverbDisplay final : public Display {
public:
    using Display::Display;
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    std::array<float, 3> key_{-1, -1, -1};
    float glow_ = 0;
};

class OutputDisplay final : public Display {
public:
    using Display::Display;
    void update(const Frame&) override;
private:
    void draw(juce::Graphics&, juce::Rectangle<float>) override;
    std::vector<float> scope_;
    float level_ = -90, hold_ = -90, reduction_ = 0;
    int holdFrames_ = 0;
};

} // namespace ssv4::gui
