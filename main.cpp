// Before distributing Afterglow over the internet: subscribe to Azure Artifact Signing Basic,
// set up a verified Public Trust profile, sign and timestamp the final Release EXE, verify it,
// and test with Smart App Control enabled.

// Afterglow | Reading map: from the speakers to one frame
//
// 1. Start at wWinMain. The window owns a capture worker; proc schedules paints.
//    The first paint can precede the first audio block. Band levels start at zero.
// 2. Follow listen into captureEndpoint. WASAPI lends us a packet of interleaved
//    channel samples. readSample decodes one channel; averaging makes one mono frame.
// 3. Open spectrum.h at Spectrum::measure. Each 2048-frame block becomes 48 levels.
//    The worker publishes them to bands. The paint thread reads the latest values.
// 4. In View::drawFrame, follow one index through its wedge, nominal frequency
//    label and local bounce. coupledTravel adds the other labels' radial influence.
//    Follow the lowest nine indices separately to see how bass shapes the pink rim.
//
#include <windows.h>  // Windows SDK - Win32 window, message loop, timer and icon APIs.
#include "resource.h"  // Afterglow - IDI_AFTERGLOW identifies the icon embedded in the executable.
#include <mmdeviceapi.h>  // Windows SDK - IMMDeviceEnumerator and IMMDevice locate the default playback endpoint.
#include <audioclient.h>  // Windows SDK - IAudioClient starts loopback capture; IAudioCaptureClient lends audio packets.
#include <ks.h>  // Windows SDK - Kernel-streaming declarations used by the media definitions in ksmedia.h.
#include <ksmedia.h>  // Windows SDK - PCM and IEEE-float subtype GUIDs identify the extensible audio format.
#include <d2d1.h>  // Windows SDK - Direct2D draws the elliptical rim and fills the curved wedge paths.
#include <dwrite.h>  // Windows SDK - DirectWrite creates the font format and cached label layouts.
#include "device_footer.h"  // Afterglow - format the local device line without repeating its family.
#include "frequency_label.h"  // Afterglow - frequencyLabel turns a center frequency into compact display text.
#include <wrl/client.h>  // Windows SDK - ComPtr releases owned COM interfaces when they go out of scope.
#include <shellapi.h>  // Windows SDK - CommandLineToArgvW splits the Windows command line for probe mode.
#include <atomic>  // Standard C++ - Atomic band levels and capture status pass between threads.
#include <chrono>  // Standard C++ - steady_clock measures frame time and packet timeouts.
#include <filesystem>  // Standard C++ - filesystem::path holds the probe output filename.
#include <fstream>  // Standard C++ - ofstream writes the probe results.
#include <memory>  // Standard C++ - unique_ptr releases WASAPI format and endpoint ID allocations through CoTaskMemFree.
#include <thread>  // Standard C++ - jthread owns the capture worker; sleep_for spaces polls and retries.
#include "spectrum.h"  // Afterglow - Spectrum transforms mono samples into Levels and supplies logarithmic band centers.
#include "ring_motion.h"  // Afterglow - ringMotion and RimFlex advance the envelopes and damped rebound.

