#pragma once
#include "spectrum.h"  // Afterglow - Brings in <cmath> for std::round; the formatter takes its frequency in Hz.
#include <cwchar>  // Standard C++ - C wide-character library; the current formatter calls no function from it.
#include <string>  // Standard C++ - wstring and to_wstring assemble the displayed number and SI suffix.

namespace glow {
// Format a positive nominal center in Hz. Keep one decimal below 10 scaled units,
// whole units above it, and promote rounded values at SI boundaries.
inline std::wstring frequencyLabel(float hz) {
    const float scale=hz>=999500 ? 1000000.0f : hz>=999.5f ? 1000.0f : 1.0f;
    const wchar_t* suffix=scale==1000000 ? L"M" : scale==1000 ? L"k" : L"";
    const float value=hz/scale;
    const int tenths=int(std::round(value*10));
    if(scale>1 && value<10 && tenths%10)
        return std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10)+suffix;
    return std::to_wstring(int(std::round(value)))+suffix;
}
}
