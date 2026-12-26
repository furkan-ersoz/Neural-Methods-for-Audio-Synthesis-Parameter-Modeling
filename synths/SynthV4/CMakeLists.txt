find_package(Python3 REQUIRED COMPONENTS Interpreter)
enable_testing()

set(SSV4_SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/schema/synth_v4.json)
set(SSV4_GENERATOR ${CMAKE_CURRENT_SOURCE_DIR}/schema/generate_params.py)
set(SSV4_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(
        OUTPUT ${SSV4_GENERATED}/Params.gen.h
        COMMAND ${Python3_EXECUTABLE} ${SSV4_GENERATOR} ${SSV4_SCHEMA} ${SSV4_GENERATED}/Params.gen.h
        COMMAND ${CMAKE_COMMAND} -E touch ${SSV4_GENERATED}/Params.gen.h
        DEPENDS ${SSV4_SCHEMA} ${SSV4_GENERATOR}
        VERBATIM)

set(SSV4_PRESETS ${CMAKE_CURRENT_SOURCE_DIR}/presets/factory.json)
set(SSV4_PRESET_GENERATOR ${CMAKE_CURRENT_SOURCE_DIR}/presets/make_presets.py)
add_custom_command(
        OUTPUT ${SSV4_GENERATED}/Presets.gen.h
        COMMAND ${Python3_EXECUTABLE} ${SSV4_PRESET_GENERATOR} ${SSV4_SCHEMA} ${SSV4_PRESETS} ${SSV4_GENERATED}/Presets.gen.h
        COMMAND ${CMAKE_COMMAND} -E touch ${SSV4_GENERATED}/Presets.gen.h
        DEPENDS ${SSV4_SCHEMA} ${SSV4_PRESETS} ${SSV4_PRESET_GENERATOR} ${SSV4_GENERATED}/Params.gen.h
        VERBATIM)

# ─── Motor (JUCE'siz) ───────────────────────────────────────────────────────
add_library(SynthV4Engine STATIC
        ${SSV4_GENERATED}/Params.gen.h
        ${SSV4_GENERATED}/Presets.gen.h
        Engine/Decimator.cpp
        Engine/Delay.cpp
        Engine/Envelope.cpp
        Engine/Fft.cpp
        Engine/Filter.cpp
        Engine/Lfo.cpp
        Engine/Limiter.cpp
        Engine/Noise.cpp
        Engine/Oscillator.cpp
        Engine/ParamCodec.cpp
        Engine/PatchState.cpp
        Engine/Reverb.cpp
        Engine/SourceMixer.cpp
        Engine/SynthEngine.cpp
        Engine/Voice.cpp
        Engine/VoiceManager.cpp
        Engine/WavetableBank.cpp)
target_include_directories(SynthV4Engine PUBLIC Engine ${SSV4_GENERATED})
target_compile_features(SynthV4Engine PUBLIC cxx_std_17)
target_compile_options(SynthV4Engine PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror $<$<CONFIG:Release>:-O3> $<$<CONFIG:Debug>:-O2>) # -O0 cannot play ten voices in real time

# ─── Rastgele patch (JUCE'siz; veri üretici de bunu kullanacak) ──────────────
add_library(SynthV4Random STATIC Random/Characters.cpp)
target_include_directories(SynthV4Random PUBLIC Random)
target_link_libraries(SynthV4Random PUBLIC SynthV4Engine)
target_compile_options(SynthV4Random PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror $<$<CONFIG:Release>:-O3> $<$<CONFIG:Debug>:-O2>)

# ─── Veri üretici (JUCE'siz) ─────────────────────────────────────────────────
find_package(Threads REQUIRED)
set(SSV4_COMMIT_DIR ${CMAKE_CURRENT_BINARY_DIR}/commit)
add_custom_target(SynthV4Commit
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTARGET=${SSV4_COMMIT_DIR}/Commit.gen.h -P ${CMAKE_CURRENT_SOURCE_DIR}/DataGen/commit.cmake
        BYPRODUCTS ${SSV4_COMMIT_DIR}/Commit.gen.h
        VERBATIM)
add_library(SynthV4DataGenLib STATIC DataGen/Clip.cpp DataGen/Dataset.cpp)
add_dependencies(SynthV4DataGenLib SynthV4Commit)
target_include_directories(SynthV4DataGenLib PUBLIC DataGen PRIVATE ${SSV4_COMMIT_DIR})
target_link_libraries(SynthV4DataGenLib PUBLIC SynthV4Random Threads::Threads)
target_compile_options(SynthV4DataGenLib PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror $<$<CONFIG:Release>:-O3>)
add_executable(SynthV4DataGen DataGen/Main.cpp)
target_compile_options(SynthV4DataGen PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror)
target_link_libraries(SynthV4DataGen PRIVATE SynthV4DataGenLib)

# ─── Patch listesini çalar (ml/ bununla ölçer) ───────────────────────────────
add_executable(SynthV4Render Render/Main.cpp)
target_compile_options(SynthV4Render PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror)
target_link_libraries(SynthV4Render PRIVATE SynthV4DataGenLib)

# ─── Testler ────────────────────────────────────────────────────────────────
add_executable(SynthV4EngineTests Tests/TestMain.cpp Tests/ParamTests.cpp Tests/EngineTests.cpp Tests/OscTests.cpp Tests/FilterNoiseTests.cpp Tests/ModulationTests.cpp Tests/MidiTests.cpp Tests/EffectTests.cpp Tests/PresetTests.cpp Tests/RandomTests.cpp)
target_compile_options(SynthV4EngineTests PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
target_link_libraries(SynthV4EngineTests PRIVATE SynthV4Random)
target_compile_definitions(SynthV4EngineTests PRIVATE SSV4_REFERENCE="${CMAKE_CURRENT_SOURCE_DIR}/Tests/reference/presets.txt")

add_executable(SynthV4RenderSamples Tests/RenderSamples.cpp)
target_link_libraries(SynthV4RenderSamples PRIVATE SynthV4Random)

add_executable(SynthV4Audibility Tests/Audibility.cpp)
target_compile_options(SynthV4Audibility PRIVATE $<$<CONFIG:Release>:-O3>)
target_link_libraries(SynthV4Audibility PRIVATE SynthV4Random)

foreach(group Params Engine AliasPlain AliasBend AliasSync AliasFold AliasFm Osc Warp Unison Decimator Mixer Noise Filter Envelope Lfo Modulation Midi Delay Reverb Limiter Effects Ui Presets Random)
    add_test(NAME ${group} COMMAND SynthV4EngineTests ${group}.)
endforeach()

add_executable(SynthV4DataGenTests Tests/TestMain.cpp Tests/DataGenTests.cpp)
target_compile_options(SynthV4DataGenTests PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
target_link_libraries(SynthV4DataGenTests PRIVATE SynthV4DataGenLib)
foreach(name labelReplaysTheSameSound threadsDoNotChangeTheFiles interruptedRunContinues damagedShardsAreMadeAgain smallSetIsTheStartOfALargeOne orderDoesNotMatter clipsAreHeardFiniteAndNotClipped monoAndStereoAreTheSameSet candidatesAreEven rejectedCandidatesAreReplacedWhole lowNotesAreLeftOutOnlyOfDataGen everyClipHasItsOwnNoise refusesWhatItCannotDo writesTheFirstClipsAsWav)
    add_test(NAME DataGen.${name} COMMAND SynthV4DataGenTests DataGen.${name})
endforeach()
find_program(SSV4_PYTHON python3 DOC "NumPy ve matplotlib kurulu Python")
add_test(NAME DataGenReader COMMAND ${SSV4_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/Tests/test_reader.py $<TARGET_FILE:SynthV4DataGenTests>)

# ─── Plugin (JUCE ister) ────────────────────────────────────────────────────
if(NOT SMARTSYNTH_BUILD_PLUGIN)
    return()
endif()
juce_add_plugin(SynthV4Plugin
        PRODUCT_NAME "SynthV4"
        PLUGIN_NAME "SynthV4"
        COMPANY_NAME "SmartSynth"
        BUNDLE_ID com.smartsynth.synthv4
        PLUGIN_MANUFACTURER_CODE Smsy
        PLUGIN_CODE SsV4
        FORMATS VST3 AU Standalone
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        COPY_PLUGIN_AFTER_BUILD TRUE)
target_sources(SynthV4Plugin PRIVATE
        Plugin/PluginProcessor.cpp
        Plugin/PatchGlide.cpp
        Plugin/PresetManager.cpp
        Plugin/RandomPatch.cpp
        Plugin/TargetSound.cpp
        Plugin/Gui/Displays.cpp
        Plugin/Gui/Editor.cpp
        Plugin/Gui/FlowLayer.cpp
        Plugin/Gui/Keyboard.cpp
        Plugin/Gui/Knob.cpp
        Plugin/Gui/Panel.cpp
        Plugin/Gui/RandomPanel.cpp
        Plugin/Gui/TargetPanel.cpp
        Plugin/Gui/Theme.cpp)
target_include_directories(SynthV4Plugin PUBLIC Plugin)
target_compile_definitions(SynthV4Plugin PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
target_compile_definitions(SynthV4Plugin PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_sources(SynthV4Plugin_Standalone PRIVATE Plugin/StandaloneApp.cpp)
target_link_libraries(SynthV4Plugin
        PRIVATE juce::juce_audio_utils
        PUBLIC SynthV4Random juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

add_executable(SynthV4PluginTests Tests/TestMain.cpp Tests/PluginTests.cpp Tests/GuiTests.cpp Tests/DeviceTests.cpp)
target_link_libraries(SynthV4PluginTests PRIVATE SynthV4Plugin)
target_include_directories(SynthV4PluginTests PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,INCLUDE_DIRECTORIES>)
target_compile_definitions(SynthV4PluginTests PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,COMPILE_DEFINITIONS>)

juce_add_console_app(SynthV4HostTests)
target_sources(SynthV4HostTests PRIVATE Tests/TestMain.cpp Tests/HostTests.cpp)
target_link_libraries(SynthV4HostTests PRIVATE SynthV4Engine juce::juce_audio_processors)
get_target_property(SSV4_VST3_BUNDLE SynthV4Plugin_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
target_compile_definitions(SynthV4HostTests PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        SSV4_VST3_PATH="${SSV4_VST3_BUNDLE}")
add_dependencies(SynthV4HostTests SynthV4Plugin_VST3)

add_test(NAME Plugin COMMAND SynthV4PluginTests Plugin.)
add_test(NAME Gui COMMAND SynthV4PluginTests Gui.)
add_test(NAME Host COMMAND SynthV4HostTests)