using Microsoft::WRL::ComPtr;
using namespace std::chrono_literals;
namespace {
// This array is the thread boundary. The renderer needs the latest amplitude in
// each lane; independent atomic stores let capture continue during a paint.
std::array<std::atomic<float>,glow::Bands> bands{};
std::atomic<bool> connected{};
std::atomic<unsigned> captureRate{};
std::atomic<unsigned> frames{};
std::atomic<float> maxLevel{};
enum class Encoding { Float, PCM16, PCM24, PCM32, Unknown };

// Identify the sample storage in a WASAPI mix format, including extensible PCM and float subtypes.
// The caller supplies the complete format allocation returned by GetMixFormat. Unknown signals an unsupported layout.
Encoding encoding(const WAVEFORMATEX& fmt) {
    WORD tag=fmt.wFormatTag;
    if(tag==WAVE_FORMAT_EXTENSIBLE && fmt.cbSize>=22) {
        const auto& sub=reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(fmt).SubFormat;
        if(sub==KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) tag=WAVE_FORMAT_IEEE_FLOAT;
        else if(sub==KSDATAFORMAT_SUBTYPE_PCM) tag=WAVE_FORMAT_PCM;
    }
    if(tag==WAVE_FORMAT_IEEE_FLOAT && fmt.wBitsPerSample==32) return Encoding::Float;
    if(tag==WAVE_FORMAT_PCM) switch(fmt.wBitsPerSample) {
        case 16: return Encoding::PCM16; case 24: return Encoding::PCM24; case 32: return Encoding::PCM32;
    }
    return Encoding::Unknown;
}
// Decode one channel at p, which must contain a complete little-endian sample of the specified type.
// Signed PCM uses the negative full-scale magnitude as divisor. Finite float samples pass through unchanged.
// Nonfinite float and unknown encoding produce zero.
float readSample(const BYTE* p,Encoding type) {
    switch(type) {
        case Encoding::Float: {float x; memcpy(&x,p,4); return std::isfinite(x)?x:0;}
        case Encoding::PCM16: {int16_t x; memcpy(&x,p,2); return x/32768.0f;}
        case Encoding::PCM24: {int x=p[0]|(p[1]<<8)|(p[2]<<16); if(x&0x800000) x-=0x1000000; return x/8388608.0f;}
        case Encoding::PCM32: {int32_t x; memcpy(&x,p,4); return x/2147483648.0f;}
        default: return 0;
    }
}
// Run one shared loopback session on the default multimedia render endpoint using the worker's COM enumerator.
// Average interleaved channels per frame and accumulate consecutive mono samples across packet boundaries.
// Publish 48 independent atomic levels per complete 2048-sample block. A reader may see adjacent blocks mixed.
// Discard partial blocks on discontinuity or after 150 ms without packets. Return on stop, device change or failure.
void captureEndpoint(IMMDeviceEnumerator& devices,std::stop_token stop) {
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    if(FAILED(devices.GetDefaultAudioEndpoint(eRender,eMultimedia,&device)) ||
       FAILED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,
                                reinterpret_cast<void**>(client.GetAddressOf())))) return;
    WAVEFORMATEX* raw=nullptr;
    if(FAILED(client->GetMixFormat(&raw))) return;
    std::unique_ptr<WAVEFORMATEX,decltype(&CoTaskMemFree)> format(raw,&CoTaskMemFree);
    const auto type=encoding(*format);
    if(type==Encoding::Unknown || format->nChannels==0 || format->nSamplesPerSec<8000) return;
    if(FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,
                                 1000000,0,format.get(),nullptr)) ||
       FAILED(client->GetService(IID_PPV_ARGS(&capture))) || FAILED(client->Start())) return;
    captureRate=format->nSamplesPerSec;
    connected=true;
    glow::Spectrum spectrum;
    std::array<float,glow::N> input{};
    int used=0;
    const size_t stride=format->wBitsPerSample/8;
    auto lastPacket=std::chrono::steady_clock::now();
    auto nextCheck=lastPacket+1s;
    LPWSTR id=nullptr;
    device->GetId(&id);
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> deviceId(id,&CoTaskMemFree);
    bool valid=true;
    while(valid && !stop.stop_requested()) {
        UINT32 size=0;
        HRESULT result=S_OK;
        while(SUCCEEDED(result=capture->GetNextPacketSize(&size)) && size && !stop.stop_requested()) {
            BYTE* bytes=nullptr; UINT32 count=0; DWORD flags=0;
            if(FAILED(result=capture->GetBuffer(&bytes,&count,&flags,nullptr,nullptr))) break;
            // GetBuffer lends bytes through ReleaseBuffer. Only decoded mono values
            // survive the packet. A discontinuity starts a fresh FFT block so samples
            // from opposite sides of an audio gap do not meet inside the window.
            lastPacket=std::chrono::steady_clock::now();
            if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) used=0;
            for(UINT32 i=0;i<count;++i) {
                float sample=0;
                if(!(flags&AUDCLNT_BUFFERFLAGS_SILENT) && bytes) {
                    const auto* frame=bytes+size_t(i)*format->nBlockAlign;
                    for(WORD c=0;c<format->nChannels;++c) sample+=readSample(frame+c*stride,type);
                    sample/=format->nChannels;
                }
                input[used++]=sample;
                if(used==glow::N) {
                    const auto values=spectrum.measure(input,float(format->nSamplesPerSec));
                    for(int k=0;k<glow::Bands;++k) bands[k].store(values[k],std::memory_order_relaxed);
                    maxLevel.store(std::max(maxLevel.load(),*std::max_element(values.begin(),values.end())));
                    ++frames; used=0;
                }
            }
            if(FAILED(result=capture->ReleaseBuffer(count))) break;
        }
        if(FAILED(result)) break;
        const auto now=std::chrono::steady_clock::now();
        if(now-lastPacket>150ms) {for(auto& band:bands) band=0;used=0;}
        if(now>=nextCheck && deviceId) {
            ComPtr<IMMDevice> current;
            LPWSTR currentId=nullptr;
            if(FAILED(devices.GetDefaultAudioEndpoint(eRender,eMultimedia,&current)) ||
               FAILED(current->GetId(&currentId))) valid=false;
            else valid=wcscmp(deviceId.get(),currentId)==0;
            CoTaskMemFree(currentId);
            nextCheck=now+1s;
        }
        std::this_thread::sleep_for(8ms);
    }
    client->Stop();
}
// Own COM on the capture worker until the jthread requests stop. Each session uses the current endpoint.
// Clear published levels and connection status between sessions, then wait 200 ms before retrying.
// Release the enumerator before uninitializing COM.
void listen(std::stop_token stop) {
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
    {
        ComPtr<IMMDeviceEnumerator> devices;
        if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))) {
            while(!stop.stop_requested()) {
                captureEndpoint(*devices.Get(),stop);
                connected=false;
                for(auto& band:bands) band=0;
                if(!stop.stop_requested()) std::this_thread::sleep_for(200ms);
            }
        }
    }
    CoUninitialize();
}

