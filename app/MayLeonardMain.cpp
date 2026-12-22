// The May-Leonard instrument (two coupled equations), parked here as its own app until it joins the world.
#include "Common.h"
#include "Engine.h"

using swarmscape::MayLeonard;

// One point of what the display draws, sent from the audio thread.
struct Frame { MayLeonard::Vec voice, climate; };

class FrameQueue
{
public:
    void push (const Frame& f)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0) data[(size_t) scope.startIndex1] = f;
    }

    template <typename Fn> void drain (Fn&& fn)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        scope.forEach ([&] (int i) { fn (data[(size_t) i]); });
    }

private:
    static constexpr int size = 16384;
    juce::AbstractFifo fifo { size };
    std::array<Frame, size> data {};
};

//==============================================================================
// Populations over time on the left; on the right the same three numbers as a path inside a triangle (one species per corner).
class Scope : public juce::Component
{
public:
    static constexpr int length = 4096, shown = 700;

    void add (MayLeonard::Vec v)
    {
        history[(size_t) write] = v;
        write = (write + 1) % length;
    }

    Scope() { history.fill (MayLeonard().populations()); }

    juce::String title;
    bool triggered = false;

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (look::panel);
        g.fillRoundedRectangle (area, 6.0f);
        area.reduce (12.0f, 10.0f);

        auto triangle = area.removeFromRight (area.getHeight() * 1.1f);
        area.removeFromRight (16.0f);
        g.setColour (look::dim);
        g.setFont (13.0f);
        g.drawText (title, area.removeFromTop (18.0f), juce::Justification::left);

        const int back = shown + (triggered ? triggerOffset() : 0);
        for (size_t s = 0; s < 3; ++s)
        {
            juce::Path p;
            for (int i = 0; i < shown; ++i)
            {
                const float px = area.getX() + area.getWidth() * (float) i / (shown - 1);
                const float py = area.getBottom() - area.getHeight() * juce::jlimit (0.0f, 1.0f, at (back - i)[s] / 1.3f);
                i == 0 ? p.startNewSubPath (px, py) : p.lineTo (px, py);
            }
            g.setColour (look::species[s]);
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }

        paintTriangle (g, triangle.reduced (6.0f));
    }

private:
    const MayLeonard::Vec& at (int stepsBack) const { return history[(size_t) ((write - stepsBack + 2 * length) % length)]; }

    // At audio rate, start the drawing where A overtakes B so the waveform stands still.
    int triggerOffset() const
    {
        for (int o = 0; o < length - shown - 2; ++o)
        {
            const auto &now = at (shown + o), &before = at (shown + o + 1);
            if (now[0] > now[1] && before[0] <= before[1]) return o;
        }
        return 0;
    }

    void paintTriangle (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        const std::array<juce::Point<float>, 3> corner { r.getBottomLeft(), juce::Point<float> (r.getCentreX(), r.getY()), r.getBottomRight() };
        juce::Path outline;
        outline.addTriangle (corner[0], corner[1], corner[2]);
        g.setColour (look::dim.withAlpha (0.4f));
        g.strokePath (outline, juce::PathStrokeType (1.0f));

        auto place = [&] (const MayLeonard::Vec& v)
        {
            const float sum = juce::jmax (1.0e-6f, v[0] + v[1] + v[2]);
            return (corner[0] * v[0] + corner[1] * v[1] + corner[2] * v[2]) / sum;
        };
        juce::Path trail;
        trail.startNewSubPath (place (at (shown)));
        for (int i = shown - 1; i > 0; --i) trail.lineTo (place (at (i)));
        g.setColour (look::text.withAlpha (0.55f));
        g.strokePath (trail, juce::PathStrokeType (1.0f));

        for (size_t s = 0; s < 3; ++s)
        {
            g.setColour (look::species[s]);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (corner[s]));
        }
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (place (at (1))));
    }

    std::array<MayLeonard::Vec, length> history {};
    int write = 0;
};

