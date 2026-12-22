#pragma once
#include "Common.h"
#include "Habitat.h"
#include "sound/CallCatcher.h"

// Brings new sounds into the world: what the microphone hears, and what the dead leave. The audio thread only copies samples; cutting,
// describing and placing happen on this thread.
class Gatherer : private juce::Thread
{
public:
    Gatherer() : Thread ("Gatherer") {}
    ~Gatherer() override { stop(); }

    void start() { startThread(); }
    void stop() { stopThread (4000); }

    void live (std::shared_ptr<Habitat> h)
    {
        const std::lock_guard<std::mutex> lock (swapping);
        next = std::move (h);
    }

    // Audio thread.
    void push (const float* x, int n, double sampleRate)
    {
        rate = sampleRate;
        float top = level.load() * 0.9f;
        for (int i = 0; i < n; ++i) top = juce::jmax (top, std::abs (x[i]));
        level = top;
        const auto w = fifo.write (n);
        std::copy_n (x, w.blockSize1, buffer.begin() + w.startIndex1);
        std::copy_n (x + w.blockSize1, w.blockSize2, buffer.begin() + w.startIndex2);
    }

    // Everything heard since the last time. The thread does this; the self-check calls it directly.
    void work()
    {
        std::shared_ptr<Habitat> wanted;
        {
            const std::lock_guard<std::mutex> lock (swapping);
            wanted = next;
        }
        if (wanted != habitat)
        {
            map.reset(); // it refers to the old habitat's sounds
            habitat = wanted;
            if (habitat != nullptr) map = std::make_unique<swarmscape::timbre::Map> (*habitat->bank);
        }
        if (ears == nullptr || std::abs (earsRate - rate) > 0.5)
        {
            earsRate = rate;
            ears = std::make_unique<swarmscape::CallCatcher> ((float) earsRate);
        }
        const auto r = fifo.read (fifo.getNumReady());
        const auto found = [this] (std::vector<float>&& call) { feed (call); };
        ears->hear (buffer.data() + r.startIndex1, r.blockSize1, found);
        ears->hear (buffer.data() + r.startIndex2, r.blockSize2, found);

        if (habitat == nullptr) return;
        if (const auto* relic = habitat->engine.waitingRelic())
        {
            swarmscape::SoundUnit unit;
            unit.samples = resampled (relic->samples.data(), relic->length, relic->sampleRate);
            unit.name = (relic->eater > 0 ? "a piece of " : "remains of ") + (relic->you ? std::string ("you") : look::name (relic->species, relic->id).toStdString());
            unit.eater = relic->eater;
            const auto stomach = relic->stomach;
            const float throat = relic->throat;
            const auto seed = relic->seed;
            const float earHz = relic->eater > 0 ? relic->earHz : 0.0f;
            unit.generation = relic->generation;
            unit.fromRoom = relic->fromRoom;
            const auto where = relic->position;
            Ancestor step;
            step.parent = relic->parent;
            step.species = relic->species;
            step.singer = relic->id;
            step.eater = relic->eater;
            step.you = relic->you;
            step.eaterIsYou = relic->eaterIsYou;
            step.day = relic->day;
            step.earHz = relic->earHz;
            step.stomach = stomach;
            step.throat = throat;
            habitat->engine.relicTaken();
            // The engine can hand over the next piece while this one is being digested.
            if (earHz > 0) swarmscape::Ear::taste (unit.samples, earHz, swarmscape::SoundBank::sampleRate);
            stomach.digest (unit.samples, swarmscape::SoundBank::sampleRate, seed);
            bring (std::move (unit), &where, step);
        }
    }

    float getLevel() const { return level; }
    int numCaught() const { return caught; }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            work();
            wait (15);
        }
    }

    static std::vector<float> resampled (const float* x, int n, double from)
    {
        const double ratio = from / (double) swarmscape::SoundBank::sampleRate;
        if (std::abs (ratio - 1.0) < 1.0e-6) return { x, x + n };
        std::vector<float> out ((size_t) (n / ratio));
        juce::WindowedSincInterpolator resampler;
        resampler.process (ratio, x, out.data(), (int) out.size(), n, 0);
        return out;
    }

    void feed (const std::vector<float>& call)
    {
        if (habitat == nullptr) return;
        swarmscape::SoundUnit unit;
        unit.samples = resampled (call.data(), (int) call.size(), earsRate);
        unit.name = "caught live";
        unit.fromRoom = true;
        Ancestor step;
        step.caught = true;
        step.day = habitat->day;
        if (bring (std::move (unit), nullptr, step)) ++caught;
    }

    // Finds the sound's family, puts it where it belongs, or where it was left, and hands it to the world.
    bool bring (swarmscape::SoundUnit unit, const swarmscape::Vec3* where, Ancestor step)
    {
        swarmscape::tidy (unit.samples);
        map->place (unit);
        if (where != nullptr) unit.position = *where;
        unit.makeHalves();
        step.fromRoom = unit.fromRoom;
        step.hz = unit.hz;
        unit.uid = habitat->remember (std::move (step), unit.samples);
        const auto* kept = habitat->keep (std::move (unit));
        // The world picks an offer up at its next tick. If it is standing still, this sound is lost and forgotten.
        for (int tries = 0; tries < 20; ++tries)
        {
            if (habitat->engine.offer (kept)) return true;
            wait (10);
            if (threadShouldExit()) break;
        }
        return false;
    }

    juce::AbstractFifo fifo { 1 << 17 };
    std::vector<float> buffer = std::vector<float> (1 << 17);
    std::atomic<double> rate { 48000.0 };
    std::atomic<float> level { 0 };
    std::atomic<int> caught { 0 };
    std::mutex swapping;
    std::shared_ptr<Habitat> next, habitat;
    std::unique_ptr<swarmscape::timbre::Map> map;
    std::unique_ptr<swarmscape::CallCatcher> ears;
    double earsRate = 0;
};
