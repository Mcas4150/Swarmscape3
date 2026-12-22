#pragma once
#include "SoundBank.h"
#include <complex>
#include <utility>

// What a sound is like, as numbers, and how to lay a set of sounds out so that similar ones are neighbours.
// Used when sounds are loaded or caught, never on the audio thread, so it may allocate.
namespace swarmscape::timbre
{
static constexpr int frame = 1024, hop = 256, numMels = 26, numCoefficients = 12;
static constexpr float framesPerSecond = SoundBank::sampleRate / (float) hop;

inline void fft (std::vector<std::complex<float>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto turn = std::polar (1.0f, -6.2831853f / (float) len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<float> w (1.0f);
            for (size_t k = 0; k < len / 2; ++k, w *= turn)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

// One short moment of a sound.
struct Moment
{
    float db = -120;      // level
    float change = 0;     // how much new energy arrived since the previous moment, over all frequencies
    float hz = 0;         // the frequency with half the power below it: robust against hiss
    float width = 0;      // octaves between the frequencies with a tenth and nine tenths of the power below them: the same at any pitch
    float noisiness = 0;  // spectral flatness, 0 a tone, 1 noise
    std::array<float, numCoefficients> colour {}; // MFCCs 1..12: the shape of the spectrum, without its loudness
};

inline std::vector<Moment> analyse (const std::vector<float>& x)
{
    std::vector<Moment> out;
    std::vector<std::complex<float>> f ((size_t) frame);
    const size_t bins = (size_t) frame / 2, low = 2; // skip rumble below about 90 Hz
    std::vector<float> power (bins), before (bins, 0.0f);

    // Triangular bands, evenly spaced on the mel scale from 90 Hz to 14 kHz.
    const auto mel = [] (float hz) { return 1127.0f * std::log (1.0f + hz / 700.0f); };
    std::array<float, numMels + 2> edge {};
    for (size_t i = 0; i < edge.size(); ++i)
        edge[i] = 700.0f * (std::exp ((mel (90.0f) + (mel (14000.0f) - mel (90.0f)) * (float) i / (float) (numMels + 1)) / 1127.0f) - 1.0f) * (float) frame / SoundBank::sampleRate;

    for (size_t at = 0; at + (size_t) frame <= x.size(); at += (size_t) hop)
    {
        for (size_t i = 0; i < (size_t) frame; ++i)
            f[i] = x[at + i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) frame));
        fft (f);

        Moment m;
        float total = 1.0e-12f, logs = 0;
        for (size_t i = low; i < bins; ++i)
        {
            power[i] = std::norm (f[i]) / (float) (frame * frame) * 16.0f;
            total += power[i];
            logs += std::log (power[i] + 1.0e-12f);
            const float loud = std::log1p (3000.0f * std::sqrt (power[i]));
            m.change += std::max (0.0f, loud - before[i]);
            before[i] = loud;
        }
        const auto below = [&] (float share)
        {
            float sum = 0;
            for (size_t i = low; i < bins; ++i)
                if ((sum += power[i]) >= share * total) return ((float) i + 0.5f) * SoundBank::sampleRate / (float) frame;
            return SoundBank::sampleRate * 0.5f;
        };
        m.hz = below (0.5f);
        m.width = std::log2 (below (0.9f) / below (0.1f));
        const float count = (float) (bins - low);
        m.noisiness = std::min (1.0f, std::exp (logs / count) / (total / count));
        m.db = 10.0f * std::log10 (total);

        std::array<float, numMels> bands {};
        for (size_t b = 0; b < bands.size(); ++b)
        {
            float e = 0;
            for (size_t i = (size_t) std::max (2.0f, std::ceil (edge[b])); i < bins && (float) i < edge[b + 2]; ++i)
                e += power[i] * ((float) i < edge[b + 1] ? ((float) i - edge[b]) / (edge[b + 1] - edge[b]) : (edge[b + 2] - (float) i) / (edge[b + 2] - edge[b + 1]));
            bands[b] = std::log (e + 1.0e-5f * total); // relative floor: how quiet the recording is must not matter
        }
        for (size_t c = 0; c < m.colour.size(); ++c)
            for (size_t b = 0; b < bands.size(); ++b)
                m.colour[c] += bands[b] * std::cos (3.14159265f * (float) (c + 1) * ((float) b + 0.5f) / (float) numMels) / (float) numMels;
        out.push_back (m);
    }
    return out;
}

// A whole sound: its average colour, how much the colour moves, height, noisiness, movement, width and roughness.
struct Description
{
    static constexpr int octave = 2 * numCoefficients, noisiness = octave + 1, movement = octave + 2, width = octave + 3, roughness = octave + 4, size = octave + 5;
    std::array<float, (size_t) size> value {};
    float operator[] (int i) const { return value[(size_t) i]; }
    float hz() const { return std::exp2 (value[octave]); }
};

inline Description describe (const std::vector<float>& samples)
{
    Description d;
    std::array<float, Description::size> square {};
    float weight = 1.0e-9f;
    const auto moments = analyse (samples);
    for (const auto& m : moments)
    {
        const float w = std::pow (10.0f, m.db * 0.05f), octave = std::log2 (std::max (50.0f, m.hz));
        weight += w;
        for (size_t c = 0; c < (size_t) numCoefficients; ++c) { d.value[c] += w * m.colour[c]; square[c] += w * m.colour[c] * m.colour[c]; }
        d.value[Description::octave] += w * octave;
        square[Description::octave] += w * octave * octave;
        d.value[Description::noisiness] += w * std::sqrt (m.noisiness);
        d.value[Description::width] += w * m.width;
    }
    for (auto& v : d.value) v /= weight;
    const auto spread = [&] (size_t i) { return std::sqrt (std::max (0.0f, square[i] / weight - d.value[i] * d.value[i])); };
    for (size_t c = 0; c < (size_t) numCoefficients; ++c) d.value[(size_t) numCoefficients + c] = spread (c);
    d.value[Description::movement] = spread (Description::octave);

    // Roughness: how much the loudness flutters from one 2.7 ms step to the next, against its slower shape.
    std::vector<float> steps;
    for (size_t at = 0; at + 128 <= samples.size(); at += 128)
    {
        float e = 0;
        for (size_t i = 0; i < 128; ++i) e += samples[at + i] * samples[at + i];
        steps.push_back (std::sqrt (e));
    }
    float flutter = 0, level = 1.0e-6f;
    for (size_t i = 2; i + 2 < steps.size(); ++i)
    {
        const float smooth = 0.2f * (steps[i - 2] + steps[i - 1] + steps[i] + steps[i + 1] + steps[i + 2]);
        flutter += std::abs (steps[i] - smooth);
        level += smooth;
    }
    d.value[Description::roughness] = std::sqrt (flutter / level);
    if (moments.empty()) d.value[Description::octave] = 9.0f;
    return d;
}

inline float distance2 (const Description& a, const Description& b)
{
    float sum = 0;
    for (size_t i = 0; i < a.value.size(); ++i) sum += (a.value[i] - b.value[i]) * (a.value[i] - b.value[i]);
    return sum;
}

// Puts every measurement on the same footing, then weighs it. Width and roughness count most: they say what kind
// of sound it is whatever its pitch, while the colour also changes with pitch.
struct Scale
{
    Description mean, deviation;

