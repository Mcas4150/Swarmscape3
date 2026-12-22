#pragma once
#include "Timbre.h"
#include <string>

// Turns recordings into the world's sounds: cut into calls, measure, place by similarity, share out between the species.
// Runs once when a folder is loaded, away from the audio thread, so it may allocate.
namespace swarmscape
{
struct Recording
{
    std::string name;
    std::vector<float> samples; // mono, at SoundBank::sampleRate
};

namespace corpus
{
    using timbre::Moment, timbre::analyse, timbre::frame, timbre::hop, timbre::framesPerSecond;
    static constexpr float shortest = 0.12f, longest = 1.8f; // seconds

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

// Evens out the level and softens the ends, so any slice can be played from anywhere.
inline void tidy (std::vector<float>& x)
{
    float peak = 1.0e-6f, energy = 0;
    for (float v : x) { peak = std::max (peak, std::abs (v)); energy += v * v; }
    const float gain = std::min (0.98f / peak, 0.35f / std::sqrt (energy / (float) x.size() + 1.0e-12f));
    const size_t fade = std::min (x.size() / 2, (size_t) 144); // 3 ms
    for (auto& v : x) v *= gain;
    for (size_t i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; x[i] *= g; x[x.size() - 1 - i] *= g; }
}

// Sounds are placed by timbre: similar ones are neighbours, and the three families they fall into are what the species are born from.
// The map is turned so that bottom to top is brightness and left to right noisiness, as far as the timbres allow.
// No recording supplies more than about a quarter of the sounds. An empty bank means nothing usable was found.
inline SoundBank buildCorpus (const std::vector<Recording>& recordings)
{
    struct Found { SoundUnit unit; size_t recording; timbre::Description description; };
    std::vector<Found> found;
    for (size_t k = 0; k < recordings.size(); ++k)
    {
        const auto& r = recordings[k];
        const auto moments = corpus::analyse (r.samples);
        for (const auto& s : corpus::cut (moments))
        {
            float loudest = -120;
            for (int i = s.from; i < s.to; ++i) loudest = std::max (loudest, moments[(size_t) i].db);
            if (loudest < -75.0f) continue;
            Found f { {}, k, {} };
            f.unit.name = r.name;
            const size_t from = (size_t) (s.from * corpus::hop), to = std::min (r.samples.size(), (size_t) (s.to * corpus::hop + corpus::frame / 2));
            f.unit.samples.assign (r.samples.begin() + (long) from, r.samples.begin() + (long) to);
            tidy (f.unit.samples);
            f.description = timbre::describe (f.unit.samples);
            f.unit.hz = f.description.hz();
            found.push_back (std::move (f));
        }
    }

    SoundBank bank;
    if (found.size() < 3) return bank;

    // ---- Fair shares: the largest cap that keeps every recording under its share, then keep each one's most different sounds. ----
    std::vector<size_t> count (recordings.size(), 0);
    for (auto& f : found) ++count[f.recording];
    size_t sources = 0;
    for (size_t c : count) sources += c > 0;
    const float share = std::max (0.25f, 2.0f / (float) sources);
    const auto kept = [&] (size_t cap) { size_t sum = 0; for (size_t c : count) sum += std::min (c, cap); return sum; };
    size_t cap = found.size();
    while (cap > 4 && ((float) cap > share * (float) kept (cap) || kept (cap) > (size_t) SoundBank::maxUnits)) --cap;
    if (share >= 1.0f) for (cap = found.size(); kept (cap) > (size_t) SoundBank::maxUnits; --cap) {}

    {
        std::vector<timbre::Description> all;
        for (auto& f : found) all.push_back (f.description);
        const timbre::Scale scale (all);
        for (auto& d : all) d = scale (d);
        std::vector<bool> keep (found.size(), false);
        for (size_t k = 0; k < recordings.size(); ++k)
        {
            std::vector<size_t> mine;
            for (size_t i = 0; i < found.size(); ++i) if (found[i].recording == k) mine.push_back (i);
            std::vector<float> novelty (mine.size(), 1.0e30f);
            for (size_t taken = 0, pick = 0; taken < std::min (cap, mine.size()); ++taken)
            {
                keep[mine[pick]] = true;
                novelty[pick] = -1;
                size_t next = pick;
                for (size_t i = 0; i < mine.size(); ++i)
                {
                    if (novelty[i] < 0) continue;
                    novelty[i] = std::min (novelty[i], timbre::distance2 (all[mine[i]], all[mine[pick]]));
                    if (novelty[next] < 0 || novelty[i] > novelty[next]) next = i;
                }
                pick = next;
            }
        }
        std::vector<Found> few;
        for (size_t i = 0; i < found.size(); ++i) if (keep[i] && few.size() < (size_t) SoundBank::maxUnits) few.push_back (std::move (found[i]));
        found = std::move (few);
    }

    // ---- The map ----
    const size_t n = found.size();
    std::vector<timbre::Description> d;
    for (auto& f : found) d.push_back (f.description);
    const timbre::Scale scale (d);
    for (auto& i : d) i = scale (i);
    auto at = timbre::unfold (d);
    const auto family = timbre::families (at);

    Vec3 middle;
    for (auto& p : at) middle += p * (1.0f / (float) n);
    for (auto& p : at) p = p - middle;
    const auto dot = [] (Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const auto towards = [&] (int measure) { Vec3 v; for (size_t i = 0; i < n; ++i) v += at[i] * d[i][measure]; return v.unit(); };
    const Vec3 up = towards (timbre::Description::octave);
    Vec3 right = towards (timbre::Description::noisiness);
    right = (right - up * dot (right, up)).unit();
    if (right.length() < 0.5f) right = (Vec3 { up.y, -up.x, 0.01f } - up * dot ({ up.y, -up.x, 0.01f }, up)).unit();
    const Vec3 deep { up.y * right.z - up.z * right.y, up.z * right.x - up.x * right.z, up.x * right.y - up.y * right.x };

    // Half the true distances, half an even spread, so that any folder fills the space but clusters stay visible.
    const auto spread = [&] (Vec3 axis)
    {
        std::vector<std::pair<float, size_t>> order;
        for (size_t i = 0; i < n; ++i) order.push_back ({ dot (at[i], axis), i });
        std::sort (order.begin(), order.end());
        const float reach = std::max ({ 1.0e-4f, std::abs (order[n / 20].first), std::abs (order[n - 1 - n / 20].first) });
        std::vector<float> out (n);
        for (size_t i = 0; i < n; ++i)
            out[order[i].second] = 0.5f * std::clamp (order[i].first / reach, -1.0f, 1.0f) + 0.5f * (2.0f * (float) i / (float) (n - 1) - 1.0f);
        return out;
    };
    const auto x = spread (right), y = spread (up), z = spread (deep);

    // Species 0 gets the lowest family.
    std::array<std::pair<float, int>, 3> height { { { 0.0f, 0 }, { 0.0f, 1 }, { 0.0f, 2 } } };
    std::array<float, 3> members { 1.0e-6f, 1.0e-6f, 1.0e-6f };
    for (size_t i = 0; i < n; ++i) { height[(size_t) family[i]].first += found[i].description[timbre::Description::octave]; members[(size_t) family[i]] += 1.0f; }
    for (size_t c = 0; c < 3; ++c) height[c].first /= members[c];
    std::sort (height.begin(), height.end());
    std::array<int, 3> species {};
    for (int s = 0; s < 3; ++s) species[(size_t) height[(size_t) s].second] = s;

    for (size_t i = 0; i < n; ++i)
    {
        auto& u = found[i].unit;
        u.pool = species[(size_t) family[i]];
        u.position = Vec3 { 0.8f * x[i], 0.8f * y[i], 0.6f * z[i] }.limited (0.92f);
        bank.units.push_back (std::move (u));
    }
    bank.sortPools();
    return bank;
}
}
