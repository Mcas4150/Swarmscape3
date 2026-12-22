#include "Look.h"
#include "Microphone.h"
#include "Landscape.h"
#include "Spectrogram.h"
#include "Preset.h"
#include "Recorder.h"

using auspex::SoundBank;
using auspex::SoundSet;
using auspex::World;
using auspex::Agent;

// What the display needs to know about the world, copied out of the audio thread.
struct Picture
{
    const Habitat* habitat = nullptr;
    auspex::WorldState world;
    double day = 0;
    float yearPhase = 0;
    struct Voice { float loudness = 0, band = 0, depth = 0; int listeningTo = -1; };
    std::array<Voice, World::numAgents> voices;
    std::array<float, auspex::Hearing::numBands> bands {};
    std::array<const auspex::SoundUnit*, SoundSet::maxLive> live {};
    juce::uint32 serial = 0;

    const auspex::SoundUnit* unit (int id) const
    {
        if (habitat == nullptr || id < 0 || id >= SoundSet::maxSounds) return nullptr;
        if (id >= SoundBank::maxUnits) return live[(size_t) (id - SoundBank::maxUnits)];
        return id < (int) habitat->bank->units.size() ? &habitat->bank->units[(size_t) id] : nullptr;
    }
};

// Hands the newest picture from one thread to another without either ever waiting.
template <typename T> class Latest
{
public:
    T& back() { return slots[(size_t) writing]; }
    void publish() { writing = shared.exchange (writing | fresh) & 3; }
    const T& read()
    {
        if (shared.load() & fresh) reading = shared.exchange (reading) & 3;
        return slots[(size_t) reading];
    }
private:
    static constexpr int fresh = 4;
    std::array<T, 3> slots;
    std::atomic<int> shared { 1 };
    int writing = 0, reading = 2;
};

//==============================================================================
// The world seen from the front: left-right is panning, height is brightness, size is health and nearness.
// An agent's ring is its species; its centre is the pool its present sound came from, so you can see voices spread.
class WorldView : public juce::Component, public juce::SettableTooltipClient
{
public:
    Picture picture;
    juce::Rectangle<int> open; // the part of the view that nothing covers

    // Hovering over a sound names the recording it came from.
    juce::String getTooltip() override
    {
        if (picture.habitat == nullptr) return {};
        const auto mouse = getMouseXYRelative().toFloat();
        const auspex::SoundUnit* nearest = nullptr;
        float best = 9.0f;
        for (int i = 0; i < SoundSet::maxSounds; ++i)
            if (const auto* u = picture.unit (i))
                if (const float d = place (u->position).getDistanceFrom (mouse); d < best) { best = d; nearest = u; }
        if (nearest == nullptr) return {};
        return juce::String (nearest->name.empty() ? "built-in" : nearest->name) + "  " + juce::String (juce::roundToInt (nearest->hz)) + " Hz, "
             + juce::String ((float) nearest->samples.size() / SoundBank::sampleRate, 2) + " s";
    }

    // Call after changing the picture: remembers where everyone was, for the trails.
    void follow()
    {
        if (picture.serial == lastSerial) return;
        lastSerial = picture.serial;
        now = (now + 1) % trailLength;
        for (size_t i = 0; i < trails.size(); ++i)
        {
            const auto& a = picture.world.agents[i];
            // A newcomer in this slot starts a trail of its own.
            if (! a.alive || ! wasAlive[i] || (a.position - trails[i][(now + trailLength - 1) % trailLength]).length() > 0.3f) trails[i].fill (a.position);
            trails[i][now] = a.position;
            wasAlive[i] = a.alive;

            const float loud = picture.voices[i].loudness;
            ripples[i].age += 1.0f / 36.0f;
            if (a.alive && loud > ripples[i].loud + 0.25f) ripples[i] = { 0.0f, loud, a.position };
            ripples[i].loud = loud;
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto circle = [] (juce::Point<float> c, float radius) { return juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c); };
        const auto middle = place ({});
        g.fillAll (look::background);
        if (picture.habitat == nullptr) return;

        // The light of the season, and a sun that goes once round the horizon every year.
        const auto light = Landscape::season (picture.yearPhase);
        const float turn = juce::MathConstants<float>::twoPi * picture.yearPhase, reach = scale();
        const auto sun = middle.translated (-std::cos (turn) * reach * 1.25f, -std::sin (turn) * reach * 0.95f);
        g.setGradientFill ({ light.withAlpha (0.10f), middle.x, middle.y, light.withAlpha (0.0f), middle.x, middle.y + reach * 1.9f, true });
        g.fillAll();
        g.setGradientFill ({ light.withAlpha (0.26f), sun.x, sun.y, light.withAlpha (0.0f), sun.x, sun.y + reach * 1.1f, true });
        g.fillAll();

        if (land.needs (picture.habitat, getLocalBounds()))
            land.make (picture.habitat, getLocalBounds(), *picture.habitat->bank, middle, scale());
        land.draw (g);

        for (int i = 0; i < SoundSet::maxSounds; ++i)
        {
            const auto* u = picture.unit (i);
            if (u == nullptr) continue;
            const bool ripe = picture.world.ripe[(size_t) i];
            const auto at = place (u->position);
            const auto colour = look::species[(size_t) u->pool];
            g.setColour (colour.withAlpha (ripe ? 0.75f : 0.16f));
            g.fillEllipse (circle (at, ripe ? 2.2f : 1.4f));
            if (i >= SoundBank::maxUnits) // caught live
            {
                g.setColour (look::text.withAlpha (ripe ? 0.9f : 0.3f));
                g.drawEllipse (circle (at, 5.0f), 1.0f);
            }
        }

        // Calls spread like rings on water.
        for (size_t i = 0; i < ripples.size(); ++i)
            if (const auto& r = ripples[i]; r.age < 1.0f)
            {
                g.setColour (look::species[i / World::perSpecies].withAlpha (0.45f * (1.0f - r.age) * (1.0f - r.age)));
                g.drawEllipse (circle (place (r.from), 8.0f + 44.0f * std::sqrt (r.age)), 1.2f);
            }

        const auto& agents = picture.world.agents;
        for (size_t i = 0; i < agents.size(); ++i)
        {
            if (! agents[i].alive) continue;
            for (size_t k = 3; k < trailLength; k += 4) // six strokes, getting thinner and fainter
            {
                const auto a = trails[i][(now + k - 2) % trailLength], b = trails[i][(now + juce::jmin (k + 2, trailLength)) % trailLength];
                g.setColour (look::species[i / World::perSpecies].withAlpha (0.35f * (float) k / (float) trailLength));
                g.drawLine ({ place (a), place (b) }, 2.2f * (float) k / (float) trailLength);
            }
        }

        // Who is modulating whom.
        for (size_t i = 0; i < agents.size(); ++i)
            if (const auto& v = picture.voices[i]; agents[i].alive && v.listeningTo >= 0 && agents[(size_t) v.listeningTo].alive)
            {
                g.setColour (look::text.withAlpha (0.45f * juce::jlimit (0.0f, 1.0f, v.depth)));
                g.drawLine ({ place (agents[i].position), place (agents[(size_t) v.listeningTo].position) }, 1.0f);
            }

        for (size_t i = 0; i < agents.size(); ++i)
        {
            const auto& a = agents[i];
            if (! a.alive) continue;
            const auto species = look::species[i / World::perSpecies];
            const auto at = place (a.position);
            const float near = 1.0f + 0.35f * a.position.z;
            const float radius = near * (3.0f + 6.0f * juce::jlimit (0.0f, 1.3f, a.health / World::fullHealth));
            const float strength = (1.0f - 0.5f * juce::jmin (1.0f, a.age / a.lifespan)) * juce::jlimit (0.5f, 1.0f, 0.75f + 0.3f * a.position.z);

            const float loud = juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness);
            if (loud > 0.02f)
            {
                g.setOpacity (0.9f * loud);
                g.drawImage (glow[i / World::perSpecies], circle (at, radius + 12.0f + 14.0f * loud));
            }
            const auto *voice = picture.unit (a.sound), *meal = picture.unit (a.meal);
            if (voice != nullptr)
            {
                const auto from = look::species[(size_t) voice->pool];
                g.setColour ((meal == nullptr ? from : from.interpolatedWith (look::species[(size_t) meal->pool], a.digestion)).withAlpha (strength));
                g.fillEllipse (circle (at, radius * 0.6f));
            }
            g.setColour (species.withAlpha (strength));
            g.drawEllipse (circle (at, radius), 1.6f);
        }
    }

