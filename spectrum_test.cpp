#include "device_footer.h"  // Afterglow - verify the local-only footer formatter with invented names.
#include "spectrum.h"  // Afterglow - Spectrum transforms mono samples into Levels and supplies logarithmic band centers.
#include "frequency_label.h"  // Afterglow - frequencyLabel turns a center frequency into compact display text.
#include "ring_motion.h"  // Afterglow - ringMotion and RimFlex advance the envelopes and damped rebound.
#include <iostream>  // Standard C++ - cout prints synthetic test measurements.
// Exercise real motion and spectrum routines with synthetic levels and samples; requires no audio device.
// Print measured responses and return zero on success. Failures 1-2 cover silence/tone analysis, 3 covers
// envelope timing, and 4-6 cover quiet gating, kick rebound and sustained flex/cooldown respectively.
int main() {
    // Exercise the exact display line, including punctuation and original casing.
    const struct { const wchar_t* name; const wchar_t* expected; } cases[] = {
        {L"DEMO-LAPTOP", L"DEMO-LAPTOP"}, {L"Studio_PC", L"Studio_PC"},
        {L"Robin\u2019s MacBook Pro", L"Robin\u2019s MacBook Pro"},
        {L"a.MacBookAir", L"a.MacBookAir"}, {L"MacBookPro", L"MacBookPro"},
        {L"MacMini", L"MacMini"}, {L"iMac", L"iMac"}, {L"mixed-mAc", L"mixed-mAc"},
        {L"MPCore", L"MPCore \u00b7 Laptop"}, {L"Capcom", L"Capcom \u00b7 Laptop"},
        {L"Orchid", L"Orchid \u00b7 Laptop"}, {L"Computer", L"Computer \u00b7 Laptop"}
    };
    for (const auto& example : cases)
        if (glow::deviceFooter(example.name) != example.expected) {
            std::wcerr << L"Footer formatting failed for fixture " << example.name << L'\n';
            return 1;
        }
    glow::RimFlex flex;
    for(float level : {0.0f, 0.45f, 0.74f})
        if(flex.update(level, 0.016f) != 0) return 4;
    float peak=0, rebound=0, settled=0;
    for(int frame=0; frame<90; ++frame) {
        settled=flex.update(frame<6 ? 1.0f : 0.0f, 1.0f/60);
        peak=std::max(peak,settled);
        rebound=std::min(rebound,settled);
    }
    std::cout << "Rim flex peak, rebound, settled: " << peak << ", " << rebound << ", " << settled << "\n";
    if(!(peak>0.005f && peak<=0.02f && rebound<0 && std::abs(settled)<0.00001f)) return 5;
    glow::RimFlex held;
    float early=0, middle=0, late=0;
    for(int frame=0;frame<240;++frame) {
        const float motion=std::abs(held.update(frame==90 ? 0.0f : 1.0f,1.0f/60));
        if(frame>=30 && frame<60) early=std::max(early,motion);
        if(frame>=60 && frame<90) middle=std::max(middle,motion);
        if(frame>=180) late=std::max(late,motion);
    }
    for(int frame=0;frame<240;++frame) settled=held.update(0,1.0f/60);
    std::cout<<"Held bass early/middle/late peaks and cooldown: "<<early<<", "<<middle<<", "<<late<<", "<<settled<<"\n";
    if(!(early<middle && middle<late && late>0.018f && std::abs(settled)<0.00001f)) return 6;
    const float rise = glow::ringMotion(0, 1, 0.050f);
    const float decay = glow::ringMotion(rise, 0, 0.050f);
    const float tail = glow::ringMotion(decay, 0, 0.500f);
    const float halfStep = glow::ringMotion(rise, 0, 0.025f);
    const float twoSteps = glow::ringMotion(halfStep, 0, 0.025f);
    std::cout << "Ring after 50 ms bass, 50 ms quiet, 550 ms quiet: "
              << rise << ", " << decay << ", " << tail << "\n";
    if (!(rise > 0.9f && rise <= 1 && decay > 0.7f && decay < rise &&
          tail > 0 && tail < 0.1f && std::abs(twoSteps - decay) < 0.00001f)) return 3;
    for(float rate:{8000.0f,22050.0f,48000.0f,96000.0f}) {
        for(int i=0;i<glow::Bands;++i) {
            const float lo=glow::bandEdgeHz(i,rate), hi=glow::bandEdgeHz(i+1,rate);
            const float mid=glow::bandCenterHz(i,rate);
            if(!(lo<mid && mid<hi && std::abs(mid/lo-hi/mid)<0.00001f)) return 7;
        }
    }
    if(glow::frequencyLabel(63)!=L"63" || glow::frequencyLabel(1000)!=L"1k" ||
       glow::frequencyLabel(2499)!=L"2.5k" || glow::frequencyLabel(1000000)!=L"1M") return 8;
    glow::Spectrum spectrum;
    std::array<float,glow::N> signal{};
    for(float v:spectrum.measure(signal,48000)) if(v!=0) return 1;
    for(int i=0;i<glow::N;++i)
        signal[i]=0.25f*std::sin(2*std::numbers::pi_v<float>*1000*i/48000);
    const auto levels=spectrum.measure(signal,48000);
    const auto strongest=std::max_element(levels.begin(),levels.end());
    const auto index=strongest-levels.begin();
    std::cout<<"1 kHz peak: band "<<index<<", strength "<<*strongest<<"\n";
    return (index>=24 && index<=26 && *strongest>0.8f && levels.front()<0.1f)?0:2;
}
