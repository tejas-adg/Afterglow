#pragma once
#include <algorithm>  // Standard C++ - clamp and max bound the gate and strong-bass hold time.
#include <cmath>  // Standard C++ - exp, expm1, log1p, tanh and trigonometry shape and damp motion.

namespace glow {
// Each instance owns the history of one oscillator. The ring supplies its bass
// envelope; each label supplies its own accent level. Sharing the algorithm gives
// them a related rebound while separate state lets each one settle independently.
struct RimFlex {
    float previousGate = 0;
    float displacement = 0;
    float quadrature = 0;
    float strongSeconds = 0;
    float phase = 0;

    // Advance this rim's motion by nonnegative seconds using the normalized bass envelope. Return a signed
    // fractional axis stretch. Positive changes in the 0.74-0.94 smooth gate excite a 3 Hz oscillator whose
    // amplitude decays as exp(-7*seconds). Its two components retain displacement and phase between paints.
    // Strong input accumulates up to 3 s; silence drains 1.6 s per second. After 160 ms of hold, log1p gives
    // diminishing gains and tanh bounds the boost. The ramp scales rebound gain toward 2.25 and mixes in a
    // 12 rad/s sustained flex. The renderer applies the final bound after adding directional pull.
    float update(float bass, float seconds) {
        const float t = std::clamp((bass - 0.74f) / 0.20f, 0.0f, 1.0f);
        const float gate = t*t*(3-2*t);
        // Brief dips drain the accumulated hold gradually; weak bass cannot build it.
        const float hold = std::clamp((gate-0.55f)/0.45f,0.0f,1.0f);
        strongSeconds = std::clamp(strongSeconds + seconds*(hold-1.6f*(1-hold)),0.0f,3.0f);
        const float duration = std::max(0.0f,strongSeconds-0.16f);
        // Round the first 40 ms after the grace period, then grow logarithmically.
        const float easedDuration = duration + 0.04f*std::expm1(-duration/0.04f);
        const float ramp = std::tanh(std::log1p(3.0f*easedDuration));
        const float gain = 1+1.25f*ramp;
        phase = std::fmod(phase+12.0f*seconds,6.2831853f);
        // A rising bass accent excites a fixed-axis oval, then friction settles it.
        quadrature += 0.023f * std::max(0.0f, gate - previousGate);
        previousGate = gate;
        const float angle = 18.85f * seconds; // Three visual cycles per second.
        const float decay = std::exp(-7.0f * seconds);
        const float c = decay * std::cos(angle), s = decay * std::sin(angle);
        const float next = c*displacement + s*quadrature;
        quadrature = c*quadrature - s*displacement;
        displacement = next;
        return gain*0.02f*std::tanh(displacement/0.02f) + 0.019f*ramp*std::sin(phase);
    }
};

// Return the next normalized radial envelope for a constant bass target over elapsedSeconds >= 0.
// The error shrinks by exp(-dt/tau), so splitting a time interval gives the same result for a fixed target.
// The 20 ms attack and 220 ms release are time constants (about 63% of the distance in one tau).
inline float ringMotion(float current, float bass, float elapsedSeconds) {
    constexpr float attackSeconds = 0.020f;  // Smaller values push outward sooner.
    constexpr float releaseSeconds = 0.220f; // Larger values prolong the return.
    const float tau = bass > current ? attackSeconds : releaseSeconds;
    return current + (bass - current) * -std::expm1(-elapsedSeconds / tau);
}
}