private:
    // The world sits in the part no panel covers; the land carries on behind them.
    float scale() const { return juce::jmin ((float) open.getWidth() / 2.1f, (float) open.getHeight() / 2.1f); }
    juce::Point<float> place (auspex::Vec3 v) const { return open.toFloat().getCentre().translated (v.x * scale(), -v.y * scale()); }

    static juce::Image makeGlow (juce::Colour c)
    {
        juce::Image image (juce::Image::ARGB, 96, 96, true);
        juce::Graphics g (image);
        juce::ColourGradient fade (c.withAlpha (0.75f), 48, 48, c.withAlpha (0.0f), 48, 0, true);
        fade.addColour (0.45, c.withAlpha (0.25f));
        g.setGradientFill (fade);
        g.fillAll();
        return image;
    }

    static constexpr size_t trailLength = 24;
    struct Ripple { float age = 1, loud = 0; auspex::Vec3 from; };
    std::array<Ripple, World::numAgents> ripples;
    Landscape land;
    std::array<std::array<auspex::Vec3, trailLength>, World::numAgents> trails {};
    std::array<bool, World::numAgents> wasAlive {};
    size_t now = 0;
    juce::uint32 lastSerial = 0;
    const std::array<juce::Image, 3> glow { makeGlow (look::species[0]), makeGlow (look::species[1]), makeGlow (look::species[2]) };
};

// Populations over time.
class History : public juce::Component
{
public:
    void add (const Picture& p)
    {
        // One point per world day while life is slow, one per screen refresh when it is fast.
        const auto today = (juce::int64) p.day;
        if (today == lastDay) return;
        lastDay = today;
        auto& point = points[(size_t) (count++ % points.size())];
        point = {};
        for (size_t i = 0; i < p.world.agents.size(); ++i) point[i / World::perSpecies] += p.world.agents[i].alive;
    }

    // A river, as wide as the world is full, with a current for each species.
    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
        const int shown = (int) juce::jmin (count, points.size());
        if (shown < 2) return;
        const auto at = [&] (int i) -> const std::array<int, 3>& { return points[(count - (size_t) shown + (size_t) i) % points.size()]; };
        int most = 30;
        for (int i = 0; i < shown; ++i) most = juce::jmax (most, at (i)[0] + at (i)[1] + at (i)[2]);
        const float each = area.getHeight() / (float) most;
        const auto edge = [&] (int i, int s) // the upper bank of current s
        {
            const auto& n = at (i);
            float y = area.getCentreY() - 0.5f * each * (float) (n[0] + n[1] + n[2]);
            for (int k = 0; k < s; ++k) y += each * (float) n[(size_t) (2 - k)]; // the highest voices on top
            return juce::Point<float> (area.getX() + area.getWidth() * (float) i / (float) (shown - 1), y);
        };
        for (int s = 0; s < 3; ++s)
        {
            juce::Path path;
            path.startNewSubPath (edge (0, s));
            for (int i = 1; i < shown; ++i) path.lineTo (edge (i, s));
            for (int i = shown; --i >= 0;) path.lineTo (edge (i, s + 1));
            path.closeSubPath();
            g.setColour (look::species[(size_t) (2 - s)].withAlpha (0.55f));
            g.fillPath (path);
        }
    }

private:
    std::array<std::array<int, 3>, 720> points {};
    size_t count = 0;
    juce::int64 lastDay = -1;
};

// The sound of the world as it scrolls by, each species in its own colour, and at the right edge the agents, each at the pitch where it now sings.
class NicheView : public juce::Component, public juce::SettableTooltipClient
{
public:
    NicheView() { setTooltip ("What the world sounds like, low to high. Colours are species; white is where they sing on top of each other. The dots are the agents now."); }

    Picture picture;
    Spectrogram spectrum;