    explicit Scale (const std::vector<Description>& all)
    {
        for (size_t i = 0; i < mean.value.size(); ++i)
        {
            float m = 0, s = 0;
            for (auto& d : all) m += d.value[i] / (float) all.size();
            for (auto& d : all) s += (d.value[i] - m) * (d.value[i] - m) / (float) all.size();
            mean.value[i] = m;
            deviation.value[i] = std::sqrt (s) + 1.0e-4f;
        }
    }

    Description operator() (Description d) const
    {
        for (size_t i = 0; i < d.value.size(); ++i)
        {
            const float weight = i < (size_t) numCoefficients ? 1.0f : i < 2 * (size_t) numCoefficients ? 0.5f : i == (size_t) Description::noisiness ? 1.2f
                               : i >= (size_t) Description::width ? 2.0f : 0.8f;
            d.value[i] = weight * std::clamp ((d.value[i] - mean.value[i]) / deviation.value[i], -3.0f, 3.0f);
        }
        return d;
    }
};

// A small exact UMAP: keeps each sound's nearest relatives close, and lets everything else drift apart. Same input, same map.
inline std::vector<Vec3> unfold (const std::vector<Description>& d)
{
    const size_t n = d.size();
    std::vector<Vec3> at (n);
    Random rng (17);
    for (size_t i = 0; i < n; ++i)
        at[i] = Vec3 { d[i][Description::noisiness], d[i][Description::octave], d[i][Description::movement] } * 2.0f + rng.inSphere() * 0.1f;
    if (n < 8) return at;

    const size_t k = std::min<size_t> (12, n - 1);
    std::vector<float> far (n * n), tie (n * n, 0.0f);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) far[i * n + j] = std::sqrt (distance2 (d[i], d[j]));
    for (size_t i = 0; i < n; ++i)
    {
        std::vector<std::pair<float, size_t>> near;
        for (size_t j = 0; j < n; ++j) if (j != i) near.push_back ({ far[i * n + j], j });
        std::partial_sort (near.begin(), near.begin() + (long) k, near.end());
        float lo = 1.0e-4f, hi = 1000.0f;
        for (int step = 0; step < 40; ++step)
        {
            const float mid = std::sqrt (lo * hi);
            float sum = 0;
            for (size_t j = 0; j < k; ++j) sum += std::exp (-(near[j].first - near[0].first) / mid);
            (sum > std::log2 ((float) k) ? hi : lo) = mid;
        }
        for (size_t j = 0; j < k; ++j) tie[i * n + near[j].second] = std::exp (-(near[j].first - near[0].first) / lo);
    }

