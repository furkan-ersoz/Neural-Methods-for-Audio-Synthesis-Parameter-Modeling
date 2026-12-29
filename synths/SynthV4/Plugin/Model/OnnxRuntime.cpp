#include "OnnxRuntime.h"
#include <mutex>

namespace ssv4 {

juce::File onnxRuntimeFile() {
#if JUCE_WINDOWS
    const juce::String name = "onnxruntime.dll";
#elif JUCE_MAC
    const juce::String name = "libonnxruntime.dylib";
#else
    const juce::String name = "libonnxruntime.so";
#endif
    const auto folder = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto bundled = folder.getSiblingFile("Frameworks").getChildFile(name); // macOS bundles
    return bundled.existsAsFile() ? bundled : folder.getChildFile(name);
}

void openOnnxRuntime() {
    static std::mutex lock;
    static bool open = false;
    const std::lock_guard<std::mutex> hold(lock);
    if (open) return;
    const auto file = onnxRuntimeFile();
    static juce::DynamicLibrary library;
    if (!library.open(file.getFullPathName())) throw std::runtime_error("cannot open " + file.getFullPathName().toStdString());
    const auto base = reinterpret_cast<const OrtApiBase*(ORT_API_CALL*) ()>(library.getFunction("OrtGetApiBase"));
    const auto* api = base != nullptr ? base()->GetApi(ORT_API_VERSION) : nullptr;
    if (api == nullptr) throw std::runtime_error("not ONNX Runtime " + std::to_string(ORT_API_VERSION) + ": " + file.getFullPathName().toStdString());
    Ort::InitApi(api);
    open = true;
}

} // namespace ssv4