    void resized() override { spectrum.fit (getLocalBounds().toFloat().reduced (10.0f, 8.0f).withTrimmedTop (20.0f).withTrimmedRight (56.0f)); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (look::background.withAlpha (0.72f));
        g.fillRoundedRectangle (area, 10.0f);
        area.reduce (10.0f, 8.0f);
        g.setFont (AuspexLook::font (13.0f));
        g.setColour (look::dim);
        g.drawText ("Who sings where", area.removeFromTop (20.0f), juce::Justification::left);

        const auto now = area.removeFromRight (56.0f);
        spectrum.draw (g, area);
        const float step = area.getHeight() / (float) auspex::Hearing::numBands;
        g.setFont (AuspexLook::font (11.0f));
        for (int b = 0; b < auspex::Hearing::numBands; b += 4)
        {
            const float hz = auspex::Hearing::centre (b), y = area.getBottom() - step * ((float) b + 0.5f);
            g.setColour (look::text.withAlpha (0.08f));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
            g.setColour (look::text.withAlpha (0.6f));
            g.drawText (hz < 1000 ? juce::String ((int) hz) + " Hz" : juce::String (hz / 1000, 1) + " kHz", area.withY (y - 15.0f).withHeight (14.0f).withTrimmedLeft (4), juce::Justification::left);
        }
        for (size_t i = 0; i < picture.voices.size(); ++i)
        {
            if (! picture.world.agents[i].alive) continue;
            const float y = now.getBottom() - step * (picture.voices[i].band + 0.5f);
            const float x = now.getX() + 8.0f + (now.getWidth() - 14.0f) * (float) (i * 29 % picture.voices.size()) / (float) picture.voices.size();
            const float loud = juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness), radius = 1.8f + 3.0f * loud;
            g.setColour (look::species[i / World::perSpecies].withAlpha (0.5f + 0.5f * loud));
            g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre ({ x, y }));
        }
    }
};