// Local coordinates are in DIPs so Direct2D flattens the curves at display scale.
// Build one closed Direct2D fill path using positive side length and base half-width in DIPs.
// Level is this band's smoothed value in [0,1]. The shoulder spans 48% of the base width.
// Its crown rises by width * level * (0.45 + 0.40 * level). Projecting the first handle along the side
// and mirroring the final handles gives tangent continuity at both shoulders and the crest. Zero is flat.
// Return an owning geometry pointer, or an empty pointer if creating or closing the path fails.
ComPtr<ID2D1PathGeometry> wedgeOutline(ID2D1Factory* factory, float length, float width, float level) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return {};
    const float shoulder=0.48f*width;
    const float rise=width*level*(0.45f+0.40f*level);
    const float crest=length+rise;
    const float lead=0.52f*rise;
    const float inset=lead*(width-shoulder)/length;
    const float handle=shoulder*(0.64f-0.14f*level);
    sink->BeginFigure({0,-width},D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine({length,-shoulder});
    if(level>0) {
        // The first handle follows the side. Mirrored crest handles share a tangent.
        sink->AddBezier({{length+lead,-shoulder+inset},{crest,-handle},{crest,0}});
        sink->AddBezier({{crest,handle},{length+lead,shoulder-inset},{length,shoulder}});
    } else {
        sink->AddLine({length,shoulder});
    }
    sink->AddLine({0,width});
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if(FAILED(sink->Close())) return {};
    return path;
}

// Round an on-disk byte count to one decimal in binary kibibytes (1024 bytes).
std::wstring compactSize(std::uintmax_t bytes) {
    const auto tenths=(bytes/1024)*10+((bytes%1024)*10+512)/1024;
    return std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10)+L" KiB";
}

// Read the executing image's file length once, using its full Windows module path.
// An unavailable or truncated path displays a dash. Debug symbols are separate files.
std::wstring executableSize() {
    std::wstring path(32768,L'\0');
    const DWORD count=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if(!count || count>=path.size()) return L"\u2014";
    path.resize(count);
    std::error_code error;
    const auto bytes=std::filesystem::file_size(path,error);
    return error ? L"\u2014" : compactSize(bytes);
}

// Assemble the three local display lines. CMake stamps the matching main.cpp size.
// The machine name lives only in the UI; Laptop supplies a placeholder when the name lacks a family descriptor.
std::wstring footerText() {
    wchar_t machine[MAX_COMPUTERNAME_LENGTH+1]{};
    DWORD count=MAX_COMPUTERNAME_LENGTH+1;
    const bool named=GetComputerNameW(machine,&count)!=FALSE;
    return L"main.cpp "+compactSize(AFTERGLOW_SOURCE_BYTES)+L" \u00b7 "+AFTERGLOW_CONFIG+L" "+
           executableSize()+L"\nv0.0.9\n"+glow::deviceFooter(named ? machine : L"Computer");
}