    constexpr int rounds = 400;
    const float push = 5.0f * (float) k / (float) n;
    std::vector<Vec3> move (n);
    for (int round = 0; round < rounds; ++round)
    {
        std::fill (move.begin(), move.end(), Vec3 {});
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < i; ++j)
            {
                const auto to = at[j] - at[i];
                const float s = to.x * to.x + to.y * to.y + to.z * to.z, a = tie[i * n + j], b = tie[j * n + i], p = a + b - a * b;
                const float force = (3.2f * p - (1.0f - p) * push * 2.0f / (0.01f + s)) / (1.0f + 1.6f * s);
                move[i] += to * force;
                move[j] += to * -force;
            }
        const float rate = 0.12f * (1.0f - (float) round / (float) rounds);
        for (size_t i = 0; i < n; ++i) at[i] += (move[i] * rate).limited (0.5f);
    }
    return at;
}

// Three families of similar sounds: every sound starts alone, and the two groups that lie closest on average keep joining. No family may
// be smaller than about a seventh of the whole, so that every species has something to be born with.
inline std::vector<int> families (const std::vector<Vec3>& at)
{
    const size_t n = at.size();
    std::vector<int> group (n);
    std::vector<float> size (n, 1.0f), gap (n * n);
    for (size_t i = 0; i < n; ++i)
    {
        group[i] = (int) i;
        for (size_t j = 0; j < n; ++j) gap[i * n + j] = (at[i] - at[j]).length();
    }
    const auto join = [&] (size_t a, size_t b) // b into a
    {
        for (size_t k = 0; k < n; ++k)
            gap[a * n + k] = gap[k * n + a] = (size[a] * gap[a * n + k] + size[b] * gap[b * n + k]) / (size[a] + size[b]);
        size[a] += size[b];
        size[b] = 0;
        for (auto& g : group) if (g == (int) b) g = (int) a;
    };

    const float least = std::max (1.0f, (float) (n / 7));
    for (size_t left = n; left > 3; --left)
    {
        // While there are more than three groups, small ones go first if they would otherwise be left over at the end.
        size_t a = n, b = n;
        float best = 1.0e30f;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < i; ++j)
            {
                if (size[i] <= 0 || size[j] <= 0) continue;
                const bool small = std::min (size[i], size[j]) < least;
                const float cost = gap[i * n + j] * (small ? 1.0f : 3.0f);
                if (cost < best) { best = cost; a = i; b = j; }
            }
        join (a, b);
    }

    std::array<int, 3> name { -1, -1, -1 };
    std::array<int, 3> count {};
    for (auto& g : group)
        for (int c = 0; c < 3; ++c)
        {
            if (name[(size_t) c] < 0) name[(size_t) c] = g;
            if (name[(size_t) c] == g) { g = c; ++count[(size_t) c]; break; }
        }
    // Top up a family that is still too small with the sounds nearest to it.
    for (size_t guard = 0; guard < n; ++guard)
    {
        const int small = (int) (std::min_element (count.begin(), count.end()) - count.begin());
        if ((float) count[(size_t) small] >= least) break;
        size_t pick = n;
        float nearest = 1.0e30f;
        for (size_t i = 0; i < n; ++i)
        {
            if (group[i] == small || (float) count[(size_t) group[i]] <= least) continue;
            for (size_t j = 0; j < n; ++j)
                if (group[j] == small && (at[i] - at[j]).length() < nearest) { nearest = (at[i] - at[j]).length(); pick = i; }
        }
        if (pick == n) break;
        --count[(size_t) group[pick]];
        ++count[(size_t) small];
        group[pick] = small;
    }
    return group;
}

// Remembers what every sound in a bank is like, to find the right place for a new one.
class Map
{
public:
    explicit Map (const SoundBank& b) : bank (b), scale (describeAll (b)) { for (auto& d : raw) known.push_back (scale (d)); }

    // Fills in the pitch, family and place of a sound from the four it resembles most.
    void place (SoundUnit& u) const
    {
        const auto d = describe (u.samples);
        u.hz = d.hz();
        std::vector<std::pair<float, size_t>> near;
        const auto scaled = scale (d);
        for (size_t i = 0; i < known.size(); ++i) near.push_back ({ distance2 (scaled, known[i]), i });
        const size_t k = std::min<size_t> (4, near.size());
        std::partial_sort (near.begin(), near.begin() + (long) k, near.end());

        std::array<float, 3> votes {};
        Vec3 sum;
        float total = 1.0e-9f;
        for (size_t i = 0; i < k; ++i)
        {
            const auto& other = bank.units[near[i].second];
            const float w = 1.0f / (0.3f + near[i].first);
            sum += other.position * w;
            votes[(size_t) other.pool] += w;
            total += w;
        }
        u.position = (sum * (1.0f / total)).limited (0.92f);
        u.pool = (int) (std::max_element (votes.begin(), votes.end()) - votes.begin());
    }

private:
    const std::vector<Description>& describeAll (const SoundBank& b)
    {
        for (auto& u : b.units) raw.push_back (describe (u.samples));
        return raw;
    }

    const SoundBank& bank;
    std::vector<Description> raw;
    Scale scale;
    std::vector<Description> known;
};
}