//==============================================================================
class MainComponent : public juce::AudioAppComponent, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MainComponent (bool openAudio, juce::uint32 seed)
        : current (std::make_unique<Habitat> (std::make_shared<const SoundBank> (SoundBank::builtIn()), seed, "Built-in sounds", juce::File())), playing (current.get()), firstSeed (seed)
    {
        add (life, "timeSpeed", "World speed", 0.1, 400.0, 1.0, 10.0, "World seconds per second. Above about 50 the agents' calls become tones; at 400 a year lasts under a second.", timeSpeed);
        add (life, "agents", "Agents", 12.0, 144.0, 96.0, 72.0, "The most agents the world has room for, a third for each species. Food grows with it. Turned down, the world thins out as agents die.", agents);
        life.getLast()->setWhole (3.0);
        add (life, "food", "Food", 0.0, 4.0, 1.0, 1.0, "How fast eaten sounds grow back. The seasons still apply.", food);
        add (life, "hunger", "Hunger", 0.0, 4.0, 1.0, 1.0, "How fast health drains.", hunger);
        add (life, "predation", "Predation", 0.0, 3.0, 1.0, 1.0, "How hard the species hunt each other. A killer takes on its victim's voice.", predation);
        add (life, "flocking", "Flocking", 0.0, 3.0, 1.0, 1.0, "Cohesion, alignment and separation together.", flocking);
        add (life, "sync", "Sync", 0.0, 4.0, 1.0, 1.0, "Fireflies: how strongly neighbours of a species pull their calls together.", sync);
        add (life, "digestion", "Digestion", 0.0, 1.0, 0.35, 0.35, "How much of an agent's voice one meal replaces. 0: it keeps the sound it was born with.", digestion);

        add (life, "taste", "Taste", 0.0, 1.0, 0.7, 0.5, "0: every sound feeds alike. Up: agents born picky seek the timbres they like and thrive on them; children inherit the taste.", taste);
        add (life, "huntByEar", "Hunt by ear", 0.0, 1.0, 0.5, 0.5, "0: hunters see. 1: they find mostly those who call, but the silent hardly breed.", huntByEar);

        add (grain, "grainMs", "Size (ms)", 0.1, 200.0, 25.0, 15.0, "Health shortens it, genes vary it.", grainMs);
        add (grain, "grainHz", "Rate (Hz)", 1.0, 4000.0, 40.0, 100.0, "Grains per second in each stream; low species run at half, high at double. Fast and steady is heard as a pitch.", grainHz);
        add (grain, "irregular", "Irregular", 0.0, 1.0, 0.25, 0.5, "0: a steady pulse. 1: random onsets.", irregular);
        add (grain, "shape", "Shape", 0.0, 1.0, 0.4, 0.5, "Where each grain peaks. 0 percussive, 0.5 symmetrical, 1 reversed.", shape);
        add (grain, "level", "Level", 0.0, 1.0, 0.5, 0.5, "Output level.", level);

        add (voice, "song", "Song", 0.0, 1.0, 0.8, 0.5, "0: single calls. Up: whole phrases. Children inherit them, neighbours learn from each other with small mistakes, and groups drift into dialects.", song);
        add (voice, "body", "Body", 0.0, 1.0, 0.5, 0.5, "Each agent sings through three resonances of its own, like a throat or a shell. Size, shape and ring are inherited, so families keep a voice.", body);

        add (around, "space", "Space", 0.0, 1.0, 0.3, 0.5, "How much of the place is heard. Far agents are duller and send more into it. The agents hear it too.", space);
        add (around, "decay", "Decay (s)", 0.2, 12.0, 2.0, 2.5, "How long the place rings.", decay);

        add (touch, "toPitch", "> Pitch (oct)", 0.0, 4.0, 0.6, 1.0, "The agent it listens to bends its reading speed, sample by sample.", toPitch);
        add (touch, "toPosition", "> Position (ms)", 0.0, 20.0, 0.0, 2.0, "The other agent shakes its read head: phase modulation of the recorded sound.", toPosition);
        add (touch, "toOnsets", "> Onsets (oct)", 0.0, 4.0, 0.0, 1.0, "The other agent pushes its grain rate up and down.", toOnsets);
        add (touch, "toLevel", "> Level", 0.0, 1.0, 0.0, 0.5, "The other agent modulates its loudness.", toLevel);

        add (touch, "genes", "Genes", 0.0, 1.0, 0.0, 0.5, "0: every agent feels the same. 1: each agent's genes set how much it feels each of these, so the patch evolves.", genes);

        add (niche, "findGap", "Find a gap", 0.0, 1.0, 0.5, 0.5, "Agents listen while they are silent and move their pitch towards quieter bands. Children inherit the place; clear callers have more young.", findGap);
        add (niche, "giveWay", "Give way", 0.0, 1.0, 0.3, 0.5, "How readily an agent holds its call back while its band is busy. Works against Sync.", giveWay);
        for (auto* k : life) k->setAccent (look::species[1]);
        for (auto* k : niche) k->setAccent (look::text);
        for (auto* k : grain) k->setAccent (look::species[0]);
        for (auto* k : voice) k->setAccent (look::species[1]);
        for (auto* k : around) k->setAccent (look::text);
        for (auto* k : touch) k->setAccent (look::species[2]);

        listenBox.addItemList ({ "Nearest", "Kin", "Prey", "Predator", "By genes" }, 1);
        listenBox.setSelectedId (1, juce::dontSendNotification);
        listenBox.setTooltip ("Who modulates each agent. By genes: each is born with a preference and passes it on.");
        listenBox.onChange = [this] { listenTo = listenBox.getSelectedId() - 1; };
        addAndMakeVisible (listenBox);

        addAndMakeVisible (view);
        addAndMakeVisible (nicheView);
        addAndMakeVisible (history);

        sound.setClickingTogglesState (true);
        sound.onClick = [this] { soundOn = sound.getToggleState(); };
        listen.setTooltip ("Sounds in the room become food. Use headphones, or the world will also hear itself. Nothing from the microphone is saved to disk.");
        listen.setColour (juce::TextButton::buttonOnColourId, look::species[0]);
        listen.onClick = [this] { setListening (! listening, true); };
        addAndMakeVisible (listen);
        restart.setTooltip ("A new world with new agents.");
        restart.onClick = [this] { restartRequested = true; };
        returns.setToggleState (true, juce::dontSendNotification);
        returns.setTooltip ("On: an extinct species comes back after 30 days. Off: extinction is final, and the collapse is the piece.");
        returns.onClick = [this] { speciesReturn = returns.getToggleState(); };
        setup.onClick = [this] { showSetup(); };
        loadButton.setTooltip ("Build a new world from a folder of recordings. You can also drop a folder or a sound file on the window.");
        loadButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a folder of recordings", lastFolder());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& c) { if (c.getResult().exists()) load (c.getResult()); });
        };
        addAndMakeVisible (loadButton);
        record.setTooltip ("Record to a WAV file in Music/Auspex. It records even while Sound is off.");
        record.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5675c));
        record.onClick = [this] { toggleRecording(); };
        addAndMakeVisible (record);
        save.setTooltip ("Save this moment: the world exactly as it is now, every knob, and which sounds it uses.");
        save.onClick = [this] { askToSave(); };
        addAndMakeVisible (save);
        presetBox.setTextWhenNothingSelected ("Presets");
        presetBox.setTextWhenNoChoicesAvailable ("No presets yet");
        presetBox.onChange = [this]
        {
            const int i = presetBox.getSelectedId() - 1;
            if (juce::isPositiveAndBelow (i, presetFiles.size())) openPreset (presetFiles[i]);
            presetBox.setSelectedId (0, juce::dontSendNotification); // so the same one can be picked again
        };
        addAndMakeVisible (presetBox);
        listPresets();
        soundsLabel.setColour (juce::Label::textColourId, look::dim);
        soundsLabel.setJustificationType (juce::Justification::right);
        addAndMakeVisible (soundsLabel);
        addAndMakeVisible (sound);
        addAndMakeVisible (restart);
        addAndMakeVisible (returns);
        addAndMakeVisible (setup);
        soundsLabel.setFont (AuspexLook::font (13.0f));
        mic.live (current);

        setSize (1120, 880);
        if (openAudio) setAudioChannels (0, 2);
        startTimerHz (30);
    }

    ~MainComponent() override
    {
        loader.removeAllJobs (true, 20000);
        shutdownAudio();
        mic.stop();
        recorder.stop();
    }

    // Builds a world from a folder in the background; the old one keeps playing until it is ready.
    void load (const juce::File& source, std::optional<Preset> preset = {})
    {
        if (busy) return;
        busy = true;
        soundsLabel.setText ("Listening to " + source.getFileName() + "...", juce::dontSendNotification);
        loader.addJob ([this, source, preset, seed = nextSeed()]
        {
            std::shared_ptr<Habitat> made (loadHabitat (source, seed));
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), source, preset, made]() mutable
            {
                if (safe != nullptr) safe->loaded (source, std::move (made), preset);
            });
        });
    }

    // Moves to a new habitat. The audio thread fades out, changes over and fades in; refresh() then lets the old one go.
    void loaded (const juce::File& source, std::shared_ptr<Habitat> made, const std::optional<Preset>& preset = {})
    {
        if (made == nullptr)
        {
            busy = false;
            soundsLabel.setText ("No usable sounds in " + source.getFileName(), juce::dontSendNotification);
            return;
        }
        if (source != juce::File())
        {
            settings().setValue ("folder", source.getFullPathName());
            settings().saveIfNeeded();
        }
        made->engine.prepare (sampleRate);
        if (preset) apply (*preset, *made);
        busy = true;
        incoming = std::move (made);
        arriving = incoming.get();
    }

    // ---- Microphone ----
    void setListening (bool on, bool withDevice)
    {
        listening = on;
        listen.setToggleState (on, juce::dontSendNotification);
        silentFor = 0;
        if (! withDevice) return;
        if (on) mic.start();
        // The microphone is only open while Listen is on. macOS asks for permission the first time.
        const auto state = deviceManager.createStateXml();
        setAudioChannels (on ? 1 : 0, 2, state.get());
        if (on)
        {
            auto s = deviceManager.getAudioDeviceSetup();
            if (auto* type = deviceManager.getCurrentDeviceTypeObject(); type != nullptr && s.inputDeviceName.isEmpty())
            {
                s.inputDeviceName = type->getDeviceNames (true)[type->getDefaultDeviceIndex (true)];
                s.useDefaultInputChannels = true;
                deviceManager.setAudioDeviceSetup (s, true);
            }
            const auto* device = deviceManager.getCurrentAudioDevice();
            if (device == nullptr || device->getActiveInputChannels().isZero()) say ("No microphone found: choose one in Audio setup");
        }
        else mic.stop();
    }

    void say (const juce::String& text) { soundsLabel.setText (text, juce::dontSendNotification); }

    const auto& liveSounds() const { return view.picture.live; }

    Microphone mic;

    // ---- Presets ----
    static juce::File home() { return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Auspex"); }

    Preset capture() const
    {
        Preset p;
        p.world = view.picture.world;
        if (view.picture.habitat != nullptr)
        {
            p.sounds = view.picture.habitat->source.getFullPathName();
            p.soundCount = (int) view.picture.habitat->bank->units.size();
        }
        for (const auto& [id, knob] : knobs) p.knobs[id] = knob->getValue();
        p.listenTo = listenTo;
        p.speciesReturn = speciesReturn;
        return p;
    }

    // Sets the knobs and puts a new habitat at the saved moment. If the sounds are no longer the same ones, its own fresh world stays.
    void apply (const Preset& p, Habitat& habitat)
    {
        // Presets from before these knobs should still sound as they did.
        for (const auto& [id, value] : { std::pair { "agents", 48.0 }, { "song", 0.0 }, { "body", 0.0 }, { "space", 0.0 } }) knobs[id]->setValue (value);
        for (const auto& [id, value] : p.knobs)
            if (const auto knob = knobs.find (id); knob != knobs.end()) knob->second->setValue (value);
        listenBox.setSelectedId (p.listenTo + 1, juce::sendNotificationSync);
        returns.setToggleState (p.speciesReturn, juce::dontSendNotification);
        speciesReturn = p.speciesReturn;
        if (p.soundCount == (int) habitat.bank->units.size()) habitat.engine.getWorld().restore (p.world);
        else notice = "The sounds have changed since this preset was saved: knobs restored, new world";
    }

    void openPreset (const juce::File& file)
    {
        if (busy) return;
        notice.clear();
        const auto p = Preset::fromJson (file.loadFileAsString());
        if (! p) { soundsLabel.setText ("Not an Auspex preset: " + file.getFileName(), juce::dontSendNotification); return; }

        const juce::File source = p->sounds.isEmpty() ? juce::File() : juce::File (p->sounds);
        if (view.picture.habitat != nullptr && source == current->source)
            loaded ({}, std::make_shared<Habitat> (current->bank, nextSeed(), current->description, source), p);
        else if (p->sounds.isEmpty())
            loaded ({}, std::make_shared<Habitat> (std::make_shared<const SoundBank> (SoundBank::builtIn()), nextSeed(), "Built-in sounds", juce::File()), p);
        else if (source.exists())
            load (source, p);
        else
            soundsLabel.setText ("Can't find this preset's sounds: " + p->sounds, juce::dontSendNotification);
    }

    void listPresets()
    {
        presetFiles = home().findChildFiles (juce::File::findFiles, false, "*.auspex");
        presetFiles.sort();
        presetBox.clear (juce::dontSendNotification);
        for (int i = 0; i < presetFiles.size(); ++i) presetBox.addItem (presetFiles[i].getFileNameWithoutExtension(), i + 1);
    }

    void askToSave()
    {
        // The moment is caught when the button is pressed, not when the name has been typed.
        const auto text = capture().toJson();
        home().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save this moment", home().getChildFile (timeStamp() + ".auspex"), "*.auspex");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, text] (const juce::FileChooser& c)
                              {
                                  if (c.getResult() == juce::File()) return;
                                  const auto file = c.getResult().withFileExtension ("auspex");
                                  if (! file.replaceWithText (text)) soundsLabel.setText ("Could not save " + file.getFileName(), juce::dontSendNotification);
                                  listPresets();
                              });
    }

    static juce::String timeStamp() { return juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"); }

    // Each recording gets a preset of the moment it began, so any take can be picked up again.
    void toggleRecording()
    {
        if (recorder.isRecording())
        {
            recorder.stop();
            record.setToggleState (false, juce::dontSendNotification);
            record.setButtonText ("Record");
            return;
        }
        const auto file = home().getChildFile ("Auspex " + timeStamp() + ".wav");
        if (! recorder.start (file, sampleRate)) { soundsLabel.setText ("Could not write to " + home().getFullPathName(), juce::dontSendNotification); return; }
        file.withFileExtension ("auspex").replaceWithText (capture().toJson());
        listPresets();
        record.setToggleState (true, juce::dontSendNotification);
    }

    Recorder recorder;

    static juce::PropertiesFile& settings()
    {
        static juce::PropertiesFile file ([]
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "Auspex";
            o.filenameSuffix = "settings";
            o.osxLibrarySubFolder = "Application Support";
            return o;
        }());
        return file;
    }

    static juce::File lastFolder()
    {
        const auto path = settings().getValue ("folder");
        return path.isEmpty() ? juce::File::getSpecialLocation (juce::File::userMusicDirectory) : juce::File (path);
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1; }
    void filesDropped (const juce::StringArray& files, int, int) override { load (juce::File (files[0])); }

    void prepareToPlay (int, double newSampleRate) override
    {
        sampleRate = newSampleRate;
        playing->engine.prepare (newSampleRate);
        if (incoming != nullptr) incoming->engine.prepare (newSampleRate);
        cpu.reset (newSampleRate, 512);
    }

    void releaseResources() override {}

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        const juce::AudioProcessLoadMeasurer::ScopedTimer timer (cpu, info.numSamples);
        juce::ScopedNoDenormals noDenormals;
        if (restartRequested.exchange (false)) playing->engine.restart (nextSeed());

        if (listening && info.buffer->getNumChannels() > 0) mic.push (info.buffer->getReadPointer (0, info.startSample), info.numSamples, sampleRate);

        const auto p = readParams();
        const float fade = (float) (1.0 / (0.03 * sampleRate));
        const int channels = info.buffer->getNumChannels();
        for (int n = 0; n < info.numSamples; ++n)
        {
            float l = 0, r = 0;
            // Between two habitats the sound goes through silence; the Sound button is a separate fade, which recordings ignore.
            if (change <= 0.0f && arriving.load (std::memory_order_relaxed) != nullptr) playing = arriving.exchange (nullptr);
            change += juce::jlimit (-fade, fade, (arriving.load (std::memory_order_relaxed) == nullptr ? 1.0f : 0.0f) - change);
            gate += juce::jlimit (-fade, fade, (soundOn ? 1.0f : 0.0f) - gate);
            playing->engine.processSample (p, l, r);
            l *= change;
            r *= change;

            tape[0][(size_t) taped] = l;
            tape[1][(size_t) taped] = r;
            const auto& chorus = playing->engine.getChorus();
            for (size_t s = 0; s < 3; ++s) choir[s][(size_t) taped] = chorus[s] * change;
            if (++taped == (int) tape[0].size()) writeTape();

            if (channels > 1)
            {
                info.buffer->setSample (0, info.startSample + n, l * gate);
                info.buffer->setSample (1, info.startSample + n, r * gate);
            }
            else if (channels == 1)
                info.buffer->setSample (0, info.startSample + n, 0.5f * (l + r) * gate);
        }
        writeTape();

        sincePicture += info.numSamples;
        if (sincePicture > sampleRate / 40.0)
        {
            sincePicture = 0;
            takePicture();
        }
    }

    void refresh()
    {
        view.picture = pictures.read();
        if (view.picture.serial != lastSerial)
        {
            lastSerial = view.picture.serial;
            for (auto* h : { current.get(), incoming.get() })
                if (h != nullptr && h == view.picture.habitat) h->forget (view.picture.live);
        }
        view.follow();
        nicheView.picture = view.picture;
        nicheView.spectrum.update (sampleRate);
        if (incoming != nullptr && view.picture.habitat == incoming.get()) // the audio thread has left the old habitat
        {
            current = std::move (incoming);
            incoming = nullptr;
            describing = nullptr;
            busy = false;
            mic.live (current);
        }
        if (! busy && view.picture.habitat != nullptr && describing != view.picture.habitat)
        {
            describing = view.picture.habitat;
            soundsLabel.setText (notice.isEmpty() ? describing->description : notice, juce::dontSendNotification);
            notice.clear();
        }
        history.add (view.picture);

        if (listening)
        {
            // Exact silence means macOS is withholding the microphone.
            silentFor = mic.getLevel() > 0 ? 0 : silentFor + 1;
            if (silentFor == 120) say ("No sound from the microphone: check System Settings, Privacy & Security, Microphone");
        }
        repaint (statusArea);
        if (recorder.isRecording())
        {
            const int t = (int) recorder.seconds();
            record.setButtonText (juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2) + (recorder.hasDropped() ? " !" : ""));
        }
        view.repaint();
        nicheView.repaint();
        history.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::background);
        g.setFont (AuspexLook::font (22.0f, true));
        g.setColour (look::text);
        g.drawText ("auspex", nameArea, juce::Justification::centredLeft);
        paintStatus (g);

        for (const auto& [title, area, colour] : { std::tuple { "LIFE", lifeArea, look::species[1] }, { "NICHE", nicheArea, look::text }, { "GRAINS", grainArea, look::species[0] }, { "VOICE", voiceArea, look::species[1] }, { "PLACE", aroundArea, look::text },
                                                   { "MODULATION     listening to", touchArea, look::species[2] } })
        {
            g.setColour (look::panel);
            g.fillRoundedRectangle (area.toFloat(), 10.0f);
            g.setColour (colour);
            g.setFont (AuspexLook::font (12.0f, true));
            g.drawText (title, area.withHeight (28).withTrimmedLeft (14), juce::Justification::centredLeft);
        }
    }

    void paintStatus (juce::Graphics& g)
    {
        const auto& p = view.picture;
        auto r = statusArea.toFloat();
        const auto write = [&] (const juce::String& text, juce::Colour colour, float gap)
        {
            const auto font = AuspexLook::font (14.0f);
            const float width = juce::GlyphArrangement::getStringWidth (font, text) + 2.0f;
            g.setFont (font);
            g.setColour (colour);
            g.drawText (text, r.removeFromLeft (width), juce::Justification::centredLeft, false);
            r.removeFromLeft (gap);
        };
        write (juce::String (World::seasonName (p.yearPhase)) + ", year " + juce::String ((int) (p.day / World::daysPerYear) + 1), look::text, 20);
        std::array<int, 3> living {};
        for (size_t i = 0; i < p.world.agents.size(); ++i) living[i / World::perSpecies] += p.world.agents[i].alive;
        for (size_t s = 0; s < 3; ++s)
        {
            g.setColour (look::species[s]);
            g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ r.getX() + 5, r.getCentreY() }));
            r.removeFromLeft (15);
            write (juce::String (living[s]), look::text, 12);
        }
        r.removeFromLeft (8);
        const auto& c = p.world.counters;
        for (const auto& [name, n] : { std::pair { "born", c.births }, { "hunted", c.hunted }, { "starved", c.starved }, { "old age", c.oldAge } })
        {
            write (name, look::dim, 4);
            write (juce::String (n), look::text, 14);
        }
        write ("CPU", look::dim, 4);
        write (juce::String (juce::roundToInt (100.0 * cpu.getLoadAsProportion())) + "%", look::text, 14);
        if (! listening) return;
        write ("mic", look::species[0], 6);
        const auto meter = juce::Rectangle<float> (r.getX(), r.getCentreY() - 2, 50, 4);
        g.setColour (look::line);
        g.fillRoundedRectangle (meter, 2);
        g.setColour (look::species[0]);
        g.fillRoundedRectangle (meter.withWidth (50 * juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (mic.getLevel(), -60.0f) / 60.0f)), 2);
        r.removeFromLeft (58);
        write ("caught " + juce::String (mic.numCaught()), look::text, 0);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (30);
        const auto place = [&top] (juce::Component& c, int width) { c.setBounds (top.removeFromLeft (width)); top.removeFromLeft (8); };
        nameArea = top.removeFromLeft (92);
        place (sound, 76);
        place (listen, 76);
        place (record, 80);
        top.removeFromLeft (12);
        place (restart, 96);
        place (loadButton, 106);
        place (save, 116);
        place (presetBox, 170);
        setup.setBounds (top.removeFromRight (106));
        auto line = r.removeFromTop (32);
        soundsLabel.setBounds (line.removeFromRight (line.getWidth() * 3 / 10));
        statusArea = line;

        constexpr int title = 28, rowHeight = 132, gap = 8;
        auto second = r.removeFromBottom (rowHeight);
        r.removeFromBottom (gap);
        auto first = r.removeFromBottom (rowHeight);
        r.removeFromBottom (gap);
        const auto fill = [] (juce::Rectangle<int> area, juce::OwnedArray<Knob>& row) { layout (area.withTrimmedTop (title).reduced (6, 0).withTrimmedBottom (6), row); };

        const int unit = first.getWidth() / 14;
        lifeArea = first.removeFromLeft (unit * 10);
        nicheArea = first.removeFromLeft (unit * 2).withTrimmedLeft (gap);
        aroundArea = first.withTrimmedLeft (gap);
        fill (aroundArea, around);
        fill (lifeArea, life);
        fill (nicheArea, niche);
        returns.setBounds (lifeArea.withHeight (title).removeFromRight (140));

        grainArea = second.removeFromLeft (second.getWidth() * 5 / 12);
        voiceArea = second.removeFromLeft (second.getWidth() * 2 / 7).withTrimmedLeft (gap);
        fill (voiceArea, voice);
        touchArea = second.withTrimmedLeft (gap);
        fill (grainArea, grain);
        fill (touchArea, touch);
        listenBox.setBounds (touchArea.withHeight (title).withTrimmedLeft (190).withWidth (120).reduced (0, 3));

        // The land runs from edge to edge; the spectrogram and the river lie on top of it.
        view.setBounds (r.withX (0).withWidth (getWidth()));
        auto free = r.withPosition (r.getX(), 0);
        nicheView.setBounds (r.removeFromRight (juce::jmax (330, r.getWidth() * 3 / 10)).withTrimmedBottom (4));
        history.setBounds (r.removeFromBottom (54));
        view.open = free.withWidth (r.getWidth()).withHeight (r.getHeight());
    }