struct View {
    // Doubled angles identify an axis equally from either end of the ring.
    std::complex<float> pull{};
    // Update the stored oval axis from smoothed bands and nonnegative elapsed seconds.
    // Smoothstep weights rise between 0.82 and 0.98. Sum vectors at twice each wedge angle so opposite
    // wedges reinforce while orthogonal wedges cancel. Dividing by max(1,total weight) limits stretch
    // to 1.75% and preserves weak onsets. Ease both components with a 120 ms time constant.
    void updatePull(float seconds) {
        std::complex<float> sum{};
        float weight=0;
        for(int i=0;i<glow::Bands;++i) {
            const float t=std::clamp((smoothed[i]-0.82f)/0.16f,0.0f,1.0f);
            const float w=t*t*(3-2*t);
            const float angle=std::numbers::pi_v<float>*(4.0f*i/glow::Bands-1);
            sum+=std::polar(w,angle);
            weight+=w;
        }
        const auto desired=sum*(0.0175f/std::max(1.0f,weight));
        pull+=(desired-pull)*-std::expm1(-seconds/0.12f);
    }
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1HwndRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteFactory> textFactory;
    std::wstring footer;
    ComPtr<IDWriteTextFormat> footerFormat;
    ComPtr<IDWriteTextLayout> footerLayout;
    float footerWidth{};

