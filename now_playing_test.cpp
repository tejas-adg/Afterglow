#include "now_playing.h"

int main() {
    using namespace playing;
    if (useCandidate(false,0) || useCandidate(false,2) ||
        !useCandidate(false,1) || !useCandidate(true,2)) return 1;
    if (!displayTitle(L"Paused",false,0,0).empty() ||
        !displayTitle(L" \n",true,0,0).empty()) return 2;
    if (!displayTitle(L"Old",true,1,2).empty() ||
        displayTitle(L"Revised",true,2,2) != L"Revised") return 3;
    // DirectWrite measures and trims visually; keep every input character here.
    std::wstring longTitle(500,L'W');
    if (displayTitle(longTitle,true,2,2) != longTitle ||
        displayTitle(L"Line\nTwo",true,2,2) != L"Line Two") return 4;
}