private:
    void add (juce::OwnedArray<Knob>& row, const char* id, const char* name, double lo, double hi, double start, double middle, const char* tip, std::atomic<float>& target)
    {
        addAndMakeVisible (knobs[id] = row.add (new Knob (name, lo, hi, start, middle, tip, target)));
    }

    static void layout (juce::Rectangle<int> r, juce::OwnedArray<Knob>& knobs)
    {
        const int w = r.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (r.removeFromLeft (w).reduced (3, 0));
    }

    auspex::WorldEngineParams readParams() const
    {
        auspex::WorldEngineParams p;
        p.world.food = food;
        p.world.room = juce::roundToInt (agents.load() / 3.0f);
        p.world.hunger = hunger;
        p.world.predation = predation;
        p.world.flocking = flocking;
        p.world.sync = sync;
        p.world.digestion = digestion;
        p.world.taste = taste;
        p.world.huntByEar = huntByEar;
        p.world.speciesReturn = speciesReturn;
        p.world.song = song;
        p.body = body;
        p.space = space;
        p.decay = decay;
        p.timeSpeed = timeSpeed;
        p.level = level;
        p.grainMs = grainMs;
        p.grainHz = grainHz;
        p.irregular = irregular;
        p.shape = shape;
        p.neighbourToPitch = toPitch;
        p.neighbourToPosition = toPosition;
        p.neighbourToOnsets = toOnsets;
        p.neighbourToLevel = toLevel;
        p.listenTo = listenTo;
        p.genes = genes;
        p.findGap = findGap;
        p.giveWay = giveWay;
        return p;
    }

    void takePicture()
    {
        auto& engine = playing->engine;
        const auto& world = engine.getWorld();
        auto& p = pictures.back();
        p.habitat = playing;
        p.world = world;
        p.day = world.day();
        p.yearPhase = world.yearPhase();
        for (int i = 0; i < World::numAgents; ++i) p.voices[(size_t) i] = { engine.loudness (i), engine.bandOf (i), engine.linkDepth (i), engine.listeningTo (i) };
        p.bands = engine.getHearing().share;
        p.live = world.sounds.live;
        p.serial = ++pictureCount;
        pictures.publish();
    }

    void writeTape()
    {
        const float* const channels[] { tape[0].data(), tape[1].data() };
        if (taped > 0) recorder.write (channels, taped);
        nicheView.spectrum.push (choir, taped);
        taped = 0;
    }

    void showSetup()
    {
        auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager, 0, listening ? 1 : 0, 1, 2, false, false, true, false);
        selector->setSize (460, 320);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (selector.release());
        o.dialogTitle = "Audio setup";
        o.dialogBackgroundColour = look::panel;
        o.launchAsync();
    }

    void timerCallback() override { refresh(); }

    juce::uint32 nextSeed() { return ++worldNumber * 7919u + firstSeed; }

    std::shared_ptr<Habitat> current, incoming;    // owned by the message thread
    Habitat* playing;                              // used by the audio thread
    std::atomic<Habitat*> arriving { nullptr };    // message thread to audio thread
    const Habitat* describing = nullptr;
    bool busy = false;
    const juce::uint32 firstSeed;
    std::atomic<juce::uint32> worldNumber { 0 };

    std::atomic<float> timeSpeed, agents, food, hunger, predation, flocking, sync, digestion, taste, huntByEar;
    std::atomic<float> grainMs, grainHz, irregular, shape, level, toPitch, toPosition, toOnsets, toLevel, genes, song, body, space, decay;
    std::atomic<float> findGap, giveWay;
    std::atomic<int> listenTo { 0 };
    std::atomic<bool> speciesReturn { true }, restartRequested { false }, soundOn { false }, listening { false };

    double sampleRate = 48000.0, sincePicture = 0;
    float gate = 0.0f, change = 1.0f;
    std::array<std::array<float, 512>, 2> tape {};
    std::array<std::array<float, 512>, 3> choir {}; // each species on its own, for the spectrogram
    int taped = 0;
    Latest<Picture> pictures;
    juce::AudioProcessLoadMeasurer cpu;

    WorldView view;
    NicheView nicheView;
    History history;
    std::map<juce::String, Knob*> knobs; // by preset name
    juce::OwnedArray<Knob> life, grain, niche, touch, voice, around;
    juce::ComboBox listenBox, presetBox;
    juce::Array<juce::File> presetFiles;
    juce::String notice;
    juce::TextButton listen { "Listen" }, sound { "Sound" }, record { "Record" }, save { "Save moment" }, restart { "New world" }, loadButton { "Load sounds" }, setup { "Audio setup" };
    juce::ToggleButton returns { "Species return" };
    juce::Label soundsLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> nameArea, statusArea, lifeArea, grainArea, nicheArea, touchArea, voiceArea, aroundArea;
    juce::uint32 lastSerial = 0, pictureCount = 0; // message thread, audio thread
    int silentFor = 0;
    juce::TooltipWindow tooltips { this, 300 };
    juce::ThreadPool loader { 1 };
};

