// Uses the computer's real audio output and MIDI system, the way the Standalone does. Not part of ctest, because it needs
// hardware and is briefly audible: SynthV4PluginTests Device.
#include "PluginProcessor.h"
#include "TestFramework.h"
#include <CoreFoundation/CoreFoundation.h>
#include <juce_audio_utils/juce_audio_utils.h>

using namespace ssv4;

TEST(Device, midiKeyboardReachesTheSoundCard) {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto wait = [](double seconds) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, false); };
    const auto plugin = std::make_unique<PluginProcessor>();
    plugin->setUiEnabled(true);

    struct Listener final : juce::AudioIODeviceCallback {
        void audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext& c) override {
            player.audioDeviceIOCallbackWithContext(in, numIn, out, numOut, n, c);
            float top = 0;
            for (int k = 0; k < numOut; ++k) if (out[k] != nullptr) top = std::max(top, juce::FloatVectorOperations::findMaximum(out[k], n));
            peak = std::max(peak.load(), top);
            ++blocks;
        }
        void audioDeviceAboutToStart(juce::AudioIODevice* d) override { player.audioDeviceAboutToStart(d); }
        void audioDeviceStopped() override { player.audioDeviceStopped(); }
        juce::AudioProcessorPlayer player;
        std::atomic<float> peak{0};
        std::atomic<int> blocks{0};
    } listener;

    juce::AudioDeviceManager devices;
    const auto problem = devices.initialiseWithDefaultDevices(0, 2);
    CHECK_MSG(problem.isEmpty(), problem.toStdString());
    if (devices.getCurrentAudioDevice() == nullptr) return;
    listener.player.setProcessor(plugin.get());
    devices.addAudioCallback(&listener);
    devices.addMidiInputDeviceCallback({}, &listener.player);

    const auto keyboard = juce::MidiOutput::createNewDevice("SynthV4 test keyboard");
    CHECK(keyboard != nullptr);
    wait(0.5);
    juce::String id;
    for (const auto& d : juce::MidiInput::getAvailableDevices()) if (d.name.contains("SynthV4 test keyboard")) id = d.identifier;
    CHECK(id.isNotEmpty());
    devices.setMidiInputDeviceEnabled(id, true);
    wait(0.3);
    CHECK(listener.blocks > 0);
    CHECK(listener.peak < 1e-4f);

    keyboard->sendMessageNow(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 30));
    wait(0.5);
    const float heard = listener.peak;
    keyboard->sendMessageNow(juce::MidiMessage::noteOff(1, 60));
    wait(0.8);
    listener.peak = 0;
    wait(0.2);
    std::printf("  %s, %.0f Hz, %d ornek: nota tepe %.1f dBFS, sonra %.0f\n", devices.getCurrentAudioDevice()->getName().toRawUTF8(), devices.getCurrentAudioDevice()->getCurrentSampleRate(),
                devices.getCurrentAudioDevice()->getCurrentBufferSizeSamples(), juce::Decibels::gainToDecibels(heard), juce::Decibels::gainToDecibels(listener.peak.load()));
    CHECK(heard > 0.01f);
    CHECK(listener.peak < 1e-4f);
    devices.removeMidiInputDeviceCallback({}, &listener.player);
    devices.removeAudioCallback(&listener);
    listener.player.setProcessor(nullptr);
}
