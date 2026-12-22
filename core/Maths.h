#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace swarmscape
{
struct Vec3
{
    float x = 0, y = 0, z = 0;
    Vec3 operator+ (Vec3 o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator- (Vec3 o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator* (float s) const { return { x * s, y * s, z * s }; }
    Vec3& operator+= (Vec3 o) { return *this = *this + o; }
    float length() const { return std::sqrt (x * x + y * y + z * z); }
    Vec3 unit() const { const float l = length(); return l > 1.0e-6f ? *this * (1.0f / l) : Vec3 {}; }
    Vec3 limited (float most) const { const float l = length(); return l > most ? *this * (most / l) : *this; }
};

// 2 to the power x, within 0.02% (a third of a cent): this runs several times per agent per sample.
inline float power2 (float x)
{
    const float whole = std::floor (x), f = x - whole;
    const float curve = 1.0f + f * (0.6951786f + f * (0.2261698f + f * 0.0786516f));
    const int32_t bits = ((int32_t) std::clamp (whole, -100.0f, 100.0f) + 127) << 23;
    float power;
    std::memcpy (&power, &bits, sizeof (power));
    return curve * power;
}

// Small seedable generator: the same seed gives the same world on any machine.
class Random
{
public:
    explicit Random (uint32_t seed = 1) : state (seed * 2654435761u + 1u) { if (state == 0) state = 1; }
    float next()                       { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return (float) (state >> 8) / 16777216.0f; }
    float range (float lo, float hi)   { return lo + (hi - lo) * next(); }
    int below (int n)                  { return std::min (n - 1, (int) (next() * (float) n)); }
    Vec3 inSphere()                    { return Vec3 { range (-1, 1), range (-1, 1), range (-1, 1) }.limited (1.0f); }
    uint32_t getState() const { return state; }
    void setState (uint32_t s) { state = s == 0 ? 1 : s; }
private:
    uint32_t state;
};
}
