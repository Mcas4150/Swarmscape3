#pragma once
#include <JuceHeader.h>
#include "agents/World.h"

// A saved moment as readable JSON: the world exactly as it was, every knob, and which folder of sounds it lives on.
// Fields are read by name with sensible defaults, so old presets survive new features. Only ever add names, never change their meaning.
struct Preset
{
    juce::String sounds;                 // folder path, or empty for the built-in sounds
    int soundCount = 0;                  // to notice when the folder has changed since
    std::map<juce::String, double> knobs;
    int listenTo = 0;
    bool speciesReturn = true;
    auspex::WorldState world;

    juce::String toJson() const
    {
        auto* root = new juce::DynamicObject();
        const juce::var out (root);
        root->setProperty ("auspexPreset", 1);
        root->setProperty ("sounds", sounds);
        root->setProperty ("soundCount", soundCount);
        root->setProperty ("listenTo", listenTo);
        root->setProperty ("speciesReturn", speciesReturn);

        auto* k = new juce::DynamicObject();
        for (const auto& [id, value] : knobs) k->setProperty (id, value);
        root->setProperty ("knobs", k);

        auto* w = new juce::DynamicObject();
        w->setProperty ("ticks", (juce::int64) world.ticks);
        w->setProperty ("random", (juce::int64) world.rng.getState());
        const auto& c = world.counters;
        w->setProperty ("counters", juce::Array<juce::var> { c.births, c.starved, c.hunted, c.oldAge, c.meals, c.conversions, c.extinctions });
        w->setProperty ("extinctFor", list (world.extinctFor));
        w->setProperty ("perSpecies", (int) auspex::World::perSpecies);
        juce::Array<juce::var> ripe, agents;
        for (int i = 0; i < (int) world.ripe.size(); ++i) if (world.ripe[(size_t) i]) ripe.add (i);
        w->setProperty ("ripe", ripe);
        for (int i = 0; i < auspex::World::numAgents; ++i)
        {
            const auto& a = world.agents[(size_t) i];
            if (! a.alive) continue;
            auto* o = new juce::DynamicObject();
            o->setProperty ("slot", i);
            o->setProperty ("dna", list (a.dna));
            o->setProperty ("position", juce::Array<juce::var> { a.position.x, a.position.y, a.position.z });
            o->setProperty ("velocity", juce::Array<juce::var> { a.velocity.x, a.velocity.y, a.velocity.z });
            o->setProperty ("health", a.health);
            o->setProperty ("age", a.age);
            o->setProperty ("lifespan", a.lifespan);
            o->setProperty ("phase", a.phase);
            o->setProperty ("crowd", a.crowd);
            o->setProperty ("sound", a.sound);
            o->setProperty ("meal", a.meal);
            o->setProperty ("digestion", a.digestion);
            o->setProperty ("tune", a.tune);
            o->setProperty ("clarity", a.clarity);
            juce::Array<juce::var> notes;
            for (const auto& n : a.song.notes) notes.add (juce::Array<juce::var> { n.gap, n.pitch, n.bend, n.length, n.loud });
            o->setProperty ("song", notes);
            o->setProperty ("songLength", a.song.count);
            o->setProperty ("beat", a.song.beat);
            o->setProperty ("note", a.note);
            o->setProperty ("noteIn", a.noteIn);
            o->setProperty ("noise", a.noise);
            o->setProperty ("courtship", a.courtship);
            o->setProperty ("heardAt", juce::Array<juce::var> { a.heardAt.x, a.heardAt.y, a.heardAt.z });
            o->setProperty ("trail", a.trail);
            o->setProperty ("food", world.foodTarget[(size_t) i]);
            agents.add (juce::var (o));
        }
        w->setProperty ("agents", agents);
        root->setProperty ("world", w);
        return juce::JSON::toString (out, juce::JSON::FormatOptions().withMaxDecimalPlaces (9));
    }