//==============================================================================
class AuspexApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Auspex"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }

    void initialise (const juce::String&) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&style);
        const auto args = getCommandLineParameterArray();
        if (args.size() >= 2 && args[0] == "--snapshot")
        {
            snapshot (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), args.size() > 2 ? juce::File (args[2]) : juce::File());
            quit();
            return;
        }
        // A folder given on the command line, or else the last one used.
        const auto folder = args.size() == 1 ? juce::File (args[0]) : juce::File (MainComponent::settings().getValue ("folder", "/nowhere"));
        window = std::make_unique<Window>();
        if (folder.exists()) dynamic_cast<MainComponent*> (window->getContentComponent())->load (folder);
    }

    void shutdown() override
    {
        window.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    void systemRequestedQuit() override { quit(); }

private:
    // Runs two minutes of life without an audio device, on a folder of sounds if one is given, and saves a picture of the window.
    static void snapshot (const juce::File& file, const juce::File& sounds)
    {
        MainComponent c (false, 2);
        c.prepareToPlay (1600, 48000.0);
        if (sounds.exists())
            if (std::shared_ptr<Habitat> h = loadHabitat (sounds, 2))
            {
                for (const auto& u : h->bank->units)
                    std::printf ("%s  pool %d  %5.0f Hz  %.2f s  at %+.2f %+.2f %+.2f\n", u.name.c_str(), u.pool, (double) u.hz,
                                 (double) u.samples.size() / 48000.0, (double) u.position.x, (double) u.position.y, (double) u.position.z);
                std::printf ("niches %.0f %.0f %.0f Hz\n", (double) h->bank->niche[0], (double) h->bank->niche[1], (double) h->bank->niche[2]);
                c.loaded ({}, h);
                h = nullptr;
            }
        juce::AudioBuffer<float> buffer (2, 1600);
        for (int i = 0; i < 30 * 120; ++i)
        {
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));
            c.refresh();
        }
        // A saved moment must come back the same, and a recording must hold what was played.
        const auto saved = c.capture();
        const auto back = Preset::fromJson (saved.toJson());
        bool same = back && back->knobs == saved.knobs && back->sounds == saved.sounds && back->world.ticks == saved.world.ticks && back->world.ripe == saved.world.ripe
                    && back->world.rng.getState() == saved.world.rng.getState();
        for (size_t i = 0; same && i < saved.world.agents.size(); ++i)
        {
            const auto &a = saved.world.agents[i], &b = back->world.agents[i];
            same = a.alive == b.alive && (! a.alive || (a.sound == b.sound && a.meal == b.meal && std::abs (a.position.x - b.position.x) < 1.0e-6f
                                                         && std::abs (a.health - b.health) < 1.0e-4f && a.song.distanceTo (b.song) < 1.0e-4f && a.note == b.note && std::abs (a.dna[Agent::feelsLevel] - b.dna[Agent::feelsLevel]) < 1.0e-6f));
        }
        std::printf ("preset round trip: %s\n", same ? "ok" : "FAIL");

        const auto wav = file.withFileExtension ("wav");
        wav.deleteFile();
        c.recorder.start (wav, 48000.0);
        for (int i = 0; i < 60; ++i)
        {
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));
            juce::Thread::sleep (2);
        }
        c.recorder.stop();
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));
        std::printf ("recording: %s\n", reader != nullptr && reader->lengthInSamples == 96000 && reader->numChannels == 2 && buffer.getMagnitude (0, 1600) <= 0.0f ? "ok" : "FAIL");
        if (reader != nullptr)
        {
            float lo = 0, hi = 0, lo2 = 0, hi2 = 0;
            reader->readMaxLevels (0, reader->lengthInSamples, lo, hi, lo2, hi2);
            std::printf ("recorded peaks: %.3f %.3f\n", (double) juce::jmax (-lo, hi), (double) juce::jmax (-lo2, hi2));
        }

        // The microphone, from input samples to food, without a device: three whistles at 44.1 kHz.
        c.prepareToPlay (1470, 44100.0);
        c.setListening (true, false);
        for (int i = 0; i < 30 * 5; ++i)
        {
            for (int n = 0; n < 1470; ++n)
            {
                const double t = (i * 1470 + n) / 44100.0, in = std::fmod (t, 1.5) - 1.0;
                buffer.setSample (0, n, (float) (0.002 * std::sin (t * 900.0) + (in > 0 && in < 0.3 ? 0.4 * std::sin (6.2831853 * 1200.0 * t) * std::sin (3.14159265 * in / 0.3) : 0.0)));
            }
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (&buffer, 0, 1470));
            c.mic.work();
            c.refresh();
        }
        int shown = 0;
        double hz = 0;
        for (const auto* u : c.liveSounds()) if (u != nullptr) { ++shown; hz = u->hz; }
        std::printf ("microphone: %s, caught %d, in the world %d, heard at %.0f Hz\n", c.mic.numCaught() == 3 && shown == 3 && std::abs (hz - 1200.0) < 60.0 ? "ok" : "FAIL", c.mic.numCaught(), shown, hz);

        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), out);
    }

    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow ("Auspex", look::background, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (true, juce::Time::getMillisecondCounter()), true);
            setResizable (true, true);
            setResizeLimits (1060, 760, 2600, 1800);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    AuspexLook style;
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (AuspexApp)
