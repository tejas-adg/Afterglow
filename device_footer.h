#pragma once
#include <cwctype>      // Standard C++ - classify wide punctuation and whitespace.
#include <string>       // Standard C++ - own the completed footer line.
#include <string_view>  // Standard C++ - compare tokens without copying them.

namespace glow {
inline constexpr wchar_t footerSeparator[] = L" \u00b7 ";
// Format a display name locally. Fold ASCII case only for comparing our English
// descriptors. Exact token matches keep incidental letters in names like MPCore.
inline std::wstring deviceFooter(std::wstring_view name) {
    constexpr std::wstring_view descriptors[] = {
        L"pc", L"mac", L"laptop", L"desktop", L"notebook", L"workstation",
        L"tablet", L"macbook", L"macbookair", L"macbookpro", L"imac",
        L"imacpro", L"macmini", L"macpro", L"macstudio"
    };
    std::wstring token;
    for (size_t i = 0; i <= name.size(); ++i) {
        const wchar_t c = i < name.size() ? name[i] : L' ';
        if (std::iswspace(c) || std::iswpunct(c) || (c >= 0x2000 && c <= 0x206f)) {
            for (auto descriptor : descriptors)
                if (token == descriptor) return std::wstring(name);
            token.clear();
        } else {
            token.push_back(c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c);
        }
    }
    return std::wstring(name) + footerSeparator + L"Laptop";
}
}
