#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

namespace ssv4 {

// The sound the user wants to match: read, measured and pictured on a background thread.
class TargetSound final : public juce::ChangeBroadcaster {
public:
    static constexpr int kBands = 64, kMaxSeconds = 30;

    struct Data {
        juce::String name;
        std::vector<float> mono;  // as read, at most kMaxSeconds
        double rate = 0, seconds = 0;
        bool shortened = false;
        std::vector<float> peaks; // 512 columns of the waveform
        juce::Image mel;          // log-mel picture, one column per frame, low notes at the bottom
        int note = -1;            // -1: no clear pitch
        float cents = 0;
    };

    TargetSound();
    ~TargetSound() override;

    void load(const juce::File&);
    void clear();
    bool loading() const { return loading_; }
    juce::String error() const { return error_; }
    std::shared_ptr<const Data> data() const { return data_; }
    juce::String wildcard() const { return formats_.getWildcardForAllFormats(); }

    static std::shared_ptr<Data> analyse(std::vector<float> mono, double sampleRate);
    static std::shared_ptr<Data> read(juce::AudioFormatManager&, const juce::File&); // nothing if it is not audio

private:
    juce::AudioFormatManager formats_;
    std::shared_ptr<const Data> data_;
    juce::String error_;
    bool loading_ = false;
    int request_ = 0;
    juce::ThreadPool pool_{juce::ThreadPoolOptions{}.withNumberOfThreads(1)};

    JUCE_DECLARE_WEAK_REFERENCEABLE(TargetSound)
};

} // namespace ssv4
