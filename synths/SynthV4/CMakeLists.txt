find_package(Python3 REQUIRED COMPONENTS Interpreter)
enable_testing()
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # the engine goes into a shared library

# ─── Derleyici ayarları ─────────────────────────────────────────────────────
# Debug motoru da hızlı derlenir: -O0 cannot play ten voices in real time.
function(ssv4_strict target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3 /utf-8 $<$<CONFIG:Debug>:/O2> $<$<CONFIG:Debug>:/Ob2>)
        target_compile_definitions(${target} PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror $<$<CONFIG:Release>:-O3> $<$<CONFIG:Debug>:-O2>)
    endif()
endfunction()
function(ssv4_test target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
        target_compile_definitions(${target} PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
        target_link_options(${target} PRIVATE /STACK:8388608) # as large as elsewhere: the tests put a whole processor on it
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
    endif()
endfunction()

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
ssv4_strict(SynthV4Engine) # -O0 cannot play ten voices in real time

# ─── Rastgele patch (JUCE'siz; veri üretici de bunu kullanacak) ──────────────
add_library(SynthV4Random STATIC Random/Characters.cpp)
target_include_directories(SynthV4Random PUBLIC Random)
target_link_libraries(SynthV4Random PUBLIC SynthV4Engine)
ssv4_strict(SynthV4Random)

# ─── Veri üretici (JUCE'siz) ─────────────────────────────────────────────────
find_package(Threads REQUIRED)
set(SSV4_COMMIT_DIR ${CMAKE_CURRENT_BINARY_DIR}/commit)
add_custom_target(SynthV4Commit
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTARGET=${SSV4_COMMIT_DIR}/Commit.gen.h -P ${CMAKE_CURRENT_SOURCE_DIR}/DataGen/commit.cmake
        BYPRODUCTS ${SSV4_COMMIT_DIR}/Commit.gen.h
        VERBATIM)
add_library(SynthV4Clip STATIC DataGen/Clip.cpp) # bir patch'i çalan tek yol; üretici, Render ve plugin'in araması ortak kullanır
target_include_directories(SynthV4Clip PUBLIC DataGen)
target_link_libraries(SynthV4Clip PUBLIC SynthV4Random)
ssv4_strict(SynthV4Clip)
if(NOT WIN32) # POSIX dosya kilidi ve süreçleri kullanıyor
add_library(SynthV4DataGenLib STATIC DataGen/Dataset.cpp)
add_dependencies(SynthV4DataGenLib SynthV4Commit)
target_include_directories(SynthV4DataGenLib PRIVATE ${SSV4_COMMIT_DIR})
target_link_libraries(SynthV4DataGenLib PUBLIC SynthV4Clip Threads::Threads)
ssv4_strict(SynthV4DataGenLib)
add_executable(SynthV4DataGen DataGen/Main.cpp)
ssv4_strict(SynthV4DataGen)
target_link_libraries(SynthV4DataGen PRIVATE SynthV4DataGenLib)
endif()

# ─── Patch listesini çalar (ml/ bununla ölçer) ───────────────────────────────
add_executable(SynthV4Render Render/Main.cpp)
ssv4_strict(SynthV4Render)
target_link_libraries(SynthV4Render PRIVATE SynthV4Clip Threads::Threads)

# ─── Testler ────────────────────────────────────────────────────────────────
add_executable(SynthV4EngineTests Tests/TestMain.cpp Tests/ParamTests.cpp Tests/EngineTests.cpp Tests/OscTests.cpp Tests/FilterNoiseTests.cpp Tests/ModulationTests.cpp Tests/MidiTests.cpp Tests/EffectTests.cpp Tests/PresetTests.cpp Tests/RandomTests.cpp)
ssv4_test(SynthV4EngineTests)
target_link_libraries(SynthV4EngineTests PRIVATE SynthV4Random)
target_compile_definitions(SynthV4EngineTests PRIVATE SSV4_REFERENCE="${CMAKE_CURRENT_SOURCE_DIR}/Tests/reference/presets.txt")

add_executable(SynthV4RenderSamples Tests/RenderSamples.cpp)
target_link_libraries(SynthV4RenderSamples PRIVATE SynthV4Random)

add_executable(SynthV4Play Tests/PlayTool.cpp)
ssv4_test(SynthV4Play)
target_link_libraries(SynthV4Play PRIVATE SynthV4Random)

add_executable(SynthV4Audibility Tests/Audibility.cpp)
ssv4_test(SynthV4Audibility)
target_link_libraries(SynthV4Audibility PRIVATE SynthV4Random)

foreach(group Params Engine AliasPlain AliasBend AliasSync AliasFold AliasFm Osc Warp Unison Decimator Mixer Noise Filter Envelope Lfo Modulation Midi Delay Reverb Limiter Effects Ui Presets Random)
    add_test(NAME ${group} COMMAND SynthV4EngineTests ${group}.)
endforeach()

if(NOT WIN32)
add_executable(SynthV4DataGenTests Tests/TestMain.cpp Tests/DataGenTests.cpp)
ssv4_test(SynthV4DataGenTests)
target_link_libraries(SynthV4DataGenTests PRIVATE SynthV4DataGenLib)
foreach(name labelReplaysTheSameSound threadsDoNotChangeTheFiles interruptedRunContinues damagedShardsAreMadeAgain smallSetIsTheStartOfALargeOne orderDoesNotMatter clipsAreHeardFiniteAndNotClipped monoAndStereoAreTheSameSet candidatesAreEven rejectedCandidatesAreReplacedWhole lowNotesAreLeftOutOnlyOfDataGen everyClipHasItsOwnNoise writesIntoARepoOnlyWhereGitIgnores refusesWhatItCannotDo writesTheFirstClipsAsWav)
    add_test(NAME DataGen.${name} COMMAND SynthV4DataGenTests DataGen.${name})
endforeach()
find_program(SSV4_PYTHON python3 DOC "NumPy ve matplotlib kurulu Python")
add_test(NAME DataGenReader COMMAND ${SSV4_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/Tests/test_reader.py $<TARGET_FILE:SynthV4DataGenTests>)
endif()

# ─── Plugin (JUCE ister) ────────────────────────────────────────────────────
if(NOT SMARTSYNTH_BUILD_PLUGIN)
    return()
endif()
include(${CMAKE_SOURCE_DIR}/cmake/OnnxRuntime.cmake)
set(SSV4_MODEL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/model CACHE PATH "Pakete girecek model (ml/export.py ciktisi)")
option(SSV4_INSTALL_PLUGIN "Derlenen plugin'i kullanicinin plugin klasorune kur (macOS)" ON)
set(SSV4_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SSV4_FORMATS AU)
endif()

juce_add_plugin(SynthV4Plugin
        PRODUCT_NAME "SynthV4"
        PLUGIN_NAME "SynthV4"
        VERSION 4.0.0
        COMPANY_NAME "SmartSynth"
        BUNDLE_ID com.smartsynth.synthv4
        PLUGIN_MANUFACTURER_CODE Smsy
        PLUGIN_CODE SsV4
        FORMATS ${SSV4_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        VST3_CATEGORIES Instrument Synth
        COPY_PLUGIN_AFTER_BUILD FALSE) # SynthV4Package kurar, model ve ONNX Runtime ile birlikte
target_sources(SynthV4Plugin PRIVATE
        Plugin/Model/OnnxRuntime.cpp
        Plugin/Model/PatchMatch.cpp
        Plugin/Model/PatchModel.cpp
        Plugin/Model/TargetAudio.cpp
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
target_include_directories(SynthV4Plugin SYSTEM PRIVATE ${SSV4_ONNX_INCLUDE})
target_compile_definitions(SynthV4Plugin PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
target_compile_definitions(SynthV4Plugin PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_sources(SynthV4Plugin_Standalone PRIVATE Plugin/StandaloneApp.cpp)
target_link_libraries(SynthV4Plugin
        PRIVATE juce::juce_audio_utils SynthV4Clip
        PUBLIC SynthV4Random juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ─── Paket: modeli ve ONNX Runtime'ı plugin'lerin içine koyar, imzalar, kurar ──
if(NOT EXISTS ${SSV4_MODEL_DIR}/model.json)
    message(STATUS "SynthV4: ${SSV4_MODEL_DIR} icinde model yok, plugin modelsiz derleniyor")
endif()
set(SSV4_BUNDLES)
foreach(format ${SSV4_FORMATS})
    get_target_property(bundle SynthV4Plugin_${format} JUCE_PLUGIN_ARTEFACT_FILE)
    list(APPEND SSV4_BUNDLES "${format}=${bundle}")
    list(APPEND SSV4_FORMAT_TARGETS SynthV4Plugin_${format})
endforeach()
add_custom_target(SynthV4Package ALL
        COMMAND ${CMAKE_COMMAND} "-DBUNDLES=${SSV4_BUNDLES}" -DMODEL=${SSV4_MODEL_DIR} -DRUNTIME=${SSV4_ONNX_RUNTIME} -DINSTALL=${SSV4_INSTALL_PLUGIN}
                -P ${CMAKE_SOURCE_DIR}/cmake/PackagePlugin.cmake
        VERBATIM)
add_dependencies(SynthV4Package ${SSV4_FORMAT_TARGETS})
# Programs that are not in a bundle look for the library beside themselves.
if(WIN32)
    set(SSV4_RUNTIME_NAME onnxruntime.dll)
elseif(APPLE)
    set(SSV4_RUNTIME_NAME libonnxruntime.dylib)
else()
    set(SSV4_RUNTIME_NAME libonnxruntime.so)
endif()

add_executable(SynthV4PluginTests Tests/TestMain.cpp Tests/PluginTests.cpp Tests/GuiTests.cpp Tests/ModelTests.cpp)
if(APPLE)
    target_sources(SynthV4PluginTests PRIVATE Tests/DeviceTests.cpp)
endif()
ssv4_test(SynthV4PluginTests)
target_link_libraries(SynthV4PluginTests PRIVATE SynthV4Plugin SynthV4Clip)
target_include_directories(SynthV4PluginTests PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,INCLUDE_DIRECTORIES>)
target_compile_definitions(SynthV4PluginTests PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,COMPILE_DEFINITIONS> SSV4_MODEL_DIR="${SSV4_MODEL_DIR}")

# ─── Plugin'in araması, dosyalar üzerinde (ml/compare_plugin.py bununla ölçer) ─
add_executable(SynthV4Match Tests/MatchTool.cpp)
target_link_libraries(SynthV4Match PRIVATE SynthV4Plugin SynthV4Clip)
target_include_directories(SynthV4Match PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,INCLUDE_DIRECTORIES>)
target_compile_definitions(SynthV4Match PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,COMPILE_DEFINITIONS>)
ssv4_test(SynthV4Match)
set(SSV4_SEARCH_PROGRAMS SynthV4PluginTests SynthV4Match)
if(APPLE)
    add_executable(SynthV4Realtime Tests/RealtimeTrace.cpp)
    target_link_libraries(SynthV4Realtime PRIVATE SynthV4Plugin)
    target_include_directories(SynthV4Realtime PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,INCLUDE_DIRECTORIES>)
    target_compile_definitions(SynthV4Realtime PRIVATE $<TARGET_PROPERTY:SynthV4Plugin,COMPILE_DEFINITIONS>)
    ssv4_test(SynthV4Realtime)
    list(APPEND SSV4_SEARCH_PROGRAMS SynthV4Realtime)
endif()
foreach(program ${SSV4_SEARCH_PROGRAMS})
    add_custom_command(TARGET ${program} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SSV4_ONNX_RUNTIME} $<TARGET_FILE_DIR:${program}>/${SSV4_RUNTIME_NAME} VERBATIM)
endforeach()

juce_add_console_app(SynthV4HostTests)
target_sources(SynthV4HostTests PRIVATE Tests/TestMain.cpp Tests/HostTests.cpp)
target_link_libraries(SynthV4HostTests PRIVATE SynthV4Engine juce::juce_audio_processors)
get_target_property(SSV4_VST3_BUNDLE SynthV4Plugin_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
target_compile_definitions(SynthV4HostTests PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        SSV4_VST3_PATH="${SSV4_VST3_BUNDLE}" SSV4_MODEL_DIR="${SSV4_MODEL_DIR}")
ssv4_test(SynthV4HostTests)
add_dependencies(SynthV4HostTests SynthV4Package)

add_test(NAME Plugin COMMAND SynthV4PluginTests Plugin.)
add_test(NAME Gui COMMAND SynthV4PluginTests Gui.)
add_test(NAME Target COMMAND SynthV4PluginTests Target.)
if(EXISTS ${SSV4_MODEL_DIR}/model.json)
    add_test(NAME Model COMMAND SynthV4PluginTests Model.)
endif()
add_test(NAME Host COMMAND SynthV4HostTests)
