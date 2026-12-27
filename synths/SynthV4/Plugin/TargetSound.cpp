#include "TargetSound.h"
#include "Fft.h"
#include <cmath>

namespace ssv4 {

namespace {

// Pitch of the loudest part, by normalised autocorrelation over 30-1500 Hz.
std::pair<int, float> detectNote(const std::vector<float>& x, double rate) {
    const int window = (int) (rate * 0.09), longest = (int) (rate / 30.0), shortest = (int) (rate / 1500.0);
    if ((int) x.size() < window + longest) return {-1, 0.0f};
    size_t best = 0;
    double loudest = 0;
    for (size_t at = 0; at + (size_t) (window + longest) <= x.size(); at += (size_t) window) {
        double e = 0;
        for (int i = 0; i < window; ++i) e += (double) x[at + (size_t) i] * x[at + (size_t) i];
        if (e > loudest * 1.05) { loudest = e; best = at; }
    }
    if (loudest / window < 1e-7) return {-1, 0.0f};

    std::vector<double> match((size_t) longest + 1);
    double top = 0;
    for (int lag = shortest; lag <= longest; ++lag) {
        double xy = 0, xx = 0, yy = 0;
        for (int i = 0; i < window; ++i) {
            const double a = x[best + (size_t) i], b = x[best + (size_t) (i + lag)];
            xy += a * b; xx += a * a; yy += b * b;
        }
        match[(size_t) lag] = xy / std::sqrt(xx * yy + 1e-12);
        top = std::max(top, match[(size_t) lag]);
    }
    if (top < 0.8) return {-1, 0.0f};
    int lag = shortest;
    while (lag < longest && match[(size_t) lag] > 0.5) ++lag;                                 // leave the peak around lag 0
    while (lag < longest && !(match[(size_t) lag] > 0.93 * top && match[(size_t) lag] >= match[(size_t) lag + 1])) ++lag;
    if (lag >= longest) return {-1, 0.0f};
    const double a = match[(size_t) lag - 1], b = match[(size_t) lag], c = match[(size_t) lag + 1], d = a - 2 * b + c;
    const double exact = 69.0 + 12.0 * std::log2(rate / ((double) lag + (std::abs(d) > 1e-12 ? 0.5 * (a - c) / d : 0.0)) / 440.0);
    const int note = (int) std::lround(exact);
    return {note, (float) (100.0 * (exact - note))};
}

juce::Image melPicture(const std::vector<float>& x, double rate) {
    constexpr int n = 2048;
    const int hop = std::max(256, (int) x.size() / 512), frames = std::max(1, ((int) x.size() - n) / hop + 1);
    const auto mel = [](double f) { return 2595.0 * std::log10(1.0 + f / 700.0); };
    const auto hz = [](double m) { return 700.0 * (std::pow(10.0, m / 2595.0) - 1.0); };
    const Fft fft;
    std::vector<float> frame((size_t) n);
    std::vector<Complex> spectrum((size_t) n / 2 + 1);
    juce::Image image(juce::Image::ARGB, frames, TargetSound::kBands, true);
    std::vector<float> levels((size_t) (frames * TargetSound::kBands));
    float top = -200.0f;
    for (int t = 0; t < frames; ++t) {
        for (int i = 0; i < n; ++i) {
            const size_t at = (size_t) (t * hop + i);
            frame[(size_t) i] = at < x.size() ? x[at] * (0.5f - 0.5f * (float) std::cos(6.283185307 * i / n)) : 0.0f;
        }
        fft.forward(frame.data(), spectrum.data(), n);
        for (int b = 0; b < TargetSound::kBands; ++b) {
            const double lo = hz(mel(30) + (mel(16000) - mel(30)) * b / TargetSound::kBands), hi = hz(mel(30) + (mel(16000) - mel(30)) * (b + 1) / TargetSound::kBands);
            const int from = juce::jlimit(1, n / 2, (int) std::lround(lo * n / rate)), to = juce::jlimit(from, n / 2, (int) std::lround(hi * n / rate));
            double e = 0;
            for (int k = from; k <= to; ++k) e += (double) spectrum[(size_t) k].re * spectrum[(size_t) k].re + (double) spectrum[(size_t) k].im * spectrum[(size_t) k].im;
            const float level = (float) (10.0 * std::log10(e / (to - from + 1) + 1e-12));
            levels[(size_t) (t * TargetSound::kBands + b)] = level;
            top = std::max(top, level);
        }
    }
    juce::Image::BitmapData pixels(image, juce::Image::BitmapData::writeOnly);
    for (int t = 0; t < frames; ++t)
        for (int b = 0; b < TargetSound::kBands; ++b) {
            const float v = juce::jlimit(0.0f, 1.0f, (levels[(size_t) (t * TargetSound::kBands + b)] - top + 66.0f) / 66.0f);
            pixels.setPixelColour(t, TargetSound::kBands - 1 - b, juce::Colour(0xff10151c).interpolatedWith(juce::Colour(0xff4da3ff), v).interpolatedWith(juce::Colours::white, 0.55f * v * v * v));
        }
    return image;
}

} // namespace

TargetSound::TargetSound() { formats_.registerBasicFormats(); }

TargetSound::~TargetSound() { pool_.removeAllJobs(true, 10000); }

std::shared_ptr<TargetSound::Data> TargetSound::analyse(std::vector<float> x, double rate) {
    auto data = std::make_shared<Data>();
    data->seconds = (double) x.size() / rate;
    data->rate = rate;
    data->peaks.resize(512);
    float top = 1e-6f;
    for (size_t c = 0; c < data->peaks.size(); ++c) {
        for (size_t i = x.size() * c / 512; i < x.size() * (c + 1) / 512; ++i) data->peaks[c] = std::max(data->peaks[c], std::abs(x[i]));
        top = std::max(top, data->peaks[c]);
    }
    for (auto& p : data->peaks) p /= top;
    data->mel = melPicture(x, rate);
    std::tie(data->note, data->cents) = detectNote(x, rate);
    data->mono = std::move(x);
    return data;
}

std::shared_ptr<TargetSound::Data> TargetSound::read(juce::AudioFormatManager& formats, const juce::File& file) {
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples < 2 || reader->numChannels < 1 || !(reader->sampleRate > 0)) return nullptr;
    const auto wanted = (juce::int64) (reader->sampleRate * kMaxSeconds);
    const int n = (int) std::min(reader->lengthInSamples, wanted), channels = (int) std::min(2u, reader->numChannels);
    juce::AudioBuffer<float> buffer(channels, n);
    if (!reader->read(&buffer, 0, n, 0, true, true)) return nullptr;
    std::vector<float> mono((size_t) n);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i) mono[(size_t) i] += buffer.getSample(c, i) / (float) channels;
    if (!std::all_of(mono.begin(), mono.end(), [](float v) { return std::isfinite(v); })) return nullptr;
    auto data = analyse(std::move(mono), reader->sampleRate);
    data->name = file.getFileName();
    data->shortened = reader->lengthInSamples > wanted;
    return data;
}

void TargetSound::load(const juce::File& file) {
    loading_ = true;
    error_ = {};
    const int request = ++request_;
    sendChangeMessage();
    pool_.addJob([this, file, request, self = juce::WeakReference<TargetSound>(this)] {
        const std::shared_ptr<const Data> data = read(formats_, file);
        juce::MessageManager::callAsync([self, data, request] {
            if (self == nullptr || self->request_ != request) return;
            self->loading_ = false;
            if (data != nullptr) self->data_ = data;
            else self->error_ = "This file could not be read as audio.";
            self->sendChangeMessage();
        });
    });
}

void TargetSound::clear() {
    ++request_;
    loading_ = false;
    data_ = nullptr;
    error_ = {};
    sendChangeMessage();
}

} // namespace ssv4