    // Lay out the footer at the legend's 14-unit heading size. Convert available DIPs
    // to layout units for wrapping and measure the block before anchoring its bottom.
    void drawFooter(ID2D1RenderTarget* canvas,D2D1_SIZE_F size,float legendScale) {
        if(!textFactory && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(textFactory.GetAddressOf())))) return;
        if(!footerFormat && FAILED(textFactory->CreateTextFormat(L"Bahnschrift Condensed",nullptr,
                DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
                14,L"en-US",&footerFormat))) return;
        const float margin=std::clamp(size.height*0.022f,10.f,24.f);
        const float width=(size.width-2*margin)/legendScale;
        if(width<=0) return;
        if(footer.empty()) footer=footerText();
        if(!footerLayout || width!=footerWidth) {
            footerLayout.Reset();
            if(FAILED(textFactory->CreateTextLayout(footer.c_str(),static_cast<UINT32>(footer.size()),
                    footerFormat.Get(),width,4096,&footerLayout))) return;
            footerWidth=width;
        }
        DWRITE_TEXT_METRICS metrics{};
        if(FAILED(footerLayout->GetMetrics(&metrics))) return;
        canvas->SetTransform(D2D1::Matrix3x2F(legendScale,0,0,legendScale,margin,
                size.height-margin-metrics.height*legendScale));
        brush->SetColor(D2D1::ColorF(0.70f,0.65f,0.75f,0.54f));
        canvas->DrawTextLayout({0,0},footerLayout.Get(),brush.Get());
    }
    std::array<ComPtr<IDWriteTextLayout>,glow::Bands+1> labels{};
    unsigned labelRate{};
    // Build upright text layouts from the current mix rate in Hz. Slot Bands holds
    // the two-line Hertz legend. Build in a temporary array so a failed layout
    // leaves the previous complete cache available until the next paint.
    // A zero rate means capture has yet to supply a format. Retry on resource failure.
    void prepareLabels(unsigned rate) {
        if(!rate || labelRate==rate) return;
        if(!textFactory && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(textFactory.GetAddressOf())))) return;
        ComPtr<IDWriteTextFormat> format;
        if(FAILED(textFactory->CreateTextFormat(L"Bahnschrift Condensed",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,12,L"en-US",&format))) return;
        format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        decltype(labels) next;
        for(int i=0;i<=glow::Bands;++i) {
            auto text=i==glow::Bands ? std::wstring(L"Hertz\n(Hz)") :
                glow::frequencyLabel(glow::bandCenterHz(i,float(rate)));
            if(FAILED(textFactory->CreateTextLayout(text.c_str(),UINT32(text.size()),format.Get(),
                    60,i==glow::Bands ? 40.0f : 24.0f,&next[i]))) return;
            if(i==glow::Bands && FAILED(next[i]->SetFontSize(14.0f,{0,5}))) return;
        }
        labels=std::move(next);
        labelRate=rate;
    }
    // Draw a cached label upright at (x,y) in DIPs. Scale the layout around its center.
    // Opacity supplies the local activity cue. The next draw sets its own transform.
    void drawLabel(ID2D1RenderTarget* canvas,int i,float x,float y,float font,float opacity) {
        if(!labels[i]) return;
        const float scale=font/12;
        canvas->SetTransform(D2D1::Matrix3x2F(scale,0,0,scale,x,y));
        brush->SetColor(D2D1::ColorF(0.70f,0.65f,0.75f,opacity));
        canvas->DrawTextLayout({-30,i==glow::Bands ? -20.0f : -12.0f},labels[i].Get(),brush.Get());
    }
    glow::Levels smoothed{};
    float ringLevel = 0;
    glow::RimFlex rimFlex;
    glow::Levels labelEnvelope{};
    std::array<glow::RimFlex,glow::Bands> labelFlex{};
    // A 1-DIP source contributes 0.75 DIP one place away, then 0.5625 DIP two places away.
    // Circular distance 24 is the unique opposite label. Each weight is 75% of the preceding hop.
    const std::array<float,glow::Bands/2+1> hopGain=[] {
        std::array<float,glow::Bands/2+1> gain{1};
        for(size_t hop=1;hop<gain.size();++hop) gain[hop]=0.75f*gain[hop-1];
        return gain;
    }();
    // Add uncoupled source displacements (DIPs) around the loop. Keep the receiving
    // label's own motion; remote input uses a linear first 80% of available headroom,
    // then an odd, direction-specific tanh knee approaching the existing travel bound.
    float coupledTravel(int band,const glow::Levels& local,float inward,float outward) const {
        // local contains signed source travel before coupling. Taking every input
        // from that same array prevents feedback and makes draw order irrelevant.
        // Modulo indexing joins the highest and lowest frequencies at the seam.
        float tug=0;
        for(int hop=1;hop<glow::Bands/2;++hop)
            tug+=hopGain[hop]*(local[(band+hop)%glow::Bands]+local[(band+glow::Bands-hop)%glow::Bands]);
        tug+=hopGain.back()*local[(band+glow::Bands/2)%glow::Bands];
        const float own=std::clamp(local[band],-inward,outward);
        // Several simultaneous peaks can pull the same glyph. Give its own bounce
        // first claim on the available space and compress the summed pull smoothly.
        const float room=tug>=0 ? outward-own : inward+own;
        const float knee=0.8f*room;
        if(std::abs(tug)<=knee || room<=0) return room<=0 ? own : own+tug;
        const float tail=room-knee;
        return own+std::copysign(knee+tail*std::tanh((std::abs(tug)-knee)/tail),tug);
    }
    // Advance one band's envelope and oscillator by seconds. Return uncoupled
    // radial travel in DIPs from its smoothed level [0,1], resting radius and font
    // size in DIPs. Positive travel is outward along the label's fixed angle.
    float labelTravel(int band,float radius,float font,float level,float seconds) {
        float& envelope=labelEnvelope[band];
        envelope=glow::ringMotion(envelope,level,seconds);
        // Lower the local strong-accent threshold while keeping the same damped
        // oscillator. Interpolate signed radial excursions in DIPs: the prior
        // marker used 4 em times flex; the rim uses its swollen radius times
        // flex, capped at 4%. Use this band's envelope for that reference radius.
        const float accent=std::clamp((envelope-0.35f)/0.40f,0.0f,1.0f);
        const float flex=labelFlex[band].update(accent,seconds);
        const float previousTravel=4.0f*font*flex;
        const float ringTravel=radius*(1.0f+0.03f*envelope)*std::clamp(flex,-0.04f,0.04f);
        return font*0.32f*envelope+std::lerp(previousTravel,ringTravel,0.75f);
    }
    std::chrono::steady_clock::time_point lastPaint = std::chrono::steady_clock::now();
    // Paint one frame into hwnd on the UI thread. Allocate Direct2D resources lazily and release target-owned
    // resources on device loss. Each paint moves wedge levels 39% toward a rising reading or 13% toward a falling one.
    // The largest raw value among bands 0-8 drives up to 3% radial swell. The smoothed bass maximum shades the glow.
    // Add signed woofer flex to the doubled-angle pull, cap stretch at 4%, and halve its phase for the ellipse axis.
    // Intersect each wedge ray with that ellipse, then add the original 4-DIP gap before drawing its filled outline.
    void paint(HWND hwnd) {
        RECT rect{};GetClientRect(hwnd,&rect);
        if(rect.right<=0 || rect.bottom<=0) return;
        if(!factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()))) return;
        if(!target && (FAILED(factory->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(rect.right,rect.bottom)),&target)) ||
            FAILED(target->CreateSolidColorBrush(D2D1::ColorF(1.0f,1.0f,1.0f),&brush)))) { target.Reset(); return; }
        if(drawFrame(target.Get())==D2DERR_RECREATE_TARGET) {brush.Reset();target.Reset();}
    }
    // Draw the scene in target DIPs, using the same path for the HWND and offscreen checks.
    // Return EndDraw's device status to the owning caller.
    HRESULT drawFrame(ID2D1RenderTarget* canvas) {
        const auto s=canvas->GetSize();
        prepareLabels(captureRate.load());
        const auto center=D2D1::Point2F(s.width*0.5f,s.height*0.5f);
        const float span=std::min(s.width,s.height), radius=span*0.26f;
        float bass=0;
        float rawBass=0;
        for(int i=0;i<glow::Bands;++i) {
            const float level=bands[i].load(std::memory_order_relaxed);
            smoothed[i]+=(level-smoothed[i])*(level>smoothed[i]?0.39f:0.13f);
            if(i<9) {
                bass=std::max(bass,smoothed[i]);
                rawBass=std::max(rawBass,level);
            }
        }
        canvas->BeginDraw();
        canvas->Clear(D2D1::ColorF(0.026f,0.015f,0.064f));
        const auto now=std::chrono::steady_clock::now();
        const float seconds=std::chrono::duration<float>(now-lastPaint).count();
        ringLevel=glow::ringMotion(ringLevel,rawBass,seconds);
        lastPaint=now;
        const float r=radius*(1.0f+0.03f*ringLevel); // Full bass adds 3% to the resting radius.
        const float flex=rimFlex.update(ringLevel,seconds);
        updatePull(seconds);
        const auto combined=pull+flex;
        const float stretch=std::min(0.04f,std::abs(combined));
        const float angle=0.5f*std::arg(combined);
        const float axisX=std::cos(angle), axisY=std::sin(angle);
        const float rx=r*(1+stretch), ry=r*(1-stretch);
        const auto rim=D2D1::Ellipse(center,rx,ry);
        canvas->SetTransform(D2D1::Matrix3x2F::Rotation(angle*180/std::numbers::pi_v<float>,center));
        for(int layer=6;layer>=1;--layer) {
            brush->SetColor(D2D1::ColorF(0.92f,0.31f,0.86f,0.018f+0.02f*bass));
            canvas->DrawEllipse(rim,brush.Get(),float(layer*6));
        }
        brush->SetColor(D2D1::ColorF(1.0f,0.53f,0.76f,0.58f));
        canvas->DrawEllipse(rim,brush.Get(),1.8f);
        // Compute all uncoupled displacements before applying circular weights.
        const float font=std::min(12.0f,radius*0.035f);
        // A maximally contracted rim has radius 0.96 times its swollen radius.
        // Use the smaller resting reference here, then reserve 2.75 em + 3 DIPs
        // for glyph extents and travel even on the narrow side of a tilted oval.
        const float anchor=0.96f*radius-font*2.75f-3.0f;
        glow::Levels local{};
        for(int i=0;i<glow::Bands;++i) {
            local[i]=labelTravel(i,radius,font,smoothed[i],seconds);
        }
        // Limit combined travel to the original excursion budget, even on coincident peaks.
        const float flexLimit=0.064f*font+0.75f*radius*1.03f*0.04f;
        for(int i=0;i<glow::Bands;++i) {
            const float t=float(i)/glow::Bands, a=2*std::numbers::pi_v<float>*t-1.5707963f;
            const float x=std::cos(a), y=std::sin(a), v=smoothed[i], d=span*(0.008f+0.16f*v*v);
            // Resolve the unit ray in the ellipse's own axes. Substitution in
            // (X/rx)^2 + (Y/ry)^2 = 1 gives the rim distance along that ray.
            const float along=x*axisX+y*axisY, across=y*axisX-x*axisY;
            const float base=1.0f/std::hypot(along/rx,across/ry)+4;
            const float halfWidth=0.8f*base*std::tan(std::numbers::pi_v<float>/glow::Bands);
            canvas->SetTransform(D2D1::Matrix3x2F(x,y,-y,x,
                                                  center.x+base*x,center.y+base*y));
            brush->SetColor(D2D1::ColorF(1.0f,0.35f+0.38f*(1-t),0.24f+0.69f*t,0.15f+0.65f*v));
            auto outline=wedgeOutline(factory.Get(),d,halfWidth,v);
            if(outline) canvas->FillGeometry(outline.Get(),brush.Get());
            // Scale with the resting radius so text stays stable as the rim flexes.
            // All 48 tracks leave room for upright text at the top and bottom.
            const float markerRadius=anchor+coupledTravel(i,local,flexLimit,flexLimit+0.32f*font);
            drawLabel(canvas,i,center.x+markerRadius*x,center.y+markerRadius*y,font,0.73f+0.14f*v);

        }
        drawLabel(canvas,glow::Bands,center.x,center.y,std::clamp(radius*0.035f,9.0f,12.0f),0.64f);
        drawFooter(canvas,s,std::clamp(radius*0.035f,9.0f,12.0f)/12.0f);
        canvas->SetTransform(D2D1::Matrix3x2F::Identity());
        return canvas->EndDraw();
    }
} view;