//==============================================================================
class MainComponent : public juce::AudioAppComponent, private juce::Timer
{
public:
    explicit MainComponent (bool openAudio)
    {
        auto add = [this] (juce::OwnedArray<Knob>& row, auto&&... args) { addAndMakeVisible (row.add (new Knob (args...))); };
        const juce::String competitionTip = "Below 1 the species settle into coexistence. Above 1 they keep overthrowing each other.";
        const juce::String cycleTip = "How rock-paper-scissors the competition is. Too little (less than Competition - 1) and one species simply wins.";
        const juce::String floorTip = "How close to extinction a species can get. Lower means longer waits between takeovers, and a lower pitch.";

        add (voiceKnobs, "Rate (Hz)", 0.02, 4000.0, 440.0, 40.0, "Speed of the voice ecosystem, from seasons to audio. This is the pitch of small, balanced swings: "
             "full takeovers take longer, so the real pitch (shown at the top) is lower.", voiceHz);
        add (voiceKnobs, "Competition", 0.5, 2.0, 1.1, 1.1, competitionTip, voiceCompetition);
        add (voiceKnobs, "Cycle", 0.1, 1.5, 0.5, 0.5, cycleTip, voiceCycle);
        add (voiceKnobs, "Floor", 1.0e-9, 0.1, 1.0e-3, 1.0e-3, floorTip, voiceFloor);
        add (voiceKnobs, "Level", 0.0, 1.0, 0.25, 0.3, "Output level.", level);

        add (climateKnobs, "Rate (Hz)", 0.01, 1000.0, 0.15, 1.0, "Speed of the climate ecosystem.", climateHz);
        add (climateKnobs, "Competition", 0.5, 2.0, 1.1, 1.1, competitionTip, climateCompetition);
        add (climateKnobs, "Cycle", 0.1, 1.5, 0.5, 0.5, cycleTip, climateCycle);
        add (climateKnobs, "Floor", 1.0e-9, 0.1, 1.0e-3, 1.0e-3, floorTip, climateFloor);

        add (couplingKnobs, "Climate > growth", 0.0, 3.0, 0.4, 0.8, "Each climate species feeds the matching voice species.", climateToGrowth);
        add (couplingKnobs, "Climate > pitch", 0.0, 3.0, 0.5, 0.8, "Climate bends the voice rate, in octaves.", climateToPitch);
        add (couplingKnobs, "Voice > climate", 0.0, 3.0, 0.0, 0.8, "The feedback path: the voice changes the climate that feeds it.", voiceToClimate);

        voiceScope.title = "Voice";
        climateScope.title = "Climate";
        addAndMakeVisible (voiceScope);
        addAndMakeVisible (climateScope);

        sound.setClickingTogglesState (true);
        sound.setColour (juce::TextButton::buttonOnColourId, look::species[1].darker (0.4f));
        sound.onClick = [this] { soundOn = sound.getToggleState(); };
        kick.setTooltip ("Knock the voice off balance (space bar).");
        kick.onClick = [this] { kickRequested = true; };
        setup.onClick = [this] { showSetup(); };
        for (auto* b : { &sound, &kick, &setup })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        status.setColour (juce::Label::textColourId, look::text);
        addAndMakeVisible (status);

        setWantsKeyboardFocus (true);
        setSize (920, 720);
        if (openAudio) setAudioChannels (0, 2);
        startTimerHz (30);
    }

    ~MainComponent() override { shutdownAudio(); }

    void prepareToPlay (int, double newSampleRate) override
    {
        sampleRate = newSampleRate;
        engine.prepare (newSampleRate);
    }

    void releaseResources() override {}

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        juce::ScopedNoDenormals noDenormals;
        const auto p = readParams();
        engine.setParams (p);
        if (kickRequested.exchange (false)) engine.kick();

        // About eight cycles across the scope, whatever the rate.
        const auto stride = [this] (float hz) { return juce::jmax (1, (int) (8.0 * sampleRate / hz / Scope::shown)); };
        const int voiceStride = stride (p.voice.hz), climateStride = stride (p.climate.hz);

