#pragma once
#include "Habitat.h"
#include "sound/CallCatcher.h"

// Turns what the microphone hears into food. The audio thread only copies samples; cutting, describing and placing happen on this thread.
class Microphone : private juce::Thread
{
public:
    Microphone() : Thread ("Microphone") {}
    ~Microphone() override { stop(); }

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
            if (habitat != nullptr) map = std::make_unique<auspex::timbre::Map> (*habitat->bank);
        }
        if (ears == nullptr || std::abs (earsRate - rate) > 0.5)
        {
            earsRate = rate;
            ears = std::make_unique<auspex::CallCatcher> ((float) earsRate);
        }
        const auto r = fifo.read (fifo.getNumReady());
        const auto found = [this] (std::vector<float>&& call) { feed (call); };
        ears->hear (buffer.data() + r.startIndex1, r.blockSize1, found);
        ears->hear (buffer.data() + r.startIndex2, r.blockSize2, found);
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

    void feed (const std::vector<float>& call)
    {
        if (habitat == nullptr) return;
        const double ratio = earsRate / (double) auspex::SoundBank::sampleRate;
        auspex::SoundUnit unit;
        unit.name = "caught live";
        unit.samples.resize ((size_t) ((double) call.size() / ratio));
        juce::WindowedSincInterpolator resampler;
        if (std::abs (ratio - 1.0) < 1.0e-6) unit.samples = call;
        else resampler.process (ratio, call.data(), unit.samples.data(), (int) unit.samples.size(), (int) call.size(), 0);
        auspex::tidy (unit.samples);
        map->place (unit);
        unit.makeHalves();
        const auto* kept = habitat->keep (std::move (unit));
        // The world picks an offer up at its next tick. If it is standing still, this call is lost and forgotten.
        for (int tries = 0; tries < 20; ++tries)
        {
            if (habitat->engine.offer (kept)) { ++caught; return; }
            wait (10);
            if (threadShouldExit()) return;
        }
    }

    juce::AbstractFifo fifo { 1 << 17 };
    std::vector<float> buffer = std::vector<float> (1 << 17);
    std::atomic<double> rate { 48000.0 };
    std::atomic<float> level { 0 };
    std::atomic<int> caught { 0 };
    std::mutex swapping;
    std::shared_ptr<Habitat> next, habitat;
    std::unique_ptr<auspex::timbre::Map> map;
    std::unique_ptr<auspex::CallCatcher> ears;
    double earsRate = 0;
};
