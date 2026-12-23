#include "Gatherer.h"
#include "Inspector.h"
#include "Lineage.h"
#include "Patches.h"
#include "Preset.h"
#include "Recorder.h"
#include "Views.h"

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
        add (life, "food", "Food", 0.0, 4.0, 1.0, 1.0, "How much light the world gives, and how fast eaten recordings grow back when Diet is below 1. The seasons still apply.", food);
        add (life, "hunger", "Hunger", 0.0, 4.0, 1.0, 1.0, "How fast health drains.", hunger);
        add (life, "predation", "Predation", 0.0, 3.0, 1.0, 1.0, "How hard the species hunt each other, and how fast they feed on each other's voices.", predation);
        add (life, "flocking", "Flocking", 0.0, 3.0, 1.0, 1.0, "Cohesion, alignment and separation together.", flocking);
        add (life, "sync", "Sync", 0.0, 4.0, 1.0, 1.0, "Fireflies: how strongly neighbours of a species pull their calls together.", sync);
        add (life, "stages", "Stages", 0.0, 1.0, 0.5, 0.5, "How long the young take to grow up. A larva only clicks; in its cocoon it hums one frozen moment while its voice dissolves into what it last ate; then it sings. 0: born grown.", stages);
        add (life, "digestion", "Digestion", 0.0, 1.0, 0.35, 0.35, "How much of an agent's voice one meal replaces. 0: it keeps the sound it was born with.", digestion);

        add (life, "transform", "Transform", 0.0, 1.0, 0.6, 0.5, "How strongly agents change what they bite off before they sing it. Each stretches, folds or shatters as its genes say, so ways of digesting evolve. 0: they only filter it.", transform);
        add (life, "duets", "Duets", 0.0, 1.0, 0.5, 0.5, "How readily two of a kind pair up. They sing in turns, and their children mix the genes of both. One that is left goes on leaving room for the other for a while.", duets);
        add (life, "taste", "Taste", 0.0, 1.0, 0.7, 0.5, "0: every sound feeds alike. Up: agents born picky seek the timbres they like and thrive on them; children inherit the taste.", taste);
        add (life, "huntByEar", "Hunt by ear", 0.0, 1.0, 0.5, 0.5, "0: hunters see. 1: they find mostly those who call, but the silent hardly breed.", huntByEar);

        add (life, "diet", "Diet", 0.0, 1.0, 1.0, 0.5, "1: each species lives on the voices of the next, takes pieces of them and sings them on; your recordings only seed the world. 0: they eat the recordings.", diet);
        add (life, "remains", "Remains", 0.0, 1.0, 0.5, 0.5, "How often an agent that dies leaves the last of its song where it fell, as food. Uneaten, it fades in 120 days.", remains);

        add (sky, "weather", "Weather", 0.0, 1.0, 0.4, 0.5, "Fronts cross the map. Wind scatters grains, rain fills a band, cold slows and lowers, fog dulls and shortens hearing. The seasons set the odds.", weather);
        add (sky, "change", "Change", 0.0, 1.0, 0.4, 0.5, "How often the weather comes and how quickly it moves on.", restless);
        add (sky, "skySound", "Its sound", 0.0, 1.0, 0.5, 0.5, "How loud rain and wind are. Rain is drops that fall where it rains, and an agent that is hit rings. Gusts cross the map and tear at the voices they pass. 0: weather is silent, and only moves agents and their songs.", skySound);

        add (grain, "grainMs", "Size (ms)", 0.1, 200.0, 25.0, 15.0, "Health shortens it, genes vary it.", grainMs);
        add (grain, "grainHz", "Rate (Hz)", 1.0, 4000.0, 40.0, 100.0, "Grains per second in each stream; low species run at half, high at double. Fast and steady is heard as a pitch.", grainHz);
        add (grain, "irregular", "Irregular", 0.0, 1.0, 0.25, 0.5, "0: a steady pulse. 1: random onsets.", irregular);
        add (grain, "shape", "Shape", 0.0, 1.0, 0.4, 0.5, "Where each grain peaks. 0 percussive, 0.5 symmetrical, 1 reversed.", shape);
        add (grain, "level", "Level", 0.0, 1.0, 0.5, 0.5, "Output level.", level);

        add (voice, "song", "Song", 0.0, 1.0, 0.8, 0.5, "0: single calls. Up: whole phrases. Children inherit them, neighbours learn from each other with small mistakes, and groups drift into dialects.", song);
        add (voice, "throat", "Throat", 0.0, 1.0, 0.6, 0.5, "How much agents sing with throats of their own, from frog-like to bird-like, instead of only replaying what they ate. Who has one, and what kind, is inherited. What they ate moves it. It costs them energy.", throat);
        add (voice, "fuse", "Fuse", 0.0, 1.0, 0.4, 0.5, "How readily a tight flock sings as one: its grains fall on one common pulse, which is heard as a pitch. Each comes in fractions of a sample early or late by where it is, so the shape of the flock is the colour of the tone.", fuse);
        add (voice, "body", "Body", 0.0, 1.0, 0.5, 0.5, "Each agent sings through three resonances of its own, like a throat or a shell. Size, shape and ring are inherited, so families keep a voice.", body);

        add (around, "space", "Space", 0.0, 1.0, 0.3, 0.5, "How much of the place is heard. Far agents are duller and send more into it. The agents hear it too.", space);
        add (around, "decay", "Decay (s)", 0.2, 12.0, 2.0, 2.5, "How long the place rings.", decay);
        add (around, "ground", "Ground", 0.0, 1.0, 0.5, 0.5, "How strongly a place colours whoever sings in it. What is sung and eaten somewhere slowly gives that place its own resonance.", ground);
        add (around, "memory", "Memory (d)", 10.0, 2000.0, 180.0, 180.0, "Days until the ground has forgotten most of what it heard. A year has 360. Long memories outlive everyone who made them.", memory);

        add (you, "yourEar", "Your ear (Hz)", 90.0, 16000.0, 1000.0, 1200.0, "Where you feed. You live on what your prey sings around here, and go hungry if nobody does.", yourEar);
        add (you, "hearYou", "Hear you", 0.0, 1.0, 0.0, 0.5, "How much of your own voice comes out of the speakers. Use headphones, or it will howl. What you have eaten is always heard.", hearYou);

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
        for (auto* k : you) k->setAccent (look::text);
        for (auto* k : sky) k->setAccent (juce::Colour (0xff7fa8d8));
        for (auto* k : touch) k->setAccent (look::species[2]);

        listenBox.addItemList ({ "Nearest", "Kin", "Prey", "Predator", "By genes" }, 1);
        listenBox.setSelectedId (1, juce::dontSendNotification);
        listenBox.setTooltip ("Who modulates each agent. By genes: each is born with a preference and passes it on.");
        listenBox.onChange = [this] { listenTo = listenBox.getSelectedId() - 1; };
        addAndMakeVisible (listenBox);

        addAndMakeVisible (view);
        view.backdrop = [this] { return sideArea.translated (-view.getX(), -view.getY()); };
        addAndMakeVisible (nicheView);
        addChildComponent (agentView);
        addChildComponent (speciesView);
        addChildComponent (lineageView);
        for (int i = 0; i < 4; ++i)
        {
            auto* t = tabs.add (new juce::TextButton (juce::StringArray { "Spectrum", "Agent", "Species", "Lineage" }[i]));
            t->setColour (juce::TextButton::buttonOnColourId, look::text);
            t->onClick = [this, i] { showTab (i); };
            addAndMakeVisible (t);
        }
        view.onWalk = [this] (float x, float y) { youX = x; youY = y; view.goal = { x, y }; };
        view.onChoose = [this] (int agent) { choose (agent); };
        agentView.onSolo = [this] (bool on) { solo = on ? agentView.getChosen() : -1; };
        showTab (0);
        addAndMakeVisible (history);

        sound.setClickingTogglesState (true);
        sound.onClick = [this] { soundOn = sound.getToggleState(); };
        listen.setTooltip ("Sounds in the room become food. Use headphones, or the world will also hear itself. Nothing from the microphone is saved to disk.");
        listen.setColour (juce::TextButton::buttonOnColourId, look::species[0]);
        listen.onClick = [this] { setListening (! listening, true); };
        addAndMakeVisible (listen);
        join.setTooltip ("Become one of them. Your voice or instrument is the body's voice: it can be hunted, bitten and sung back. Drag yourself, or double-click where you want to go.");
        join.onClick = [this] { showJoining(); };
        addAndMakeVisible (join);
        restart.setTooltip ("A new world with new agents.");
        restart.onClick = [this] { restartRequested = true; };
        returns.setToggleState (true, juce::dontSendNotification);
        returns.setTooltip ("On: an extinct species comes back after 30 days. Off: extinction is final, and the collapse is the piece.");
        returns.onClick = [this] { speciesReturn = returns.getToggleState(); };
        setup.onClick = [this] { showSetup(); };
        layoutButton.setTooltip ("Stereo, or four or eight speakers in a circle around you. You sit in the middle of the map, facing its top.");
        layoutButton.onClick = [this] { showLayouts(); };
        addAndMakeVisible (layoutButton);
        loadButton.setTooltip ("Build a new world from a folder of recordings. You can also drop a folder or a sound file on the window.");
        loadButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a folder of recordings", lastFolder() == starterSounds() ? juce::File::getSpecialLocation (juce::File::userMusicDirectory) : lastFolder());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& c) { if (c.getResult().exists()) load (c.getResult()); });
        };
        addAndMakeVisible (loadButton);
        record.setTooltip ("Record to a WAV file in Music/Swarmscape. It records even while Sound is off.");
        record.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5675c));
        record.onClick = [this] { toggleRecording(); };
        addAndMakeVisible (record);
        patchButton.setTooltip ("Patches set the knobs of the world you have, without restarting it. Moments bring back a whole world.");
        patchButton.onClick = [this] { showPatches(); };
        previous.onClick = [this] { stepPatch (-1); };
        next.onClick = [this] { stepPatch (1); };
        save.onClick = [this] { showSaving(); };
        for (auto* b : { &patchButton, &previous, &next, &save }) addAndMakeVisible (b);
        patches.find();
        soundsLabel.setColour (juce::Label::textColourId, look::dim);
        soundsLabel.setJustificationType (juce::Justification::right);
        addAndMakeVisible (soundsLabel);
        addAndMakeVisible (sound);
        addAndMakeVisible (restart);
        addAndMakeVisible (returns);
        addAndMakeVisible (setup);
        soundsLabel.setFont (SwarmLook::font (13.0f));
        gatherer.live (current);

        setSize (1440, 920);
        if (openAudio) { gatherer.start(); if (const int n = settings().getIntValue ("speakers"); n == 4 || n == 8) ring = n; pairs = settings().getBoolValue ("speakerPairs"); setAudioChannels (0, outputs()); showSpeakers(); }
        startTimerHz (30);
    }

    ~MainComponent() override
    {
        loader.removeAllJobs (true, 20000);
        shutdownAudio();
        gatherer.stop();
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
            settings().setValue ("folder", soundsToText (source));
            settings().saveIfNeeded();
        }
        made->engine.prepare (sampleRate);
        if (preset) apply (*preset, *made);
        busy = true;
        incoming = std::move (made);
        arriving = incoming.get();
    }

    // ---- Looking closer ----
    void showTab (int tab)
    {
        for (int i = 0; i < 4; ++i) tabs[i]->setToggleState (i == tab, juce::dontSendNotification);
        nicheView.setVisible (tab == 0);
        agentView.setVisible (tab == 1);
        speciesView.setVisible (tab == 2);
        lineageView.setVisible (tab == 3);
    }

    void choose (int agent)
    {
        solo = -1; // the next one starts among the others again
        agentView.choose (agent, view.picture);
        view.chosen = agent;
        if (agent >= 0 && ! lineageView.isVisible()) showTab (1);
    }

    // ---- Microphone ----
    void setListening (bool on, bool withDevice)
    {
        listening = on;
        listen.setToggleState (on, juce::dontSendNotification);
        silentFor = 0;
        if (withDevice) openInput();
    }

    // The input is only open while Listen is on or you have joined. macOS asks for permission the first time.
    void openInput()
    {
        const bool on = listening || youIn >= 0;
        inputLevel = 0;
        if (on == inputOpen) return;
        inputOpen = on;
        const auto state = deviceManager.createStateXml();
        setAudioChannels (on ? 1 : 0, outputs(), state.get());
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
    }

    // ---- Speakers ----
    int outputs() const { return ring > 0 ? ring.load() : 2; }
    int openOutputs() { const auto* d = deviceManager.getCurrentAudioDevice(); return d == nullptr ? 0 : d->getActiveOutputChannels().countNumberOfSetBits(); }

    void showLayouts()
    {
        juce::PopupMenu menu;
        const bool free = ! recorder.isRecording(); // a file can't change its number of channels
        if (! free) menu.addSectionHeader ("Not while recording");
        for (const int n : { 0, 4, 8 }) menu.addItem (n == 0 ? "Stereo" : n == 4 ? "Quad: four around you" : "Octo: eight around you", free, ring == n, [this, n] { setSpeakers (n, pairs, true); });
        menu.addSeparator();
        menu.addItem ("Outputs run clockwise from the front left", free && ring > 0, ! pairs, [this] { setSpeakers (ring, false, true); });
        menu.addItem ("Outputs run in left and right pairs, front to back", free && ring > 0, pairs, [this] { setSpeakers (ring, true, true); });
        menu.addSeparator();
        menu.addItem ("Play noise from each speaker in turn", openOutputs() >= outputs(), false, [this] { testFrom = 0; });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (layoutButton));
    }

    void setSpeakers (int count, bool inPairs, bool withDevice)
    {
        const bool reopen = count != ring;
        ring = count;
        pairs = inPairs;
        if (withDevice)
        {
            settings().setValue ("speakers", count);
            settings().setValue ("speakerPairs", inPairs);
            settings().saveIfNeeded();
            if (reopen)
            {
                const auto state = deviceManager.createStateXml();
                setAudioChannels (inputOpen ? 1 : 0, outputs(), state.get());
                auto s = deviceManager.getAudioDeviceSetup();
                s.useDefaultOutputChannels = true; // the first ones; Audio setup can choose others
                deviceManager.setAudioDeviceSetup (s, true);
            }
        }
        showSpeakers();
        if (withDevice && openOutputs() < outputs()) say ((count == 4 ? "Quad" : "Octo") + juce::String (" needs ") + juce::String (count) + " outputs and this device has " + juce::String (openOutputs()) + ": playing stereo");
    }

    void showSpeakers() { layoutButton.setButtonText (ring == 0 ? "Stereo" : ring == 4 ? "Quad" : "Octo"); }

    // ---- You ----
    void showJoining()
    {
        juce::PopupMenu menu;
        for (int s = 0; s < 3; ++s) menu.addItem ("Join the " + look::name (s) + ", who eat " + look::name ((s + 1) % 3) + " and are eaten by " + look::name ((s + 2) % 3), true, youIn == s, [this, s] { joinIn (s, true); });
        if (youIn >= 0) { menu.addSeparator(); menu.addItem ("Leave the world", [this] { joinIn (-1, true); }); }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (join));
    }

    void joinIn (int species, bool withDevice)
    {
        youIn = species;
        silentFor = 0;
        if (species >= 0)
        {
            knobs["hearYou"]->setValue (0.0); // never howl at someone who has just walked in
            if (current != nullptr) knobs["yourEar"]->setValue (current->bank->niche[(size_t) ((species + 1) % 3)]);
        }
        join.setToggleState (species >= 0, juce::dontSendNotification);
        if (species >= 0) join.setColour (juce::TextButton::buttonOnColourId, look::species[(size_t) species]);
        join.setButtonText (species >= 0 ? "You: " + look::name (species) : juce::String ("Join"));
        if (withDevice) openInput();
    }

    // Knobs that belong to you and your room, not to the world: patches leave them alone.
    static bool personal (const juce::String& id) { return id == "level" || id == "yourEar" || id == "hearYou"; }

    void say (const juce::String& text) { soundsLabel.setText (text, juce::dontSendNotification); }

    const auto& liveSounds() const { return view.picture.live; }

    Gatherer gatherer;

    // ---- Moments: a whole world ----
    Preset capture (bool withWorld = true) const
    {
        Preset p;
        p.hasWorld = withWorld;
        for (const auto& [id, knob] : knobs) if (! personal (id) || (withWorld && id == "level")) p.knobs[id] = knob->getValue();
        p.listenTo = listenTo;
        p.speciesReturn = speciesReturn;
        if (! withWorld) return p;

        p.world = view.picture.world;
        if (view.picture.habitat == nullptr) return p;
        p.sounds = soundsToText (view.picture.habitat->source);
        p.soundCount = (int) view.picture.habitat->bank->units.size();
        // What the dead left and what agents bit out of each other belongs to the moment too, unless it holds something from the room.
        for (int id = SoundSet::firstRemains; id < SoundSet::maxSounds; ++id)
            if (const auto* u = view.picture.unit (id); u != nullptr && ! u->fromRoom)
            {
                bool used = id < SoundSet::maxEdible && p.world.ripe[(size_t) id];
                for (const auto& a : p.world.agents) used |= a.alive && (a.sound == id || a.meal == id);
                if (! used) continue;
                p.remains[id] = *u;
                for (const auto& step : view.picture.habitat->lineOf (u->uid)) { p.ancestry[step->uid] = *step; p.ancestry[step->uid].audio = nullptr; }
            }
        return p;
    }

    // Sets the knobs and puts a new habitat at the saved moment. If the sounds are no longer the same ones, its own fresh world stays.
    void apply (const Preset& p, Habitat& habitat)
    {
        gliding.clear();
        patches.current = -1;
        // Moments from before these knobs should still sound as they did.
        for (const auto& [id, value] : { std::pair { "agents", 48.0 }, { "song", 0.0 }, { "body", 0.0 }, { "space", 0.0 }, { "weather", 0.0 }, { "remains", 0.0 }, { "diet", 0.0 }, { "ground", 0.0 }, { "transform", 0.0 }, { "throat", 0.0 }, { "duets", 0.0 }, { "stages", 0.0 }, { "fuse", 0.0 }, { "skySound", 0.0 } }) knobs[id]->setValue (value);
        for (const auto& [id, value] : p.knobs)
            if (const auto knob = knobs.find (id); knob != knobs.end()) knob->second->setValue (value);
        applySwitches (p);
        if (p.soundCount == (int) habitat.bank->units.size())
        {
            for (const auto& [uid, step] : p.ancestry) habitat.adopt (step);
            for (const auto& [id, unit] : p.remains) habitat.engine.getWorld().putBack (id, habitat.keep (unit));
            habitat.engine.getWorld().restore (p.world);
        }
        else notice = "The sounds have changed since this moment was saved: knobs restored, new world";
    }

    void applySwitches (const Preset& p)
    {
        listenBox.setSelectedId (p.listenTo + 1, juce::sendNotificationSync);
        returns.setToggleState (p.speciesReturn, juce::dontSendNotification);
        speciesReturn = p.speciesReturn;
    }

    void openMoment (const juce::File& file)
    {
        if (busy) return;
        notice.clear();
        const auto p = Preset::fromJson (file.loadFileAsString());
        if (! p || ! p->hasWorld) { say ("Not a saved moment: " + file.getFileName()); return; }
        choose (-1);

        const juce::File source = soundsFromText (p->sounds);
        if (view.picture.habitat != nullptr && source == current->source)
            loaded ({}, std::make_shared<Habitat> (current->bank, nextSeed(), current->description, source), p);
        else if (p->sounds.isEmpty())
            loaded ({}, std::make_shared<Habitat> (std::make_shared<const SoundBank> (SoundBank::builtIn()), nextSeed(), "Built-in sounds", juce::File()), p);
        else if (source.exists())
            load (source, p);
        else
            say ("Can't find this moment's sounds: " + p->sounds);
    }

    // ---- Patches: only the knobs ----
    void usePatch (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) patches.all.size())) return;
        const auto p = patches.load (index);
        if (! p) { say ("Could not read this patch"); return; }
        patches.current = index;
        patches.content = *p;
        for (const char* id : { "level", "yourEar", "hearYou" }) patches.content.knobs.erase (id);
        // Anything the patch doesn't mention goes back to where it starts.
        gliding.clear();
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (const auto& [id, knob] : knobs)
        {
            if (personal (id)) continue;
            const auto found = patches.content.knobs.find (id);
            const double to = found != patches.content.knobs.end() ? found->second : knob->getStart();
            patches.content.knobs[id] = to;
            gliding[id] = { knob->getProportion(), knob->proportionOf (to), now };
        }
        applySwitches (*p);
        glide();
    }

    void stepPatch (int by)
    {
        const int n = (int) patches.all.size();
        if (n > 0) usePatch (patches.current < 0 ? (by > 0 ? 0 : n - 1) : (patches.current + by + n) % n);
    }

    // Moves the knobs towards a patch. A knob you take hold of is yours.
    void glide()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (auto it = gliding.begin(); it != gliding.end();)
        {
            auto& knob = *knobs[it->first];
            const auto& [from, to, began] = it->second;
            const double t = patches.glideSeconds <= 0 ? 1.0 : juce::jmin (1.0, (now - began) / (1000.0 * patches.glideSeconds));
            const bool mine = knob.isHeld();
            if (! mine) { if (t >= 1) knob.setValue (patches.content.knobs[it->first]); else knob.setProportion (from + (to - from) * t * t * (3 - 2 * t)); }
            it = mine || t >= 1 ? gliding.erase (it) : std::next (it);
        }

        juce::String name = patches.current < 0 ? juce::String ("Patches") : patches.all[(size_t) patches.current].name;
        if (patches.current >= 0 && gliding.empty())
        {
            bool changed = listenTo != patches.content.listenTo || speciesReturn != patches.content.speciesReturn;
            for (const auto& [id, value] : patches.content.knobs)
                if (const auto k = knobs.find (id); k != knobs.end()) changed |= std::abs (k->second->getProportion() - k->second->proportionOf (value)) > 0.002;
            if (changed) name << " *";
        }
        patchButton.setButtonText (name);
    }

    void showPatches()
    {
        patches.find();
        juce::PopupMenu menu, speed;
        bool own = false;
        menu.addSectionHeader ("Starter patches");
        for (int i = 0; i < (int) patches.all.size(); ++i)
        {
            const auto& patch = patches.all[(size_t) i];
            if (! own && patch.file != juce::File()) { own = true; menu.addSectionHeader ("Your patches"); }
            menu.addItem (patch.name, true, i == patches.current, [this, i] { usePatch (i); });
        }
        menu.addSectionHeader ("Moments");
        if (patches.moments.isEmpty()) menu.addItem ("None saved yet", false, false, nullptr);
        for (const auto& file : patches.moments) menu.addItem (file.getFileNameWithoutExtension(), [this, file] { openMoment (file); });
        menu.addSeparator();
        for (const double s : { 0.0, 2.0, 8.0, 30.0 })
            speed.addItem (s <= 0 ? juce::String ("At once") : "Over " + juce::String ((int) s) + " seconds", true, std::abs (patches.glideSeconds - s) < 0.1, [this, s] { patches.glideSeconds = s; });
        menu.addSubMenu ("Move to a patch", speed);
        menu.addItem ("Show the files", [] { Patches::home().createDirectory(); Patches::home().revealToUser(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (patchButton));
    }

    void showSaving()
    {
        juce::PopupMenu menu;
        if (patches.current >= 0 && patches.all[(size_t) patches.current].file != juce::File())
        {
            const auto patch = patches.all[(size_t) patches.current];
            menu.addItem ("Save changes to \"" + patch.name + "\"", [this, file = patch.file] { savePatch (file, capture (false)); });
        }
        menu.addItem ("Save knobs as a patch...", [this] { askWhere ("Save patch", Patches::folder(), "My patch", "swarmpatch", capture (false)); });
        // The moment is caught now, not when the name has been typed.
        menu.addItem ("Save this moment...", [this, moment = std::make_shared<Preset> (capture())] { askWhere ("Save this moment", Patches::home(), timeStamp(), "swarmscape", *moment); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (save));
    }

    void savePatch (const juce::File& file, const Preset& p)
    {
        if (! file.replaceWithText (p.toJson())) { say ("Could not save " + file.getFileName()); return; }
        patches.find();
        if (p.hasWorld) return;
        for (int i = 0; i < (int) patches.all.size(); ++i)
            if (patches.all[(size_t) i].file == file) { patches.current = i; patches.content = p; }
    }

    void askWhere (const juce::String& title, const juce::File& folder, const juce::String& name, const juce::String& type, Preset p)
    {
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (title, folder.getChildFile (name + "." + type), "*." + type);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, type, p] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) savePatch (c.getResult().withFileExtension (type), p); });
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
        const auto file = Patches::home().getChildFile ("Swarmscape " + timeStamp() + ".wav");
        if (! recorder.start (file, sampleRate, outputs())) { soundsLabel.setText ("Could not write to " + Patches::home().getFullPathName(), juce::dontSendNotification); return; }
        file.withFileExtension ("swarmscape").replaceWithText (capture().toJson());
        patches.find();
        record.setToggleState (true, juce::dontSendNotification);
    }

    Recorder recorder;

    static juce::PropertiesFile& settings()
    {
        static juce::PropertiesFile file ([]
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "Swarmscape";
            o.filenameSuffix = "settings";
            o.osxLibrarySubFolder = "Application Support";
            return o;
        }());
        return file;
    }

    // From when the app was called Auspex.
    static juce::String oldFolder()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Auspex";
        o.filenameSuffix = "settings";
        o.osxLibrarySubFolder = "Application Support";
        const auto file = o.getDefaultFile();
        return file.existsAsFile() ? juce::PropertiesFile (file, o).getValue ("folder") : juce::String();
    }

    static juce::File lastFolder()
    {
        const auto path = settings().getValue ("folder", oldFolder());
        const auto folder = soundsFromText (path);
        return folder.exists() ? folder : starterSounds(); // the first time, or when the folder has gone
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

        if (listening && info.buffer->getNumChannels() > 0) gatherer.push (info.buffer->getReadPointer (0, info.startSample), info.numSamples, sampleRate);

        // The input arrives in the buffer that the output is written to, so each sample is read before it is replaced.
        const float* const input = (listening || youIn >= 0) && info.buffer->getNumChannels() > 0 ? info.buffer->getReadPointer (0, info.startSample) : nullptr;
        if (input != nullptr)
        {
            float top = inputLevel.load() * 0.9f;
            for (int i = 0; i < info.numSamples; ++i) top = juce::jmax (top, std::abs (input[i]));
            inputLevel = top;
        }

        const auto p = readParams();
        const float fade = (float) (1.0 / (0.03 * sampleRate));
        const int channels = info.buffer->getNumChannels();
        const bool wide = p.ring > 0 && channels >= p.ring, inPairs = pairs;
        const int heard = wide ? p.ring : 2;
        const float fall = (float) std::exp (-1.0 / (0.15 * sampleRate));
        if (testFrom.exchange (-1) >= 0) testing = 0;
        for (int n = 0; n < info.numSamples; ++n)
        {
            float l = 0, r = 0;
            // Between two habitats the sound goes through silence; the Sound button is a separate fade, which recordings ignore.
            if (change <= 0.0f && arriving.load (std::memory_order_relaxed) != nullptr) playing = arriving.exchange (nullptr);
            change += juce::jlimit (-fade, fade, (arriving.load (std::memory_order_relaxed) == nullptr ? 1.0f : 0.0f) - change);
            gate += juce::jlimit (-fade, fade, (soundOn ? 1.0f : 0.0f) - gate);
            playing->engine.processSample (p, l, r, input != nullptr ? input[n] : 0.0f);
            // Without enough outputs the ring is still worked out, for recordings and the map, and you hear the stereo mix.
            const auto& round = playing->engine.speakers();
            std::array<float, swarmscape::Ring::most> out { l, r };
            if (p.ring > 0) for (int i = 0; i < p.ring; ++i) tape[(size_t) swarmscape::Ring::output (i, p.ring, inPairs)][(size_t) taped] = round[(size_t) i] * change;
            else { tape[0][(size_t) taped] = l * change; tape[1][(size_t) taped] = r * change; }
            if (wide) out = round;
            const auto& chorus = playing->engine.getChorus();
            for (size_t s = 0; s < 3; ++s) choir[s][(size_t) taped] = chorus[s] * change;
            if (++taped == (int) tape[0].size()) writeTape();

            for (int i = 0; i < heard; ++i) out[(size_t) i] *= change * gate;
            player.next (out.data(), heard, p.level, sampleRate);
            if (testing >= 0) testing = noise (out, heard, testing);
            for (int i = 0; i < p.ring; ++i) speakerLevels[(size_t) i] = juce::jmax (speakerLevels[(size_t) i] * fall, std::abs (wide ? out[(size_t) i] : round[(size_t) i] * change));
            if (channels == 1) info.buffer->setSample (0, info.startSample + n, 0.5f * (out[0] + out[1]));
            else for (int i = 0; i < heard; ++i) info.buffer->setSample (swarmscape::Ring::output (i, heard, inPairs), info.startSample + n, out[(size_t) i]);
        }
        writeTape();
        for (int i = channels == 1 ? 1 : heard; i < channels; ++i) info.buffer->clear (i, info.startSample, info.numSamples); // it may still hold the microphone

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
            gatherer.live (current);
        }
        if (! busy && view.picture.habitat != nullptr && describing != view.picture.habitat)
        {
            describing = view.picture.habitat;
            soundsLabel.setText (notice.isEmpty() ? describing->description : notice, juce::dontSendNotification);
            notice.clear();
        }
        history.add (view.picture);
        speciesView.add (view.picture);
        agentView.update (view.picture);
        view.chosen = agentView.getChosen();
        lineageView.update (view.picture, view.chosen);
        if (view.picture.habitat != nullptr && current != nullptr && view.picture.habitat == current.get()) current->day = view.picture.day;
        if (view.chosen < 0) solo = -1;
        glide();

        if (inputOpen)
        {
            // Exact silence means macOS is withholding the microphone.
            silentFor = inputLevel > 0 ? 0 : silentFor + 1;
            if (silentFor == 120) say ("No sound from the microphone: check System Settings, Privacy & Security, Microphone");
        }
        repaint (statusArea);
        if (recorder.isRecording())
        {
            const int t = (int) recorder.seconds();
            record.setButtonText (juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2) + (recorder.hasDropped() ? " !" : ""));
        }
        view.repaint();
        for (juce::Component* c : { (juce::Component*) &nicheView, (juce::Component*) &agentView, (juce::Component*) &speciesView, (juce::Component*) &lineageView }) if (c->isVisible()) c->repaint();
        history.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::background);
        g.setFont (SwarmLook::font (22.0f, true));
        g.setColour (look::text);
        g.drawText ("swarmscape", nameArea, juce::Justification::centredLeft);
        paintStatus (g);

        for (const auto& [title, area, colour] : { std::tuple { "LIFE", lifeArea, look::species[1] }, { "NICHE", nicheArea, look::text }, { "GRAINS", grainArea, look::species[0] }, { "VOICE", voiceArea, look::species[1] }, { "PLACE", aroundArea, look::text }, { "WEATHER", skyArea, juce::Colour (0xff7fa8d8) }, { "YOU", youArea, look::text },
                                                   { "MODULATION     listening to", touchArea, look::species[2] } })
        {
            g.setColour (look::panel);
            g.fillRoundedRectangle (area.toFloat(), 10.0f);
            g.setColour (colour);
            g.setFont (SwarmLook::font (12.0f, true));
            g.drawText (title, area.withHeight (28).withTrimmedLeft (14), juce::Justification::centredLeft);
        }
    }

    void paintStatus (juce::Graphics& g)
    {
        const auto& p = view.picture;
        auto r = statusArea.toFloat();
        const auto write = [&] (const juce::String& text, juce::Colour colour, float gap)
        {
            const auto font = SwarmLook::font (14.0f);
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
        if (youIn >= 0)
        {
            write ("you", look::species[(size_t) youIn.load()], 4);
            write (p.alive (p.world.you) ? "health " + juce::String (juce::roundToInt (p.world.agents[(size_t) p.world.you].health)) : p.world.youReturnIn > 0 ? "dead, back in " + juce::String (juce::roundToInt (std::ceil (p.world.youReturnIn))) + " days" : juce::String ("waiting for a place"), look::text, 14);
        }
        if (! listening && youIn < 0) return;
        write ("mic", look::species[0], 6);
        const auto meter = juce::Rectangle<float> (r.getX(), r.getCentreY() - 2, 50, 4);
        g.setColour (look::line);
        g.fillRoundedRectangle (meter, 2);
        g.setColour (look::species[0]);
        g.fillRoundedRectangle (meter.withWidth (50 * juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (inputLevel.load(), -60.0f) / 60.0f)), 2);
        r.removeFromLeft (58);
        if (listening) write ("caught " + juce::String (gatherer.numCaught()), look::text, 0);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (30);
        const auto place = [&top] (juce::Component& c, int width) { c.setBounds (top.removeFromLeft (width)); top.removeFromLeft (8); };
        nameArea = top.removeFromLeft (124);
        place (sound, 76);
        place (listen, 76);
        place (join, 112);
        place (record, 80);
        top.removeFromLeft (12);
        place (restart, 96);
        place (loadButton, 106);
        top.removeFromLeft (12);
        place (previous, 34);
        place (patchButton, 170);
        place (next, 34);
        place (save, 74);
        setup.setBounds (top.removeFromRight (106));
        top.removeFromRight (8);
        layoutButton.setBounds (top.removeFromRight (78));
        auto line = r.removeFromTop (32);
        soundsLabel.setBounds (line.removeFromRight (line.getWidth() * 3 / 10));
        statusArea = line;

        constexpr int title = 28, rowHeight = 126, gap = 8;
        auto second = r.removeFromBottom (rowHeight);
        r.removeFromBottom (gap);
        auto first = r.removeFromBottom (rowHeight);
        r.removeFromBottom (gap);
        const auto fill = [] (juce::Rectangle<int> area, juce::OwnedArray<Knob>& row) { layout (area.withTrimmedTop (title).reduced (6, 0).withTrimmedBottom (6), row); };

        // Every knob gets the same width: twenty-one in the first row, nineteen in the second.
        const auto group = [&] (juce::Rectangle<int>& row, juce::Rectangle<int>& area, juce::OwnedArray<Knob>& set, int left)
        {
            area = row.removeFromLeft (row.getWidth() * set.size() / left);
            if (left > set.size()) area.removeFromRight (gap);
            fill (area, set);
        };
        group (first, lifeArea, life, 21);
        group (first, nicheArea, niche, 6);
        group (first, aroundArea, around, 4);
        group (second, grainArea, grain, 19);
        group (second, voiceArea, voice, 14);
        group (second, touchArea, touch, 10);
        group (second, skyArea, sky, 5);
        group (second, youArea, you, 2);
        returns.setBounds (lifeArea.withHeight (title).removeFromRight (140));
        listenBox.setBounds (touchArea.withHeight (title).withTrimmedLeft (190).withWidth (120).reduced (0, 3));

        // The land runs from edge to edge; the spectrogram and the river lie on top of it.
        view.setBounds (r.withX (0).withWidth (getWidth()));
        auto free = r.withPosition (r.getX(), 0);
        sideArea = r.removeFromRight (juce::jmax (380, r.getWidth() * 3 / 10)).withTrimmedBottom (4);
        auto side = sideArea;
        auto tabRow = side.removeFromTop (36).reduced (8, 5);
        for (auto* t : tabs) t->setBounds (tabRow.removeFromLeft (91).withTrimmedRight (6));
        nicheView.setBounds (side);
        agentView.setBounds (side);
        speciesView.setBounds (side);
        lineageView.setBounds (side);
        history.setBounds (r.removeFromBottom (54));
        view.open = free.withWidth (r.getWidth()).withHeight (r.getHeight());
    }