        const float target = soundOn ? 1.0f : 0.0f, fade = (float) (1.0 / (0.03 * sampleRate));
        const int channels = info.buffer->getNumChannels();
        for (int n = 0; n < info.numSamples; ++n)
        {
            float l = 0, r = 0;
            engine.processSample (l, r);
            gate += juce::jlimit (-fade, fade, target - gate);
            if (channels > 1)
            {
                info.buffer->setSample (0, info.startSample + n, l * gate);
                info.buffer->setSample (1, info.startSample + n, r * gate);
            }
            else if (channels == 1)
                info.buffer->setSample (0, info.startSample + n, 0.5f * (l + r) * gate);

            if (++voiceCount >= voiceStride)     { voiceCount = 0;   voiceQueue.push ({ engine.voicePopulations(), {} }); }
            if (++climateCount >= climateStride) { climateCount = 0; climateQueue.push ({ {}, engine.climatePopulations() }); }
        }
        measuredHz = engine.measuredHz();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::spaceKey) return false;
        kickRequested = true;
        return true;
    }

    void refresh()
    {
        voiceQueue.drain ([this] (const Frame& f) { voiceScope.add (f.voice); });
        climateQueue.drain ([this] (const Frame& f) { climateScope.add (f.climate); });
        voiceScope.triggered = voiceHz > 15.0f;
        climateScope.triggered = climateHz > 15.0f;

        const auto regime = MayLeonard::regime (voiceCompetition, voiceCycle);
        const float hz = measuredHz;
        status.setText (juce::String (regime == MayLeonard::Regime::settles ? "Voice alone: settles into balance (kick it)"
                                      : regime == MayLeonard::Regime::cycles ? "Voice alone: cycles for ever" : "Voice alone: one species wins")
                            + (hz > 0 ? "     now cycling at " + juce::String (hz, hz < 10 ? 2 : 1) + " Hz" : juce::String ("     now still")),
                        juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::background);
        g.setColour (look::dim);
        g.setFont (14.0f);
        for (const auto& [name, area] : { std::pair { "VOICE", voiceTitle }, std::pair { "CLIMATE", climateTitle }, std::pair { "COUPLING", couplingTitle } })
            g.drawText (name, area, juce::Justification::left);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (30);
        sound.setBounds (top.removeFromLeft (90));
        top.removeFromLeft (8);
        kick.setBounds (top.removeFromLeft (70));
        setup.setBounds (top.removeFromRight (110));
        top.removeFromLeft (12);
        status.setBounds (top);
        r.removeFromTop (10);

        auto bottom = r.removeFromBottom (132), middle = r.removeFromBottom (138);
        voiceTitle = middle.removeFromTop (22);
        layout (middle, voiceKnobs);
        auto left = bottom.removeFromLeft (bottom.getWidth() * 4 / 7);
        climateTitle = left.removeFromTop (22);
        couplingTitle = bottom.removeFromTop (22);
        layout (left, climateKnobs);
        layout (bottom, couplingKnobs);

        climateScope.setBounds (r.removeFromBottom (r.getHeight() * 2 / 5));
        r.removeFromBottom (8);
        voiceScope.setBounds (r);
    }

private:
    static void layout (juce::Rectangle<int> r, juce::OwnedArray<Knob>& knobs)
    {
        const int w = r.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (r.removeFromLeft (w).reduced (3, 0));
    }

    swarmscape::Params readParams() const
    {
        swarmscape::Params p;
        p.voice = { voiceHz, voiceCompetition, voiceCycle, voiceFloor };
        p.climate = { climateHz, climateCompetition, climateCycle, climateFloor };
        p.climateToGrowth = climateToGrowth;
        p.climateToPitch = climateToPitch;
        p.voiceToClimate = voiceToClimate;
        p.level = level;
        return p;
    }

    void showSetup()
    {
        auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager, 0, 0, 1, 2, false, false, true, false);
        selector->setSize (460, 320);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (selector.release());
        o.dialogTitle = "Audio output";
        o.dialogBackgroundColour = look::panel;
        o.launchAsync();
    }

    void timerCallback() override { refresh(); }

    std::atomic<float> voiceHz, voiceCompetition, voiceCycle, voiceFloor, level;
    std::atomic<float> climateHz, climateCompetition, climateCycle, climateFloor;
    std::atomic<float> climateToGrowth, climateToPitch, voiceToClimate, measuredHz { 0.0f };
    std::atomic<bool> kickRequested { false }, soundOn { false };

    swarmscape::Engine engine;
    double sampleRate = 48000.0;
    float gate = 0.0f;
    int voiceCount = 0, climateCount = 0;
    FrameQueue voiceQueue, climateQueue;

    Scope voiceScope, climateScope;
    juce::OwnedArray<Knob> voiceKnobs, climateKnobs, couplingKnobs;
    juce::TextButton sound { "Sound" }, kick { "Kick" }, setup { "Audio setup" };
    juce::Label status;
    juce::Rectangle<int> voiceTitle, climateTitle, couplingTitle;
    juce::TooltipWindow tooltips { this };
};

//==============================================================================
class MayLeonardApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "May-Leonard"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }

    void initialise (const juce::String&) override
    {
        const auto args = getCommandLineParameterArray();
        if (args.size() == 2 && args[0] == "--snapshot")
        {
            snapshot (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
            quit();
            return;
        }
        window = std::make_unique<Window>();
    }

    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    // Runs four seconds without an audio device and saves a picture of the window, for checking the display.
    static void snapshot (const juce::File& file)
    {
        MainComponent c (false);
        c.prepareToPlay (512, 48000.0);
        juce::AudioBuffer<float> buffer (2, 512);
        for (int i = 0; i < 375; ++i)
        {
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));
            c.refresh();
        }
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), out);
    }

    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow ("May-Leonard", look::background, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (true), true);
            setResizable (true, true);
            setResizeLimits (760, 600, 2400, 1600);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (MayLeonardApp)
