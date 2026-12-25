#include "MelSpectrogram.h"
#include <algorithm>
#include <numeric>
#include <cassert>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace SynthV3 {

// ─────────────────────────────────────────────────────────────────────────────
MelSpectrogram::MelSpectrogram(const Config& cfg) : cfg_(cfg)
{
    buildWindow();
    buildFilterbank();
}

// ─────────────────────────────────────────────────────────────────────────────
// librosa.hz_to_mel / mel_to_hz (htk=False — Slaney): 1kHz altinda lineer,
// ustunde logaritmik.
double MelSpectrogram::hzToMel(double hz)
{
    const double f_sp        = 200.0 / 3.0;
    const double min_log_hz  = 1000.0;
    const double min_log_mel = min_log_hz / f_sp;          // = 15.0
    const double logstep     = std::log(6.4) / 27.0;

    if (hz < min_log_hz)
        return hz / f_sp;
    return min_log_mel + std::log(hz / min_log_hz) / logstep;
}

double MelSpectrogram::melToHz(double mel)
{
    const double f_sp        = 200.0 / 3.0;
    const double min_log_hz  = 1000.0;
    const double min_log_mel = min_log_hz / f_sp;          // = 15.0
    const double logstep     = std::log(6.4) / 27.0;

    if (mel < min_log_mel)
        return f_sp * mel;
    return min_log_hz * std::exp(logstep * (mel - min_log_mel));
}

// ─────────────────────────────────────────────────────────────────────────────
void MelSpectrogram::buildWindow()
{
    // Periyodik Hann (scipy.signal.get_window('hann', N, fftbins=True)):
    // pay nFft (nFft-1 DEGIL).
    window_.resize((size_t)cfg_.nFft);
    for (int i = 0; i < cfg_.nFft; ++i)
        window_[(size_t)i] = 0.5f * (1.0f - std::cos(2.0f * (float)M_PI * (float)i
                                                       / (float)cfg_.nFft));
}

