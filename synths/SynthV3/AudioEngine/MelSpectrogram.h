#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>
#include <numeric>

namespace SynthV3 {

/**
 * MelSpectrogram
 *
 * feature_extraction_v2.py ile BIREBIR uyumlu C++ implementasyonu:
 *   - periyodik Hann penceresi (scipy fftbins=True)
 *   - Slaney mel olcegi (htk=False) + Slaney alan normu (norm='slaney')
 *   - surekli frekans u.cgen filtreleri (integer bin kuantizasyonu YOK)
 *   - power_to_db(ref=1.0, top_db=80)   ← mutlak seviye korunur (np.max DEGIL)
 *   - normalize: (db + 80) / 80 → ~[0,1] lineer rescale (z-score DEGIL)
 *
 * Config, Python tarafindaki feature_extraction_v2.py ile eslesmeli:
 *   sample_rate: 44100
 *   n_mels:      128
 *   n_fft:       2048
 *   hop_length:  512
 *
 * Cikti: row-major (n_mels, T) float vektor
 *   index(mel, t) = mel * numFrames + t
 */
class MelSpectrogram {
public:
    struct Config {
        int   sampleRate = 44100;
        int   nMels      = 128;
        int   nFft       = 2048;
        int   hopLength  = 512;
        float fMin       = 0.0f;
        float fMax       = 22050.0f;
        bool  normalize  = true;
    };

    explicit MelSpectrogram(const Config& cfg);

    // Ana fonksiyon — mono float audio → (nMels * T) vektoru
    std::vector<float> compute(const float* samples, int numSamples) const;

    int getNumMels()   const { return cfg_.nMels; }
    int numFrames(int numSamples) const {
        return 1 + (numSamples / cfg_.hopLength);
    }

private:
    Config cfg_;

    // Mel filterbank: (nMels, nFft/2+1)
    std::vector<std::vector<float>> filterbank_;

    // Hann penceresi
    std::vector<float> window_;

    void buildFilterbank();
    void buildWindow();

    // Hz <-> Mel donusum (librosa Slaney scale, htk=False). double precision.
    static double hzToMel(double hz);
    static double melToHz(double mel);

    // Tek frame FFT magnitude karesi
    std::vector<float> fftPowerFrame(const float* frame, int fftSize) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MelSpectrogram)
};

} // namespace SynthV3
