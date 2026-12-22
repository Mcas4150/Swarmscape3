#include "Common.h"
#include "Habitat.h"
#include "Preset.h"
#include "Recorder.h"

using auspex::SoundBank;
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
// The world seen from the front: left-right is panning, height is brightness, size is health.
// An agent's ring is its species; its centre is the pool its present sound came from, so you can see voices spread.
class WorldView : public juce::Component, public juce::SettableTooltipClient
{
public:
    Picture picture;

    // Hovering over a sound names the recording it came from.
    juce::String getTooltip() override
    {
        if (picture.habitat == nullptr) return {};
        const auto mouse = getMouseXYRelative().toFloat();
        const auspex::SoundUnit* nearest = nullptr;
        float best = 9.0f;
        for (const auto& u : picture.habitat->bank->units)
            if (const float d = place (u.position).getDistanceFrom (mouse); d < best) { best = d; nearest = &u; }
        if (nearest == nullptr) return {};
        return juce::String (nearest->name.empty() ? "built-in" : nearest->name) + "  " + juce::String (juce::roundToInt (nearest->hz)) + " Hz, "
             + juce::String ((float) nearest->samples.size() / SoundBank::sampleRate, 2) + " s";
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (look::panel);
        g.fillRoundedRectangle (area, 6.0f);
        const auto circle = [] (juce::Point<float> c, float radius) { return juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c); };

        g.setColour (look::dim.withAlpha (0.25f));
        g.drawEllipse (circle (area.getCentre(), scale()), 1.0f);
        if (picture.habitat == nullptr) return;

        const auto& units = picture.habitat->bank->units;
        for (size_t i = 0; i < units.size(); ++i)
        {
            const auto& u = units[i];
            g.setColour (look::species[(size_t) u.pool].withAlpha (picture.world.ripe[i] ? 0.55f : 0.12f));
            g.fillRect (circle (place (u.position), 2.0f));
        }

        // Who is modulating whom.
        const auto& agents = picture.world.agents;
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
            const float radius = 3.0f + 6.0f * juce::jlimit (0.0f, 1.3f, a.health / World::fullHealth);
            const float faded = 1.0f - 0.5f * juce::jmin (1.0f, a.age / a.lifespan);

            g.setColour (species.withAlpha (0.35f * juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness)));
            g.fillEllipse (circle (at, radius + 10.0f));
            g.setColour (species.withAlpha (0.5f * faded));
            g.drawLine ({ at, place (a.position - a.velocity * 0.6f) }, 1.5f);
            g.setColour (look::species[(size_t) units[(size_t) a.sound].pool].interpolatedWith (look::species[(size_t) units[(size_t) a.meal].pool], a.digestion).withMultipliedAlpha (faded));
            g.fillEllipse (circle (at, radius * 0.6f));
            g.setColour (species.withMultipliedAlpha (faded));
            g.drawEllipse (circle (at, radius), 1.8f);
        }
    }

private:
    float scale() const { return juce::jmin ((float) getWidth() / 2.3f, (float) getHeight() / 2.1f); }
    juce::Point<float> place (auspex::Vec3 v) const { return { (float) getWidth() * 0.5f + v.x * scale(), (float) getHeight() * 0.5f - v.y * scale() }; }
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

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (look::panel);
        g.fillRoundedRectangle (area, 6.0f);
        area.reduce (10.0f, 8.0f);
        const int shown = (int) juce::jmin (count, points.size());
        if (shown < 2) return;
        for (size_t s = 0; s < 3; ++s)
        {
            juce::Path path;
            for (int i = 0; i < shown; ++i)
            {
                const int n = points[(count - (size_t) shown + (size_t) i) % points.size()][s];
                const juce::Point<float> at (area.getX() + area.getWidth() * (float) i / (float) (shown - 1), area.getBottom() - area.getHeight() * (float) n / World::perSpecies);
                i == 0 ? path.startNewSubPath (at) : path.lineTo (at);
            }
            g.setColour (look::species[s]);
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }
    }

