#pragma once
#include "SoundBank.h"
#include <complex>
#include <string>

// Turns recordings into the world's sounds: cut into calls, measure, place by similarity, share out between the species.
// Runs once when a folder is loaded, away from the audio thread, so it may allocate.
namespace auspex
{
struct Recording
{
    std::string name;
    std::vector<float> samples; // mono, at SoundBank::sampleRate
};

namespace corpus
{
    static constexpr int frame = 1024, hop = 256;
    static constexpr float framesPerSecond = SoundBank::sampleRate / (float) hop;
    static constexpr float shortest = 0.12f, longest = 1.8f; // seconds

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

    // One short moment of a recording.
    struct Moment
    {
        float db = -120;      // level
        float change = 0;     // how much new energy arrived since the previous moment, over all frequencies
        float hz = 0;         // the frequency with half the power below it: robust against hiss
        float noisiness = 0;  // spectral flatness, 0 a tone, 1 noise
    };

    inline std::vector<Moment> analyse (const std::vector<float>& x)
    {
        std::vector<Moment> out;
        std::vector<std::complex<float>> f ((size_t) frame);
        std::vector<float> power ((size_t) frame / 2), before ((size_t) frame / 2, 0.0f);
        for (size_t at = 0; at + (size_t) frame <= x.size(); at += (size_t) hop)
        {
            for (size_t i = 0; i < (size_t) frame; ++i)
                f[i] = x[at + i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) frame));
            fft (f);

            Moment m;
            float total = 1.0e-12f, logs = 0;
            const size_t low = 2; // skip rumble below about 90 Hz
            for (size_t i = low; i < power.size(); ++i)
            {
                power[i] = std::norm (f[i]) / (float) (frame * frame) * 16.0f;
                total += power[i];
                logs += std::log (power[i] + 1.0e-12f);
                const float loud = std::log1p (3000.0f * std::sqrt (power[i]));
                m.change += std::max (0.0f, loud - before[i]);
                before[i] = loud;
            }
            float sum = 0;
            for (size_t i = low; i < power.size(); ++i)
                if ((sum += power[i]) >= 0.5f * total) { m.hz = ((float) i + 0.5f) * SoundBank::sampleRate / (float) frame; break; }
            const float bins = (float) (power.size() - low);
            m.noisiness = std::min (1.0f, std::exp (logs / bins) / (total / bins));
            m.db = 10.0f * std::log10 (total);
            out.push_back (m);
        }
        return out;
    }

    struct Slice { int from, to; }; // moments

    // Cuts at silences, then at sudden arrivals of new energy inside each sounding stretch.
    inline std::vector<Slice> cut (const std::vector<Moment>& m)
    {
        std::vector<Slice> out;
        const int n = (int) m.size(), least = (int) (shortest * framesPerSecond), most = (int) (longest * framesPerSecond);
        if (n < least) return out;

        std::vector<float> levels;
        for (auto& i : m) levels.push_back (i.db);
        std::sort (levels.begin(), levels.end());
        const float loudest = levels[(size_t) (0.98f * (float) (n - 1))], quietest = levels[(size_t) (0.05f * (float) (n - 1))];
        const float gate = std::max (loudest - 38.0f, std::min (quietest + 9.0f, loudest - 14.0f));

        const auto add = [&] (int from, int to)
        {
            for (; to - from > most + least; from += most) out.push_back ({ from, from + most });
            if (to - from >= least) out.push_back ({ from, to });
        };

        const int patience = (int) (0.05f * framesPerSecond), around = (int) (0.4f * framesPerSecond), near = (int) (0.04f * framesPerSecond);
        for (int i = 0; i < n;)
        {
            if (m[(size_t) i].db < gate) { ++i; continue; }
            int end = i, quiet = 0;
            for (int k = i; k < n && quiet <= patience; ++k)
                if (m[(size_t) k].db >= gate) { end = k + 1; quiet = 0; } else ++quiet;

            int from = i;
            for (int k = i + least; k < end - least; ++k)
            {
                if (k - from < least) continue;
                float mean = 0;
                const int a = std::max (i, k - around), b = std::min (end, k + around);
                for (int j = a; j < b; ++j) mean += m[(size_t) j].change;
                mean /= (float) (b - a);
                bool peak = m[(size_t) k].change > 2.0f * mean + 8.0f;
                for (int j = std::max (0, k - near); peak && j < std::min (n, k + near); ++j) peak = m[(size_t) j].change <= m[(size_t) k].change;
                if (peak) { add (from, k); from = k; }
            }
            add (from, end);
            i = end + 1;
        }
        return out;
    }
}