    static std::optional<Preset> fromJson (const juce::String& text)
    {
        const auto in = juce::JSON::parse (text);
        if ((int) in.getProperty ("auspexPreset", 0) < 1) return {};

        Preset p;
        p.sounds = in["sounds"].toString();
        p.soundCount = in.getProperty ("soundCount", 0);
        p.listenTo = juce::jlimit (0, 4, (int) in.getProperty ("listenTo", 0));
        p.speciesReturn = in.getProperty ("speciesReturn", true);
        if (const auto* k = in["knobs"].getDynamicObject())
            for (const auto& item : k->getProperties()) p.knobs[item.name.toString()] = item.value;

        const auto w = in["world"];
        p.world.ticks = juce::jmax ((juce::int64) 0, (juce::int64) w.getProperty ("ticks", 0));
        p.world.rng.setState ((juce::uint32) (juce::int64) w.getProperty ("random", 1));
        p.world.foodTarget.fill (-1);
        read (w["extinctFor"], p.world.extinctFor);
        std::array<float, 7> c {};
        read (w["counters"], c);
        p.world.counters = { (int) c[0], (int) c[1], (int) c[2], (int) c[3], (int) c[4], (int) c[5], (int) c[6] };
        if (const auto* ripe = w["ripe"].getArray())
            for (const auto& i : *ripe)
                if (juce::isPositiveAndBelow ((int) i, (int) p.world.ripe.size())) p.world.ripe[(size_t) (int) i] = true;
        if (const auto* agents = w["agents"].getArray())
            for (const auto& o : *agents)
            {
                // Each species has its own block of slots; the blocks were 16 long before worlds could be larger.
                const int block = juce::jlimit (1, (int) auspex::World::perSpecies, (int) w.getProperty ("perSpecies", 16)), saved = o.getProperty ("slot", -1);
                const int slot = saved < 0 ? -1 : saved / block * auspex::World::perSpecies + saved % block;
                if (! juce::isPositiveAndBelow (slot, (int) auspex::World::numAgents)) continue;
                auto& a = p.world.agents[(size_t) slot];
                a.alive = true;
                a.species = slot / auspex::World::perSpecies;
                a.dna.fill (0.5f);
                read (o["dna"], a.dna);
                for (auto& g : a.dna) g = juce::jlimit (0.0f, 1.0f, g);
                std::array<float, 3> v {};
                read (o["position"], v);
                a.position = auspex::Vec3 { v[0], v[1], v[2] }.limited (1.2f);
                v = {};
                read (o["velocity"], v);
                a.velocity = auspex::Vec3 { v[0], v[1], v[2] }.limited (1.0f);
                a.health = number (o, "health", 50, 0, 150);
                a.age = number (o, "age", 0, 0, 1000);
                a.lifespan = number (o, "lifespan", 150, 1, 1000);
                a.phase = number (o, "phase", 0, 0, 1);
                a.crowd = number (o, "crowd", 0, 0, 1);
                a.sound = o.getProperty ("sound", -1);
                a.meal = o.getProperty ("meal", -1);
                a.digestion = number (o, "digestion", 0, 0, 0.999f);
                a.tune = number (o, "tune", 0, -1.5f, 1.5f);
                a.clarity = number (o, "clarity", 1, 0, 1);
                // Without a song in the file, the world gives it a new one.
                if (const auto* notes = o["song"].getArray(); notes != nullptr && notes->size() == auspex::Song::maxNotes)
                {
                    a.song.count = juce::jlimit (1, (int) auspex::Song::maxNotes, (int) o.getProperty ("songLength", 1));
                    a.song.beat = number (o, "beat", 0.15f, 0.04f, 0.4f);
                    for (int k = 0; k < notes->size(); ++k)
                    {
                        std::array<float, 5> n { 1, 0, 0, 1, 1 };
                        read (notes->getReference (k), n);
                        a.song.notes[(size_t) k] = { juce::jlimit (0.4f, 4.0f, n[0]), juce::jlimit (-0.8f, 0.8f, n[1]), juce::jlimit (-0.8f, 0.8f, n[2]), juce::jlimit (0.2f, 1.0f, n[3]), juce::jlimit (0.4f, 1.0f, n[4]) };
                    }
                    a.note = juce::jlimit (-1, a.song.count - 1, (int) o.getProperty ("note", -1));
                    a.noteIn = number (o, "noteIn", 0, 0, 2);
                }
                a.noise = number (o, "noise", 0, 0, 1);
                a.courtship = number (o, "courtship", 0, 0, 10);
                v = {};
                read (o["heardAt"], v);
                a.heardAt = auspex::Vec3 { v[0], v[1], v[2] }.limited (1.2f);
                a.trail = number (o, "trail", 0, 0, 2.5f);
                p.world.foodTarget[(size_t) slot] = juce::jmax (-1, (int) o.getProperty ("food", -1));
            }
        return p;
    }

private:
    template <size_t n> static juce::Array<juce::var> list (const std::array<float, n>& values)
    {
        juce::Array<juce::var> out;
        for (float v : values) out.add (v);
        return out;
    }

    static float finite (const juce::var& v) { const auto f = (float) (double) v; return std::isfinite (f) ? f : 0.0f; }

    template <size_t n> static void read (const juce::var& from, std::array<float, n>& values)
    {
        if (const auto* a = from.getArray())
            for (size_t i = 0; i < juce::jmin (n, (size_t) a->size()); ++i) values[i] = finite (a->getReference ((int) i));
    }

    static float number (const juce::var& o, const char* name, float fallback, float lo, float hi) { return juce::jlimit (lo, hi, finite (o.getProperty (name, fallback))); }
};
