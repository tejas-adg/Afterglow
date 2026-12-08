#pragma once
#include <cstdint>
#include <string>
#include <stop_token>

namespace playing {
// A playing current session wins even if other players are active. Without it,
// only a unique playing candidate is safe to display.
constexpr bool useCandidate(bool currentPlaying, unsigned playingCount) {
    return currentPlaying || playingCount == 1;
}
// Reject a reply invalidated during the read. Line separators become spaces
// so multiline player metadata can never displace the centered legend.
inline std::wstring displayTitle(std::wstring title, bool samePlayingSession,
                                 std::uint64_t before, std::uint64_t after) {
    if (!samePlayingSession || before != after) return {};
    for (auto& ch : title)
        if (ch < L' ' || ch == 0x85 || ch == 0x2028 || ch == 0x2029) ch = L' ';
    return title.find_first_not_of(L' ') == title.npos ? std::wstring{} : title;
}
void monitor(std::stop_token stop);
std::wstring latest();
}
