// JUCE's own Standalone app leaves MIDI keyboards closed until they are ticked in the audio settings. This one opens a
// keyboard the first time it is seen, and afterwards respects whatever the user chose in the settings.
#include <juce_audio_plugin_client/detail/juce_CheckSettingMacros.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#if JUCE_MAC
 #include <CoreMIDI/CoreMIDI.h>
#endif

namespace {

// Ports made by other programs (IAC, DAW outputs) would play every note twice, so only real devices open by themselves.
bool isHardware(const juce::MidiDeviceInfo& device) {
#if JUCE_MAC
    MIDIObjectRef object = 0;
    MIDIObjectType type;
    if (MIDIObjectFindByUniqueID((MIDIUniqueID) device.identifier.getLargeIntValue(), &object, &type) != noErr) return false;
    MIDIEntityRef entity = 0;
    if (MIDIEndpointGetEntity((MIDIEndpointRef) object, &entity) != noErr || entity == 0) return false;
    CFStringRef driver = nullptr;
    if (MIDIObjectGetStringProperty(object, kMIDIPropertyDriverOwner, &driver) != noErr || driver == nullptr) return true;
    const auto name = juce::String::fromCFString(driver);
    CFRelease(driver);
    return !name.containsIgnoreCase("IAC");
#else
    juce::ignoreUnused(device);
    return true;
#endif
}

class App final : public juce::JUCEApplication, private juce::Timer {
public:
    App() {
        juce::PropertiesFile::Options options;
        options.applicationName = JucePlugin_Name;
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        properties_.setStorageParameters(options);
    }

    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override {
        window_ = std::make_unique<juce::StandaloneFilterWindow>(getApplicationName(), juce::Colour(0xff101114), properties_.getUserSettings(), false);
        window_->setVisible(true);
        openNewKeyboards();
        startTimer(1000);
    }

    void shutdown() override {
        stopTimer();
        window_ = nullptr;
        properties_.saveIfNeeded();
    }

    void systemRequestedQuit() override {
        if (window_ != nullptr) window_->pluginHolder->savePluginState();
        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
            juce::Timer::callAfterDelay(100, [] { if (auto* app = JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); });
        else
            quit();
    }

private:
    void timerCallback() override { openNewKeyboards(); }

    void openNewKeyboards() {
        auto* settings = properties_.getUserSettings();
        auto known = juce::StringArray::fromLines(settings->getValue("knownMidiInputs"));
        bool changed = false;
        for (const auto& device : juce::MidiInput::getAvailableDevices()) {
            if (known.contains(device.identifier) || !isHardware(device)) continue;
            window_->getDeviceManager().setMidiInputDeviceEnabled(device.identifier, true);
            known.add(device.identifier);
            changed = true;
        }
        if (changed) {
            known.removeEmptyStrings();
            settings->setValue("knownMidiInputs", known.joinIntoString("\n"));
        }
    }

    juce::ApplicationProperties properties_;
    std::unique_ptr<juce::StandaloneFilterWindow> window_;
};

} // namespace

JUCE_CREATE_APPLICATION_DEFINE(App)