private:
    friend class SwarmscapeApp; // for its self-check

    void add (juce::OwnedArray<Knob>& row, const char* id, const char* name, double lo, double hi, double start, double middle, const char* tip, std::atomic<float>& target)
    {
        addAndMakeVisible (knobs[id] = row.add (new Knob (name, lo, hi, start, middle, tip, target)));
    }

    static void layout (juce::Rectangle<int> r, juce::OwnedArray<Knob>& knobs)
    {
        const int w = r.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (r.removeFromLeft (w).reduced (3, 0));
    }

    swarmscape::WorldEngineParams readParams() const
    {
        swarmscape::WorldEngineParams p;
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
        p.world.throat = throat;
        p.world.duets = duets;
        p.world.stages = stages;
        p.world.fuse = fuse;
        p.body = body;
        p.space = space;
        p.remains = remains;
        p.solo = solo;
        p.world.weather = weather;
        p.weatherSound = skySound;
        p.world.diet = diet;
        p.world.change = restless;
        p.decay = decay;
        p.transform = transform;
        p.ground = ground;
        p.world.memory = memory;
        p.hearYou = hearYou;
        p.world.you = youIn;
        p.world.youX = youX;
        p.world.youY = youY;
        p.world.youEar = swarmscape::Hearing::bandOf (std::log2 (yourEar.load())) / (float) (swarmscape::Hearing::numBands - 1);
        p.timeSpeed = timeSpeed;
        p.ring = ring;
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

    // Half a second of soft noise from each speaker in turn. Returns where it has got to, or -1 at the end.
    int noise (std::array<float, swarmscape::Ring::most>& out, int count, int at)
    {
        const int length = (int) (0.6 * sampleRate), sounding = (int) (0.5 * sampleRate), i = at % length;
        if (i < sounding)
        {
            const float white = noiseSource.range (-1, 1);
            noiseLow += 0.15f * (white - noiseLow);
            out[(size_t) (at / length)] += 0.5f * noiseLow * std::sin (juce::MathConstants<float>::pi * (float) i / (float) sounding);
        }
        return at + 1 < count * length ? at + 1 : -1;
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
        for (int i = 0; i < World::numAgents; ++i) p.voices[(size_t) i] = { engine.loudness (i), engine.bandOf (i), engine.linkDepth (i), engine.listeningTo (i), engine.singingAt (i), engine.holdingBack (i) };
        p.bands = engine.getHearing().share;
        p.live = world.sounds.live;
        p.serial = ++pictureCount;
        p.weather = weather;
        p.ground = ground;
        p.transform = transform;
        p.throat = throat;
        p.gusts = engine.getElements().getGusts();
        for (size_t i = 0; i < p.splashes.size(); ++i) { const auto& s = engine.getElements().getSplashes()[i]; p.splashes[i] = { s.x, s.y, (float) ((double) (engine.getElements().now() - s.at) / sampleRate) }; }
        for (int i = 0; i < World::numAgents; ++i) p.flockHz[(size_t) i] = engine.flockHz (i);
        p.ring = ring;
        p.pairs = pairs;
        p.speakers = speakerLevels;
        pictures.publish();
    }

    void writeTape()
    {
        std::array<const float*, swarmscape::Ring::most> channels {};
        for (size_t i = 0; i < channels.size(); ++i) channels[i] = tape[i].data();
        if (taped > 0) recorder.write (channels.data(), taped); // takes as many as the file has
        nicheView.spectrum.push (choir, taped);
        taped = 0;
    }

    void showSetup()
    {
        auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager, 0, inputOpen ? 1 : 0, 1, outputs(), false, false, true, false);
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
    std::atomic<float> grainMs, grainHz, irregular, shape, level, toPitch, toPosition, toOnsets, toLevel, genes, song, body, space, decay, remains, weather, restless, skySound, diet, transform, throat, duets, stages, fuse, ground, memory, yourEar, hearYou;
    std::atomic<int> youIn { -1 };               // the species you play in, or -1
    std::atomic<float> youX { 0 }, youY { 0 }, inputLevel { 0 };
    bool inputOpen = false;
    std::atomic<int> ring { 0 }, testFrom { -1 };  // speakers around the listener, 0 for stereo; asks for the test
    std::atomic<bool> pairs { false };
    int testing = -1;                              // audio thread, as are the next three
    float noiseLow = 0;
    swarmscape::Random noiseSource { 5 };
    swarmscape::Ring::Gains speakerLevels {};
    std::atomic<int> solo { -1 };
    std::atomic<float> findGap, giveWay;
    std::atomic<int> listenTo { 0 };
    std::atomic<bool> speciesReturn { true }, restartRequested { false }, soundOn { false }, listening { false };

    double sampleRate = 48000.0, sincePicture = 0;
    float gate = 0.0f, change = 1.0f;
    std::array<std::array<float, 512>, swarmscape::Ring::most> tape {}; // stereo, or one for each speaker
    std::array<std::array<float, 512>, 3> choir {}; // each species on its own, for the spectrogram
    int taped = 0;
    Latest<Picture> pictures;
    juce::AudioProcessLoadMeasurer cpu;

    WorldView view;
    NicheView nicheView;
    AgentView agentView;
    SpeciesView speciesView;
    Player player;
    LineageView lineageView { player };
    juce::OwnedArray<juce::TextButton> tabs;
    History history;
    std::map<juce::String, Knob*> knobs; // by preset name
    juce::OwnedArray<Knob> life, grain, niche, touch, voice, around, sky, you;
    juce::ComboBox listenBox;
    Patches patches;
    struct Glide { double from, to, began; };
    std::map<juce::String, Glide> gliding; // knobs on their way to a patch
    juce::String notice;
    juce::TextButton listen { "Listen" }, join { "Join" }, sound { "Sound" }, record { "Record" }, save { "Save" }, previous { "<" }, next { ">" }, patchButton { "Patches" }, restart { "New world" }, loadButton { "Load sounds" }, setup { "Audio setup" }, layoutButton { "Stereo" };
    juce::ToggleButton returns { "Species return" };
    juce::Label soundsLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> nameArea, statusArea, lifeArea, grainArea, nicheArea, touchArea, voiceArea, aroundArea, skyArea, youArea, sideArea;
    juce::uint32 lastSerial = 0, pictureCount = 0; // message thread, audio thread
    int silentFor = 0;
    juce::TooltipWindow tooltips { this, 300 };
    juce::ThreadPool loader { 1 };
};