// ─────────────────────────────────────────────────────────────────────────────
void MelSpectrogram::buildFilterbank()
{
    // librosa.filters.mel(sr, n_fft, n_mels, fmin, fmax, htk=False, norm='slaney')
    // Tum hesap double; integer bin kuantizasyonu YOK.
    const int nBins = cfg_.nFft / 2 + 1;

    // FFT bin frekanslari: fftfreqs[k] = k * sr / n_fft  (= linspace(0, sr/2, nBins))
    std::vector<double> fftFreqs((size_t)nBins);
    for (int k = 0; k < nBins; ++k)
        fftFreqs[(size_t)k] = (double)k * (double)cfg_.sampleRate / (double)cfg_.nFft;

    // nMels+2 mel noktasi → Hz (mel uzayinda esit araliklı)
    const double melMin = hzToMel((double)cfg_.fMin);
    const double melMax = hzToMel((double)cfg_.fMax);
    std::vector<double> melF((size_t)(cfg_.nMels + 2));
    for (int i = 0; i < cfg_.nMels + 2; ++i) {
        const double mel = melMin + (melMax - melMin) * (double)i
                                    / (double)(cfg_.nMels + 1);
        melF[(size_t)i] = melToHz(mel);
    }

    // fdiff[i] = melF[i+1] - melF[i]
    std::vector<double> fdiff((size_t)(cfg_.nMels + 1));
    for (int i = 0; i < cfg_.nMels + 1; ++i)
        fdiff[(size_t)i] = melF[(size_t)(i + 1)] - melF[(size_t)i];

    // Filterbank: (nMels, nBins)
    filterbank_.assign((size_t)cfg_.nMels, std::vector<float>((size_t)nBins, 0.0f));

    for (int m = 0; m < cfg_.nMels; ++m) {
        // Slaney alan normu: enorm = 2 / (melF[m+2] - melF[m])
        const double enorm = 2.0 / (melF[(size_t)(m + 2)] - melF[(size_t)m]);

        for (int k = 0; k < nBins; ++k) {
            const double lower = (fftFreqs[(size_t)k] - melF[(size_t)m])
                                 / fdiff[(size_t)m];
            const double upper = (melF[(size_t)(m + 2)] - fftFreqs[(size_t)k])
                                 / fdiff[(size_t)(m + 1)];
            const double w = std::max(0.0, std::min(lower, upper));
            filterbank_[(size_t)m][(size_t)k] = (float)(w * enorm);
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
std::vector<float> MelSpectrogram::fftPowerFrame(const float* frame,
                                                  int fftSize) const
{
    // Windowed frame
    std::vector<float> windowed((size_t)fftSize, 0.0f);
    for (int i = 0; i < fftSize; ++i)
        windowed[(size_t)i] = frame[i] * window_[(size_t)i];

    // JUCE FFT — 2^order >= fftSize
    const int order = (int)std::ceil(std::log2((double)fftSize));
    juce::dsp::FFT fft(order);

    // FFT interleaved complex buffer: re, im, re, im, ...
    std::vector<float> buf((size_t)(fft.getSize() * 2), 0.0f);
    for (int i = 0; i < fftSize; ++i)
        buf[(size_t)(i * 2)] = windowed[(size_t)i];

    fft.performRealOnlyForwardTransform(buf.data(), true);

    // Magnitude squared (power spectrum): nFft/2+1 bins
    const int nBins = fftSize / 2 + 1;
    std::vector<float> power((size_t)nBins);
    for (int k = 0; k < nBins; ++k) {
        const float re = buf[(size_t)(k * 2)];
        const float im = buf[(size_t)(k * 2 + 1)];
        power[(size_t)k] = re * re + im * im;
    }
    return power;
}

// ─────────────────────────────────────────────────────────────────────────────
std::vector<float> MelSpectrogram::compute(const float* samples,
                                            int numSamples) const
{
    const int nBins   = cfg_.nFft / 2 + 1;
    const int nFrames = 1 + (numSamples / cfg_.hopLength);

    // Her frame icin mel energileri: (nMels, nFrames) row-major
    std::vector<float> melSpec((size_t)(cfg_.nMels * nFrames), 0.0f);

    // Frame buffer — zero-padded
    std::vector<float> frameBuf((size_t)cfg_.nFft, 0.0f);

    for (int t = 0; t < nFrames; ++t) {
        // Frame basi
        const int start = t * cfg_.hopLength - cfg_.nFft / 2;  // center-aligned

        // Zero-pad doldur
        std::fill(frameBuf.begin(), frameBuf.end(), 0.0f);
        for (int i = 0; i < cfg_.nFft; ++i) {
            const int srcIdx = start + i;
            if (srcIdx >= 0 && srcIdx < numSamples)
                frameBuf[(size_t)i] = samples[srcIdx];
        }

        // FFT power spectrum
        const auto power = fftPowerFrame(frameBuf.data(), cfg_.nFft);

        // Mel filterbank uygula
        for (int m = 0; m < cfg_.nMels; ++m) {
            float energy = 0.0f;
            for (int k = 0; k < nBins; ++k)
                energy += filterbank_[(size_t)m][(size_t)k] * power[(size_t)k];
            melSpec[(size_t)(m * nFrames + t)] = energy;
        }
    }

    // power_to_db(ref=1.0, top_db=80) — librosa ile birebir.
    // ref=1.0 oldugundan -10*log10(ref)=0; mutlak seviye korunur.
    for (auto& v : melSpec)
        v = 10.0f * std::log10(std::max(v, 1e-10f));

    // top_db: max(db, db.max() - 80)  (matris geneli max uzerinden)
    const float maxDb = *std::max_element(melSpec.begin(), melSpec.end());
    const float minDb = maxDb - 80.0f;
    for (auto& v : melSpec)
        v = std::max(v, minDb);

    // normalize: (db + 80) / 80 → ~[0,1] lineer (Python MEL_DB_MIN=-80).
    // Not: clamp YOK — Python da clamp etmiyor; sessiz seslerde deger hafif
    // negatif/1-alti olabilir, bu kasitli (egitimle ayni).
    if (cfg_.normalize)
        for (auto& v : melSpec)
            v = (v + 80.0f) / 80.0f;

    return melSpec;  // (nMels * nFrames) row-major
}

} // namespace SynthV3