private:
    std::array<std::array<int, 3>, 720> points {};
    size_t count = 0;
    juce::int64 lastDay = -1;
};

// What the agents hear: how full each half octave is, low at the bottom. The dots are the agents, where each now sings.
class NicheView : public juce::Component
{
public:
    Picture picture;

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (look::panel);
        g.fillRoundedRectangle (area, 6.0f);
        area.reduce (10.0f, 8.0f);
        g.setFont (13.0f);
        g.setColour (look::dim);
        g.drawText ("Who sings where", area.removeFromTop (18.0f), juce::Justification::left);

        const float step = area.getHeight() / (float) auspex::Hearing::numBands;
        for (int b = 0; b < auspex::Hearing::numBands; ++b)
        {
            const float y = area.getBottom() - step * (float) (b + 1);
            g.setColour (look::text.withAlpha (0.16f));
            g.fillRect (area.getX(), y + 1.0f, area.getWidth() * juce::jmin (1.0f, 3.0f * picture.bands[(size_t) b]), step - 2.0f);
            if (b % 4 == 0)
            {
                const float hz = auspex::Hearing::centre (b);
                g.setColour (look::dim);
                g.drawText (hz < 1000 ? juce::String ((int) hz) : juce::String (hz / 1000, 1) + "k", area.withY (y).withHeight (step), juce::Justification::right);
            }
        }
        for (size_t i = 0; i < picture.voices.size(); ++i)
        {
            if (! picture.world.agents[i].alive) continue;
            const float y = area.getBottom() - step * (picture.voices[i].band + 0.5f);
            const float x = area.getX() + 6.0f + (area.getWidth() - 46.0f) * (float) i / (float) picture.voices.size();
            const float radius = 2.0f + 3.0f * juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness);
            g.setColour (look::species[i / World::perSpecies]);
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
        add (life, "food", "Food", 0.0, 4.0, 1.0, 1.0, "How fast eaten sounds grow back. The seasons still apply.", food);
        add (life, "hunger", "Hunger", 0.0, 4.0, 1.0, 1.0, "How fast health drains.", hunger);
        add (life, "predation", "Predation", 0.0, 3.0, 1.0, 1.0, "How hard the species hunt each other. A killer takes on its victim's voice.", predation);
        add (life, "flocking", "Flocking", 0.0, 3.0, 1.0, 1.0, "Cohesion, alignment and separation together.", flocking);
        add (life, "sync", "Sync", 0.0, 4.0, 1.0, 1.0, "Fireflies: how strongly neighbours of a species pull their calls together.", sync);
        add (life, "digestion", "Digestion", 0.0, 1.0, 0.35, 0.35, "How much of an agent's voice one meal replaces. 0: it keeps the sound it was born with.", digestion);

        add (grain, "grainMs", "Grain size (ms)", 0.1, 200.0, 25.0, 15.0, "Health shortens it, genes vary it.", grainMs);
        add (grain, "grainHz", "Grain rate (Hz)", 1.0, 4000.0, 40.0, 100.0, "Grains per second in each stream; low species run at half, high at double. Fast and steady is heard as a pitch.", grainHz);
        add (grain, "irregular", "Irregular", 0.0, 1.0, 0.25, 0.5, "0: a steady pulse. 1: random onsets.", irregular);
        add (grain, "shape", "Shape", 0.0, 1.0, 0.4, 0.5, "Where each grain peaks. 0 percussive, 0.5 symmetrical, 1 reversed.", shape);
        add (grain, "level", "Level", 0.0, 1.0, 0.5, 0.5, "Output level.", level);

        add (touch, "toPitch", "> Pitch (oct)", 0.0, 4.0, 0.6, 1.0, "The agent it listens to bends its reading speed, sample by sample.", toPitch);
        add (touch, "toPosition", "> Position (ms)", 0.0, 20.0, 0.0, 2.0, "The other agent shakes its read head: phase modulation of the recorded sound.", toPosition);
        add (touch, "toOnsets", "> Onsets (oct)", 0.0, 4.0, 0.0, 1.0, "The other agent pushes its grain rate up and down.", toOnsets);
        add (touch, "toLevel", "> Level", 0.0, 1.0, 0.0, 0.5, "The other agent modulates its loudness.", toLevel);