//==============================================================================
class SwarmscapeApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Swarmscape"; }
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
        // A folder given on the command line, or else the last one used, or else the recordings that come with the app.
        const auto folder = args.size() == 1 ? juce::File (args[0]) : MainComponent::lastFolder();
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
            if (i % 4 == 0) c.gatherer.work(); // collects what the dead leave
            c.refresh();
        }
        // A saved moment must come back the same, and a recording must hold what was played.
        const auto saved = c.capture();
        const auto back = Preset::fromJson (saved.toJson());
        std::printf ("remains in this moment: %d\n", (int) saved.remains.size());
        bool same = back && back->hasWorld && back->remains.size() == saved.remains.size() && back->world.nextId == saved.world.nextId && back->world.ground.cells == saved.world.ground.cells && back->knobs == saved.knobs && back->sounds == saved.sounds && back->world.ticks == saved.world.ticks && back->world.ripe == saved.world.ripe
                    && back->world.rng.getState() == saved.world.rng.getState();
        for (size_t i = 0; same && i < saved.world.agents.size(); ++i)
        {
            const auto &a = saved.world.agents[i], &b = back->world.agents[i];
            same = a.alive == b.alive && (! a.alive || (a.sound == b.sound && a.meal == b.meal && std::abs (a.position.x - b.position.x) < 1.0e-6f
                                                         && std::abs (a.health - b.health) < 1.0e-4f && a.mate == b.mate && a.grown == b.grown && a.flock == b.flock && std::abs (a.cue - b.cue) < 1.0e-4f && a.song.distanceTo (b.song) < 1.0e-4f && a.note == b.note && std::abs (a.dna[Agent::feelsLevel] - b.dna[Agent::feelsLevel]) < 1.0e-6f));
        }
        std::printf ("preset round trip: %s\n", same ? "ok" : "FAIL");

        const auto starter = loadHabitat (starterSounds(), 2);
        std::printf ("starter sounds: %s, %s\n", starter != nullptr && soundsFromText (soundsToText (starterSounds())) == starterSounds() ? "ok" : "FAIL", starter != nullptr ? starter->description.toRawUTF8() : "none");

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

        // Eight speakers: all of them must sound, a recording must have eight channels, and two outputs must still get stereo.
        {
            c.setSpeakers (8, true, false);
            c.soundOn = true;
            wav.deleteFile();
            c.recorder.start (wav, 48000.0, c.outputs());
            juce::AudioBuffer<float> eight (8, 1600);
            float quietest = 1;
            for (int i = 0; i < 60; ++i) { eight.clear(); c.getNextAudioBlock (juce::AudioSourceChannelInfo (eight)); juce::Thread::sleep (2); }
            for (int k = 0; k < 8; ++k) quietest = juce::jmin (quietest, eight.getMagnitude (k, 0, 1600));
            c.recorder.stop();
            const std::unique_ptr<juce::AudioFormatReader> file8 (formats.createReaderFor (wav));
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));
            const float two = buffer.getMagnitude (0, 1600);
            c.soundOn = false;
            eight.clear();
            for (int i = 0; i < 4; ++i) c.getNextAudioBlock (juce::AudioSourceChannelInfo (eight)); // fades out
            int right = 0;
            c.testFrom = 0;
            for (int k = 0; k < 8; ++k) // the test noise: one speaker at a time, in order
            {
                int loudest = 0;
                std::array<float, 8> top {};
                for (int i = 0; i < 18; ++i) { c.getNextAudioBlock (juce::AudioSourceChannelInfo (eight)); for (int j = 0; j < 8; ++j) top[(size_t) j] = juce::jmax (top[(size_t) j], eight.getMagnitude (j, 0, 1600)); }
                for (int j = 0; j < 8; ++j) if (top[(size_t) j] > top[(size_t) loudest]) loudest = j;
                right += loudest == swarmscape::Ring::output (k, 8, true) && top[(size_t) loudest] > 0.01f;
            }
            std::printf ("eight speakers: %s, quietest %.4f, stereo %.3f, %d found by the test noise, %d channels recorded\n", file8 != nullptr && file8->numChannels == 8 && file8->lengthInSamples == 96000 && quietest > 0 && two > 0 && right == 8 ? "ok" : "FAIL", (double) quietest, (double) two, right, file8 != nullptr ? (int) file8->numChannels : 0);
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
            c.gatherer.work();
            c.refresh();
        }
        int shown = 0;
        double hz = 0;
        for (const auto* u : c.liveSounds()) if (u != nullptr && u->generation == 0) { ++shown; hz = u->hz; }
        std::printf ("microphone: %s, caught %d, in the world %d, heard at %.0f Hz\n", c.gatherer.numCaught() == 3 && shown == 3 && std::abs (hz - 1200.0) < 60.0 ? "ok" : "FAIL", c.gatherer.numCaught(), shown, hz);

        int who = 0;
        // Joining in: the same whistles are now somebody. They must be bitten, stay out of the output, and stay out of saved moments.
        c.setListening (false, false);
        c.joinIn (1, false);
        c.knobs["timeSpeed"]->setValue (4.0);
        int pieces = 0;
        bool there = false, stored = false;
        for (int i = 0; i < 30 * 40; ++i)
        {
            for (int n = 0; n < 1470; ++n)
            {
                const double t = (i * 1470 + n) / 44100.0, in = std::fmod (t, 0.7);
                buffer.setSample (0, n, (float) (in < 0.3 ? 0.2 * std::sin (6.2831853 * 1100.0 * t) * std::sin (3.14159265 * in / 0.3) : 0.0));
            }
            c.getNextAudioBlock (juce::AudioSourceChannelInfo (&buffer, 0, 1470));
            c.gatherer.work();
            c.refresh();
            const auto& p = c.view.picture;
            there |= p.alive (p.world.you);
            if (i % 30 == 0) for (const auto* u : c.liveSounds()) if (u != nullptr && u->name == "a piece of you") { ++pieces; stored |= ! u->fromRoom; }
        }
        // Lineage: a voice that has been passed on must lead back to a recording (or to you), survive being saved, and be heard with Sound off.
        {
            const auto& p = c.view.picture;
            int deep = -1, ends = 0, lines = 0;
            size_t longest = 0;
            for (int i = 0; i < World::numAgents; ++i)
                if (const auto* u = p.alive (i) ? p.unit (p.world.agents[(size_t) i].sound) : nullptr; u != nullptr && u->generation > 0 && ! p.world.agents[(size_t) i].you)
                {
                    const auto line = p.habitat->lineOf (u->uid);
                    ++lines;
                    ends += ! line.empty() && (line.back()->parent < 0 || line.back()->you || line.back()->caught);
                    if (! line.empty() && line.back()->parent < 0 && line.size() > longest && p.world.agents[(size_t) i].digestion <= 0.5f) { longest = line.size(); deep = i; }
                }
            float heard = 0;
            bool drawn = false;
            if (deep >= 0)
            {
                c.choose (deep);
                c.refresh();
                drawn = c.lineageView.numRows() == (int) longest + 1 && c.lineageView.reachesARecording();
                c.lineageView.playFrom ((int) longest, 0);
                for (int i = 0; i < 30; ++i)
                {
                    buffer.clear();
                    c.getNextAudioBlock (juce::AudioSourceChannelInfo (&buffer, 0, 1470));
                    heard = juce::jmax (heard, buffer.getMagnitude (0, 1470));
                }
                c.refresh();
            }
            const auto saved2 = c.capture();
            const auto back2 = Preset::fromJson (saved2.toJson());
            std::printf ("lineage: %s, %d of %d lines lead to a beginning, the longest has %d steps, %d steps kept, heard at %.2f\n",
                         deep >= 0 && ends == lines && drawn && heard > 0.01f && back2 && back2->ancestry.size() == saved2.ancestry.size() && ! saved2.ancestry.empty() ? "ok" : "FAIL", ends, lines, (int) longest, (int) p.habitat->numAncestors(), (double) heard);
            who = deep >= 0 ? deep : 0;
        }
        for (const auto& [id, u] : c.capture().remains) stored |= u.name == "a piece of you";
        std::printf ("you: %s, pieces of you seen in the world %d\n", there && pieces > 0 && ! stored ? "ok" : "FAIL", pieces);
        const bool aliveNow = c.view.picture.alive (c.view.picture.world.you);

        // Every starter patch must name real knobs; then a picture of each tab.
        bool known = true;
        for (int i = 0; i < (int) c.patches.all.size(); ++i)
            if (const auto p = c.patches.load (i)) for (const auto& [id, value] : p->knobs) known &= c.knobs.count (id) > 0;
        c.patches.glideSeconds = 0;
        c.usePatch (1);
        c.refresh();
        std::printf ("patches: %s, %d\n", known && c.patchButton.getButtonText() == c.patches.all[1].name ? "ok" : "FAIL", (int) c.patches.all.size());

        const int lineOwner = who;
        for (int i = 0; i < World::numAgents; ++i) if (c.view.picture.alive (i) && c.view.picture.world.agents[(size_t) i].generation >= c.view.picture.world.agents[(size_t) who].generation) who = i;
        for (int tab = 0; tab < 6; ++tab) // the fourth: you, then lineage, then a storm
        {
            if (tab == 1) c.choose (who);
            if (tab == 3 && aliveNow) c.choose (c.view.picture.world.you);
            if (tab == 4) c.choose (lineOwner);
            c.showTab (tab == 3 ? 1 : tab == 4 ? 3 : tab == 5 ? 0 : tab);
            if (tab == 5) // rain on one side, wind on the other: stop when both can be seen
            {
                c.weather = 1.0f;
                auto& engine = c.playing->engine;
                bool gust = false, drop = false;
                for (int i = 0; i < 600 && ! (gust && drop && i > 60); ++i)
                {
                    auto& fronts = engine.getWorld().weather.fronts;
                    fronts = {};
                    for (int k = 0; k < 2; ++k)
                    {
                        auto& f = fronts[(size_t) k];
                        f.kind = k == 0 ? swarmscape::Weather::rain : swarmscape::Weather::wind;
                        f.x = k == 0 ? -0.35f : 0.35f;
                        f.vx = 0.05f;
                        f.age = 0.5f;
                    }
                    c.getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));
                    c.refresh();
                    gust = drop = false;
                    for (const auto& g : c.view.picture.gusts) gust = gust || (g.power > 0.4f && std::abs (g.x) < 0.7f);
                    for (const auto& s : c.view.picture.splashes) drop = drop || s.age < 0.1f;
                }
                std::printf ("storm: %s\n", gust && drop ? "ok" : "FAIL");
            }
            c.refresh();
            const auto picture = file.getSiblingFile (file.getFileNameWithoutExtension() + juce::String (tab) + ".png");
            picture.deleteFile();
            juce::FileOutputStream out (picture);
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), out);
        }
    }

    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow ("Swarmscape", look::background, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (true, juce::Time::getMillisecondCounter()), true);
            setResizable (true, true);
            setResizeLimits (1320, 800, 2600, 1800);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    SwarmLook style;
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (SwarmscapeApp)
