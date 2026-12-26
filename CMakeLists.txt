cmake_minimum_required(VERSION 3.22)
project(SmartSynth VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SMARTSYNTH_BUILD_LEGACY "V1-V3, şablon ve DataGenerator'ı da derle" OFF)
option(SMARTSYNTH_BUILD_PLUGIN "Plugin'i ve JUCE isteyen testleri derle" ON)
enable_testing()

# ─── JUCE ───────────────────────────────────────────────────────────────────
if(SMARTSYNTH_BUILD_PLUGIN OR SMARTSYNTH_BUILD_LEGACY)
    add_subdirectory(libs/JUCE)
endif()

# ─── SynthV4 ────────────────────────────────────────────────────────────────
add_subdirectory(synths/SynthV4)

# ─── Eski sürümler ──────────────────────────────────────────────────────────
if(SMARTSYNTH_BUILD_LEGACY)
    add_subdirectory(Shared)
    add_subdirectory(Templates/SynthTemplate/AudioEngine)
    add_subdirectory(Templates/SynthTemplate/Plugin)
    add_subdirectory(DataGenerator)
    add_subdirectory(synths/SynthV1)
    add_subdirectory(synths/SynthV2)
    add_subdirectory(synths/SynthV3)
endif()