        add (touch, "genes", "Genes", 0.0, 1.0, 0.0, 0.5, "0: every agent feels the same. 1: each agent's genes set how much it feels each of these, so the patch evolves.", genes);

        add (niche, "findGap", "Find a gap", 0.0, 1.0, 0.5, 0.5, "Agents listen while they are silent and move their pitch towards quieter bands. Children inherit the place; clear callers have more young.", findGap);
        add (niche, "giveWay", "Give way", 0.0, 1.0, 0.3, 0.5, "How readily an agent holds its call back while its band is busy. Works against Sync.", giveWay);


        listenBox.addItemList ({ "Nearest", "Kin", "Prey", "Predator", "By genes" }, 1);
        listenBox.setSelectedId (1, juce::dontSendNotification);
        listenBox.setTooltip ("Who modulates each agent. By genes: each is born with a preference and passes it on.");
        listenBox.onChange = [this] { listenTo = listenBox.getSelectedId() - 1; };
        addAndMakeVisible (listenBox);

        addAndMakeVisible (view);
        addAndMakeVisible (nicheView);
        addAndMakeVisible (history);

        sound.setClickingTogglesState (true);
        sound.setColour (juce::TextButton::buttonOnColourId, look::species[1].darker (0.4f));
        sound.onClick = [this] { soundOn = sound.getToggleState(); };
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
        record.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb8433c));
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
        status.setColour (juce::Label::textColourId, look::text);
        addAndMakeVisible (status);

        setSize (1120, 880);
        if (openAudio) setAudioChannels (0, 2);
        startTimerHz (30);
    }

    ~MainComponent() override
    {
        loader.removeAllJobs (true, 20000);
        shutdownAudio();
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
        nicheView.picture = view.picture;
        if (incoming != nullptr && view.picture.habitat == incoming.get()) // the audio thread has left the old habitat
        {
            current = std::move (incoming);
            incoming = nullptr;
            describing = nullptr;
            busy = false;
        }
        if (! busy && view.picture.habitat != nullptr && describing != view.picture.habitat)
        {
            describing = view.picture.habitat;
            soundsLabel.setText (notice.isEmpty() ? describing->description : notice, juce::dontSendNotification);
            notice.clear();
        }
        history.add (view.picture);

        const auto& p = view.picture;
        std::array<int, 3> living {};
        for (size_t i = 0; i < p.world.agents.size(); ++i) living[i / World::perSpecies] += p.world.agents[i].alive;
        const auto& c = p.world.counters;
        status.setText ("Year " + juce::String ((int) (p.day / World::daysPerYear) + 1) + "  " + World::seasonName (p.yearPhase)
                            + "     low " + juce::String (living[0]) + "  mid " + juce::String (living[1]) + "  high " + juce::String (living[2])
                            + "     born " + juce::String (c.births) + "  hunted " + juce::String (c.hunted) + "  starved " + juce::String (c.starved)
                            + "  old age " + juce::String (c.oldAge) + "     CPU " + juce::String (juce::roundToInt (100.0 * cpu.getLoadAsProportion())) + "%",
                        juce::dontSendNotification);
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
        g.setColour (look::dim);
        g.setFont (14.0f);
        g.drawText ("LIFE", lifeTitle, juce::Justification::left);
        g.drawText ("GRAINS", grainTitle, juce::Justification::left);
        g.drawText ("NICHE", nicheTitle, juce::Justification::left);
        g.drawText ("AGENTS MODULATE EACH OTHER, listening to", touchTitle, juce::Justification::left);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (30);
        const auto place = [&top] (juce::Component& c, int width) { c.setBounds (top.removeFromLeft (width)); top.removeFromLeft (8); };
        place (sound, 80);
        place (record, 80);
        place (restart, 90);
        place (loadButton, 100);
        place (save, 100);
        place (presetBox, 210);
        place (returns, 130);
        setup.setBounds (top.removeFromRight (100));
        auto line = r.removeFromTop (28);
        soundsLabel.setBounds (line.removeFromRight (line.getWidth() * 2 / 5));
        status.setBounds (line);
        r.removeFromTop (4);

        constexpr int title = 22, rowHeight = 124;
        auto second = r.removeFromBottom (rowHeight), first = r.removeFromBottom (rowHeight);
        auto left = first.removeFromLeft (first.getWidth() * 7 / 9);
        lifeTitle = left.removeFromTop (title);
        nicheTitle = first.removeFromTop (title);
        layout (left, life);
        layout (first, niche);

        left = second.removeFromLeft (second.getWidth() / 2);
        grainTitle = left.removeFromTop (title);
        touchTitle = second.removeFromTop (title);
        listenBox.setBounds (touchTitle.withTrimmedLeft (300).withWidth (120).reduced (0, 1));
        layout (left, grain);
        layout (second, touch);

        r.removeFromBottom (4);
        history.setBounds (r.removeFromBottom (60));
        r.removeFromBottom (8);
        nicheView.setBounds (r.removeFromRight (250));
        r.removeFromRight (8);
        view.setBounds (r);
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
        p.world.hunger = hunger;
        p.world.predation = predation;
        p.world.flocking = flocking;
        p.world.sync = sync;
        p.world.digestion = digestion;
        p.world.speciesReturn = speciesReturn;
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
        pictures.publish();
    }

    void writeTape()
    {
        const float* const channels[] { tape[0].data(), tape[1].data() };
        if (taped > 0) recorder.write (channels, taped);
        taped = 0;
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

    juce::uint32 nextSeed() { return ++worldNumber * 7919u + firstSeed; }

    std::shared_ptr<Habitat> current, incoming;    // owned by the message thread
    Habitat* playing;                              // used by the audio thread
    std::atomic<Habitat*> arriving { nullptr };    // message thread to audio thread
    const Habitat* describing = nullptr;
    bool busy = false;
    const juce::uint32 firstSeed;
    std::atomic<juce::uint32> worldNumber { 0 };

    std::atomic<float> timeSpeed, food, hunger, predation, flocking, sync, digestion;
    std::atomic<float> grainMs, grainHz, irregular, shape, level, toPitch, toPosition, toOnsets, toLevel, genes;
    std::atomic<float> findGap, giveWay;
    std::atomic<int> listenTo { 0 };
    std::atomic<bool> speciesReturn { true }, restartRequested { false }, soundOn { false };

    double sampleRate = 48000.0, sincePicture = 0;
    float gate = 0.0f, change = 1.0f;
    std::array<std::array<float, 512>, 2> tape {};
    int taped = 0;
    Latest<Picture> pictures;
    juce::AudioProcessLoadMeasurer cpu;

    WorldView view;
    NicheView nicheView;
    History history;
    std::map<juce::String, Knob*> knobs; // by preset name
    juce::OwnedArray<Knob> life, grain, niche, touch;
    juce::ComboBox listenBox, presetBox;
    juce::Array<juce::File> presetFiles;
    juce::String notice;
    juce::TextButton sound { "Sound" }, record { "Record" }, save { "Save moment" }, restart { "New world" }, loadButton { "Load sounds" }, setup { "Audio setup" };
    juce::ToggleButton returns { "Species return" };
    juce::Label status, soundsLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> lifeTitle, grainTitle, nicheTitle, touchTitle;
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

    void shutdown() override { window.reset(); }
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
                                                         && std::abs (a.health - b.health) < 1.0e-4f && std::abs (a.dna[Agent::feelsLevel] - b.dna[Agent::feelsLevel]) < 1.0e-6f));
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

    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (AuspexApp)