// Dispatch Win32 messages for this window. A 16 ms timer invalidates the client area; WM_PAINT draws it.
// Resize the existing render target when possible and post quit on destruction. Return zero for handled
// messages and forward the remaining arguments and result through DefWindowProcW.
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
        case WM_CREATE: SetTimer(hwnd,1,16,nullptr); return 0;
        case WM_TIMER: InvalidateRect(hwnd,nullptr,FALSE); return 0;
        case WM_SIZE:
            if(view.target && w!=SIZE_MINIMIZED &&
               FAILED(view.target->Resize(D2D1::SizeU(LOWORD(l),HIWORD(l))))) {view.brush.Reset();view.target.Reset();}
            return 0;
        case WM_PAINT: {PAINTSTRUCT ps{};BeginPaint(hwnd,&ps);view.paint(hwnd);EndPaint(hwnd,&ps);return 0;}
        case WM_DESTROY: KillTimer(hwnd,1);PostQuitMessage(0);return 0;
        default: return DefWindowProcW(hwnd,msg,w,l);
    }
}
}

// Start either the interactive window or a three-second --probe FILE run. The GUI uses instance to register
// its class and show for initial visibility. It starts the capture jthread before entering message dispatch.
// Probe writes connection state, completed block count and peak level, returning zero for an active session
// with at least one block and peak above 0.01. GUI setup failure returns one. Worker destruction requests stop and joins.
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    int argc=0;
    auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv && argc==3 && wcscmp(argv[1],L"--probe")==0) {
        std::filesystem::path file=argv[2];
        LocalFree(argv);
        std::jthread worker(listen);
        std::this_thread::sleep_for(3s);
        const auto n=frames.load(); const auto peak=maxLevel.load();
        std::ofstream output(file);
        output<<"endpoint_connected="<<connected.load()<<" spectrum_frames="<<n<<" peak="<<peak<<"\n";
        return connected.load() && n>0 && peak>0.01f?0:1;
    }
    if(argv) LocalFree(argv);
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);
    wc.hIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_AFTERGLOW),IMAGE_ICON,
        GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED));
    wc.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_AFTERGLOW),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=L"Afterglow";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    if(!RegisterClassExW(&wc)) return 1;
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"Afterglow | System audio",WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT,CW_USEDEFAULT,900,700,nullptr,nullptr,instance,nullptr);
    if(!hwnd) return 1;
    std::jthread worker(listen);
    ShowWindow(hwnd,show);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
