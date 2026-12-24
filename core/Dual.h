// Dark Creatures core: forward-mode automatic differentiation.
//
// A Dual carries a signal value plus NT "tangents": the derivative of that value
// with respect to NT chosen knobs. Any DSP written against Dual instead of float
// produces, for free, the audio of "what each knob is doing" alongside the sound.
#pragma once
#include <cmath>

namespace darkcreatures {

constexpr int NT = 4; // tangent slots: 0 index, 1 feedback, 2 cutoff, 3 resonance

struct Dual {
    float v = 0.0f;
    float d[NT] = {0.0f, 0.0f, 0.0f, 0.0f};

    Dual() = default;
    Dual(float value) : v(value) {}

    // A knob with value `value` whose own derivative lives in slot `slot`, scaled by `seed`.
    static Dual knob(float value, int slot, float seed = 1.0f) {
        Dual r(value);
        r.d[slot] = seed;
        return r;
    }
};

inline Dual operator+(const Dual& a, const Dual& b) {
    Dual r(a.v + b.v);
    for (int i = 0; i < NT; ++i) r.d[i] = a.d[i] + b.d[i];
    return r;
}
inline Dual operator-(const Dual& a, const Dual& b) {
    Dual r(a.v - b.v);
    for (int i = 0; i < NT; ++i) r.d[i] = a.d[i] - b.d[i];
    return r;
}
inline Dual operator*(const Dual& a, const Dual& b) {
    Dual r(a.v * b.v);
    for (int i = 0; i < NT; ++i) r.d[i] = a.d[i] * b.v + a.v * b.d[i];
    return r;
}
inline Dual operator/(const Dual& a, const Dual& b) {
    const float inv = 1.0f / b.v;
    Dual r(a.v * inv);
    for (int i = 0; i < NT; ++i) r.d[i] = (a.d[i] - r.v * b.d[i]) * inv;
    return r;
}
inline Dual operator*(const Dual& a, float s) {
    Dual r(a.v * s);
    for (int i = 0; i < NT; ++i) r.d[i] = a.d[i] * s;
    return r;
}
inline Dual operator*(float s, const Dual& a) { return a * s; }
inline Dual operator+(const Dual& a, float s) { Dual r = a; r.v += s; return r; }
inline Dual operator+(float s, const Dual& a) { return a + s; }
inline Dual operator-(const Dual& a, float s) { Dual r = a; r.v -= s; return r; }
inline Dual operator-(float s, const Dual& a) {
    Dual r(s - a.v);
    for (int i = 0; i < NT; ++i) r.d[i] = -a.d[i];
    return r;
}

inline Dual sin(const Dual& a) {
    const float c = std::cos(a.v);
    Dual r(std::sin(a.v));
    for (int i = 0; i < NT; ++i) r.d[i] = c * a.d[i];
    return r;
}

inline float sin(float a) { return std::sin(a); }

// Helpers so templated DSP can read the plain value of either type.
inline float value(float a) { return a; }
inline float value(const Dual& a) { return a.v; }

} // namespace darkcreatures
