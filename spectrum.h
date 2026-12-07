#pragma once
#include <algorithm>  // Standard C++ - clamp, min and max bound FFT bins, peaks and displayed levels.
#include <array>  // Standard C++ - array stores fixed-size FFT bins, window coefficients and band levels.
#include <complex>  // Standard C++ - complex and polar represent FFT bins and butterfly rotations.
#include <cmath>  // Standard C++ - cos tapers the Hann window; pow, sqrt, ceil and log10 map frequencies and amplitudes.
#include <numbers>  // Standard C++ - pi_v<float> supplies pi for the Hann window and FFT phase.

namespace glow {
constexpr int N=2048, Bands=48;
using Levels=std::array<float,Bands>;
// Continuous FFT band boundary in Hz for edge 0..Bands and a supported capture rate in Hz.
inline float bandEdgeHz(int edge,float rate) {
    return 45.0f*std::pow(std::min(16000.0f,rate*0.49f)/45.0f,float(edge)/Bands);
}
// Geometric mean of adjacent nominal edges, before FFT bin quantization.
inline float bandCenterHz(int band,float rate) {
    return std::sqrt(bandEdgeHz(band,rate)*bandEdgeHz(band+1,rate));
}
struct Spectrum {
    std::array<std::complex<float>,N> bins{};
    std::array<float,N> window{};
    // Precompute the symmetric Hann window for the lifetime of this analyzer. Its coefficients taper both
    // ends of a block to zero, reducing leakage when the captured waveform does not repeat at the boundary.
    Spectrum() {
        for(int i=0;i<N;++i) window[i]=0.5f-0.5f*std::cos(2*std::numbers::pi_v<float>*i/(N-1));
    }
    // The bin spacing is rate/N Hz (23.4375 Hz at 48 kHz). The nominal label sits
    // halfway between its edges in log frequency: sqrt(low*high). A narrow bass
    // band can share a discrete bin with its neighbor. The display uses peak
    // magnitude, so wider treble bands do not get louder simply by summing more bins.
    // Transform N consecutive mono samples at rate Hz into 48 display levels in [0,1]. Reuses bins as scratch;
    // use a separate Spectrum per concurrent caller. N=2048 is a power of two: bit-reversed input and iterative
    // radix-2 butterflies produce the forward FFT. For positive bins, 4/N approximately compensates for the
    // one-sided spectrum and Hann amplitude loss. Each band takes its largest bin magnitude. The display maps
    // 20*log10(amplitude) from -72 to -8 dB onto [0,1] and clamps either end.
    Levels measure(const std::array<float,N>& samples, float rate) {
        for(int i=0,j=0;i<N;++i) {
            bins[j]=samples[i]*window[i];
            int bit=N/2;
            for(;bit && (j&bit);bit>>=1) j^=bit;
            j^=bit;
        }
        for(int n=2;n<=N;n*=2) {
            const auto step=std::polar(1.0f,-2*std::numbers::pi_v<float>/n);
            for(int i=0;i<N;i+=n) {
                std::complex<float> w{1,0};
                for(int j=0;j<n/2;++j) {
                    auto a=bins[i+j], b=w*bins[i+j+n/2];
                    bins[i+j]=a+b; bins[i+j+n/2]=a-b; w*=step;
                }
            }
        }
        Levels levels{};
        for(int band=0;band<Bands;++band) {
            // Map boundary b (0 through Bands) to a fractional FFT bin. Equal ratios span 45 Hz to
            // min(16 kHz,0.49*rate); ceil selects integer bounds and the clamp keeps at least one bin per band.
            const auto edge=[&](int b){return bandEdgeHz(b,rate)*N/rate;};
            int a=std::clamp(int(std::ceil(edge(band))),1,N/2-1);
            int b=std::clamp(int(std::ceil(edge(band+1))),a+1,N/2);
            float peak=0;
            for(int k=a;k<b;++k) peak=std::max(peak,std::abs(bins[k])*4/N);
            levels[band]=std::clamp((20*std::log10(std::max(peak,1e-7f))+72)/64,0.0f,1.0f);
        }
        return levels;
    }
};
}
