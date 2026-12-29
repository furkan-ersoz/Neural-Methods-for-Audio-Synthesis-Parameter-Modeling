#pragma once
#define ORT_API_MANUAL_INIT
#include <juce_core/juce_core.h>
#include <onnxruntime_cxx_api.h>

namespace ssv4 {

// The copy of ONNX Runtime that came with the plugin. It is opened by its full path and never closed, so a host or another
// plugin with a different version of the same library is not in the way, and a missing copy only turns the search off.
juce::File onnxRuntimeFile();
void openOnnxRuntime(); // before any other use of Ort::, from any thread; throws

} // namespace ssv4
