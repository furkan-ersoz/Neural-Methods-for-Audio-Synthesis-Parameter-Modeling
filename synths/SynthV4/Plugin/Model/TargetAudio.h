#pragma once
#include <vector>

namespace ssv4 {

struct PreparedTarget {
    std::vector<float> sound; // empty: the file is silent
    double skipped = 0;       // seconds cut from the start
};

// The sound the way the training clips are: at the model's rate, starting at once, cut or filled to `samples`, peak at
// `peakDb`. A clip that already is like that passes bit for bit.
PreparedTarget prepareTarget(const std::vector<float>& mono, double rate, double modelRate, int samples, double peakDb);

} // namespace ssv4