// Similar sounds end up near each other: left to right is noisiness, bottom to top brightness, depth how much the sound moves.
// The third with the lowest sounds becomes species 0's pool, and so on, as in Swarmscape. An empty bank means nothing usable was found.
inline SoundBank buildCorpus (const std::vector<Recording>& recordings)
{
    using namespace corpus;
    struct Found { SoundUnit unit; float noisiness, movement; };
    std::vector<Found> found;

    for (const auto& r : recordings)
    {
        const auto moments = analyse (r.samples);
        for (const auto& s : cut (moments))
        {
            Found u {};
            u.unit.name = r.name;
            float weight = 0, pitch = 0, square = 0;
            for (int i = s.from; i < s.to; ++i)
            {
                const auto& m = moments[(size_t) i];
                const float w = std::pow (10.0f, m.db * 0.05f), octave = std::log2 (std::max (50.0f, m.hz));
                weight += w; pitch += w * octave; square += w * octave * octave; u.noisiness += w * m.noisiness;
            }
            if (weight < 1.0e-4f * (float) (s.to - s.from)) continue; // near silence
            pitch /= weight;
            u.noisiness /= weight;
            u.movement = std::sqrt (std::max (0.0f, square / weight - pitch * pitch));
            u.unit.hz = std::exp2 (pitch);

            const size_t from = (size_t) (s.from * hop), to = std::min (r.samples.size(), (size_t) (s.to * hop + frame / 2));
            auto& x = u.unit.samples;
            x.assign (r.samples.begin() + (long) from, r.samples.begin() + (long) to);
            float peak = 1.0e-6f, energy = 0;
            for (float v : x) { peak = std::max (peak, std::abs (v)); energy += v * v; }
            const float gain = std::min (0.98f / peak, 0.35f / std::sqrt (energy / (float) x.size() + 1.0e-12f));
            const size_t fade = std::min (x.size() / 2, (size_t) 144); // 3 ms
            for (auto& v : x) v *= gain;
            for (size_t i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; x[i] *= g; x[x.size() - 1 - i] *= g; }
            found.push_back (std::move (u));
        }
    }

    SoundBank bank;
    if (found.size() < 3) return bank;
    if (found.size() > (size_t) SoundBank::maxUnits) // thin out evenly, so every recording stays represented
    {
        std::vector<Found> kept;
        for (size_t i = 0; i < (size_t) SoundBank::maxUnits; ++i) kept.push_back (std::move (found[i * found.size() / (size_t) SoundBank::maxUnits]));
        found = std::move (kept);
    }

    // Ranks rather than raw values, so any folder fills the whole space.
    const auto rank = [&found] (auto value)
    {
        std::vector<size_t> order (found.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return value (found[a]) < value (found[b]); });
        std::vector<float> out (found.size());
        for (size_t i = 0; i < order.size(); ++i) out[order[i]] = (float) i / (float) (order.size() - 1);
        return out;
    };
    const auto bright = rank ([] (const Found& f) { return f.unit.hz; });
    const auto noisy = rank ([] (const Found& f) { return f.noisiness; });
    const auto moving = rank ([] (const Found& f) { return f.movement; });

    for (size_t i = 0; i < found.size(); ++i)
    {
        auto& u = found[i].unit;
        u.pool = std::min (2, (int) (bright[i] * 3.0f));
        u.position = Vec3 { 1.3f * (noisy[i] - 0.5f), 1.5f * (bright[i] - 0.5f), 1.1f * (moving[i] - 0.5f) }.limited (0.92f);
        bank.units.push_back (std::move (u));
    }
    bank.sortPools();
    return bank;
}
}
