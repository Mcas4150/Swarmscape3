#pragma once
#include <JuceHeader.h>
#include "Ancestry.h"
#include "agents/World.h"

// Readable JSON, in two kinds. A patch holds the knobs. A moment also holds the world exactly as it was, which folder of sounds it lives on, and
// what the dead had left. Fields are read by name with sensible defaults, so old files survive new features. Only ever add names, never change
// their meaning.
struct Preset
{
    juce::String sounds;                 // folder path, or empty for the built-in sounds
    int soundCount = 0;                  // to notice when the folder has changed since
    std::map<juce::String, double> knobs;
    int listenTo = 0;
    bool speciesReturn = true;
    bool hasWorld = true;
    swarmscape::WorldState world;
    std::map<int, swarmscape::SoundUnit> remains; // by place in the world
    std::map<int, Ancestor> ancestry;             // the steps that led to them, without their sound

    juce::String toJson() const
    {
        auto* root = new juce::DynamicObject();
        const juce::var out (root);
        root->setProperty ("swarmscapePreset", 1);
        root->setProperty ("kind", hasWorld ? "moment" : "patch");
        if (hasWorld) root->setProperty ("sounds", sounds);
        if (hasWorld) root->setProperty ("soundCount", soundCount);
        root->setProperty ("listenTo", listenTo);
        root->setProperty ("speciesReturn", speciesReturn);

        auto* k = new juce::DynamicObject();
        for (const auto& [id, value] : knobs) k->setProperty (id, value);
        root->setProperty ("knobs", k);
        if (! hasWorld) return juce::JSON::toString (out);

        auto* w = new juce::DynamicObject();
        w->setProperty ("ticks", (juce::int64) world.ticks);
        w->setProperty ("random", (juce::int64) world.rng.getState());
        const auto& c = world.counters;
        w->setProperty ("counters", juce::Array<juce::var> { c.births, c.starved, c.hunted, c.oldAge, c.meals, c.conversions, c.extinctions, c.remains });
        w->setProperty ("extinctFor", list (world.extinctFor));
        w->setProperty ("perSpecies", (int) swarmscape::World::perSpecies);
        w->setProperty ("nextId", world.nextId);
        juce::Array<juce::var> fronts, left;
        for (const auto& f : world.weather.fronts)
            if (f.kind >= 0) fronts.add (juce::Array<juce::var> { f.kind, f.x, f.y, f.vx, f.vy, f.radius, f.strength, f.band, f.age, f.life });
        w->setProperty ("weather", fronts);
        w->setProperty ("ground", juce::Base64::toBase64 (&world.ground.cells, sizeof (world.ground.cells))); // 16 x 16 places x 16 bands, 32-bit floats
        for (const auto& [id, u] : remains)
        {
            std::vector<juce::int16> pcm;
            for (float v : u.samples) pcm.push_back ((juce::int16) juce::roundToInt (32767.0f * juce::jlimit (-1.0f, 1.0f, v)));
            auto* o = new juce::DynamicObject();
            o->setProperty ("place", id);
            o->setProperty ("name", juce::String (u.name));
            o->setProperty ("generation", u.generation);
            o->setProperty ("uid", u.uid);
            o->setProperty ("pool", u.pool);
            o->setProperty ("hz", u.hz);
            o->setProperty ("position", juce::Array<juce::var> { u.position.x, u.position.y, u.position.z });
            o->setProperty ("audio", juce::Base64::toBase64 (pcm.data(), pcm.size() * sizeof (juce::int16))); // 48 kHz, 16 bit
            left.add (juce::var (o));
        }
        w->setProperty ("remains", left);
        juce::Array<juce::var> steps;
        for (const auto& [uid, a] : ancestry)
        {
            juce::Array<juce::var> bands;
            for (float b : a.bands) bands.add (juce::roundToInt (100 * b));
            steps.add (juce::Array<juce::var> { uid, a.parent, a.species, a.singer, a.eater, a.day, a.hz, a.earHz, juce::var (bands), juce::Array<juce::var> { a.stomach.stretch, a.stomach.fold, a.stomach.shatter }, a.throat });
        }
        w->setProperty ("ancestry", steps);
        juce::Array<juce::var> ripe, agents;
        for (int i = 0; i < (int) world.ripe.size(); ++i) if (world.ripe[(size_t) i]) ripe.add (i);
        w->setProperty ("ripe", ripe);
        for (int i = 0; i < swarmscape::World::numAgents; ++i)
        {
            const auto& a = world.agents[(size_t) i];
            if (! a.alive || a.you) continue; // you are not part of a file
            auto* o = new juce::DynamicObject();
            o->setProperty ("slot", i);
            o->setProperty ("family", juce::Array<juce::var> { a.id, a.parent, a.generation, a.children, a.meals, a.kills, a.bornWith });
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
            o->setProperty ("company", juce::Array<juce::var> { a.mate, a.mateId, a.otherParent, a.leads ? 1 : 0, a.cue, a.widowed, a.gap, a.grown ? 1 : 0, a.flock, a.flockSize, a.fused, a.lag });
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
        if ((int) in.getProperty ("swarmscapePreset", in.getProperty ("auspexPreset", 0)) < 1) return {}; // the app used to be called Auspex

        Preset p;
        p.sounds = in["sounds"].toString();
        p.soundCount = in.getProperty ("soundCount", 0);
        p.listenTo = juce::jlimit (0, 4, (int) in.getProperty ("listenTo", 0));
        p.speciesReturn = in.getProperty ("speciesReturn", true);
        if (const auto* k = in["knobs"].getDynamicObject())
            for (const auto& item : k->getProperties()) p.knobs[item.name.toString()] = item.value;

        p.hasWorld = in.hasProperty ("world");
        if (! p.hasWorld) return p;

        const auto w = in["world"];
        p.world.nextId = juce::jmax (0, (int) w.getProperty ("nextId", 0));
        if (const auto* fronts = w["weather"].getArray())
            for (int i = 0; i < juce::jmin (fronts->size(), swarmscape::Weather::maxFronts); ++i)
            {
                std::array<float, 10> f { 0, 0, 0, 0.05f, 0, 0.6f, 1, 8, 0, 40 };
                read (fronts->getReference (i), f);
                p.world.weather.fronts[(size_t) i] = { juce::jlimit (0, 3, (int) f[0]), f[1], f[2], f[3], f[4], juce::jlimit (0.1f, 2.0f, f[5]), juce::jlimit (0.0f, 1.0f, f[6]), f[7], f[8], juce::jmax (1.0f, f[9]) };
            }
        if (juce::MemoryOutputStream bytes; juce::Base64::convertFromBase64 (bytes, w["ground"].toString()) && bytes.getDataSize() == sizeof (p.world.ground.cells))
        {
            std::memcpy (&p.world.ground.cells, bytes.getData(), bytes.getDataSize());
            for (auto& cell : p.world.ground.cells) for (auto& v : cell) if (! (v >= 0 && v < 1.0e6f)) v = 0;
        }
        if (const auto* left = w["remains"].getArray())
            for (const auto& o : *left)
            {
                const int place = o.getProperty ("place", -1);
                juce::MemoryOutputStream bytes;
                if (place < swarmscape::SoundSet::firstRemains || place >= swarmscape::SoundSet::maxSounds || ! juce::Base64::convertFromBase64 (bytes, o["audio"].toString())) continue;
                swarmscape::SoundUnit u;
                const auto* pcm = static_cast<const juce::int16*> (bytes.getData());
                for (size_t i = 0; i < bytes.getDataSize() / sizeof (juce::int16); ++i) u.samples.push_back ((float) pcm[i] / 32767.0f);
                if (u.samples.size() < 64 || u.samples.size() > 200000) continue;
                u.name = o["name"].toString().toStdString();
                u.generation = juce::jlimit (1, 100, (int) o.getProperty ("generation", 1));
                u.uid = juce::jmax (0, (int) o.getProperty ("uid", 0));
                u.pool = juce::jlimit (0, 2, (int) o.getProperty ("pool", 0));
                u.hz = number (o, "hz", 440, 40, 20000);
                std::array<float, 3> at {};
                read (o["position"], at);
                u.position = swarmscape::Vec3 { at[0], at[1], at[2] }.limited (0.92f);
                u.makeHalves();
                p.remains[place] = std::move (u);
            }
        if (const auto* steps = w["ancestry"].getArray())
            for (const auto& o : *steps)
            {
                std::array<float, 8> f {};
                read (o, f); // the numbers before the spectrum
                Ancestor a;
                a.uid = o[0];
                a.parent = o[1];
                a.species = juce::jlimit (0, 2, (int) f[2]);
                a.singer = o[3];
                a.eater = o[4];
                a.day = o[5];
                a.hz = f[6];
                a.earHz = f[7];
                std::array<float, 3> doses {};
                read (o[9], doses);
                a.stomach = { doses[0], doses[1], doses[2] };
                a.throat = juce::jlimit (0.0f, 1.0f, (float) o[10]); // 0 where it isn't there
                if (const auto* bands = o[8].getArray())
                    for (int b = 0; b < juce::jmin (bands->size(), (int) a.bands.size()); ++b) a.bands[(size_t) b] = juce::jlimit (0.0f, 1.0f, (float) (*bands)[b] / 100.0f);
                if (a.uid > 0 && a.parent < a.uid) p.ancestry[a.uid] = a;
            }
        p.world.ticks = juce::jmax ((juce::int64) 0, (juce::int64) w.getProperty ("ticks", 0));
        p.world.rng.setState ((juce::uint32) (juce::int64) w.getProperty ("random", 1));
        p.world.foodTarget.fill (-1);
        read (w["extinctFor"], p.world.extinctFor);
        std::array<float, 8> c {};
        read (w["counters"], c);
        p.world.counters = { (int) c[0], (int) c[1], (int) c[2], (int) c[3], (int) c[4], (int) c[5], (int) c[6], (int) c[7] };
        if (const auto* ripe = w["ripe"].getArray())
            for (const auto& i : *ripe)
                if (juce::isPositiveAndBelow ((int) i, (int) p.world.ripe.size())) p.world.ripe[(size_t) (int) i] = true;
        if (const auto* agents = w["agents"].getArray())
            for (const auto& o : *agents)
            {
                // Each species has its own block of slots; the blocks were 16 long before worlds could be larger.
                const int block = juce::jlimit (1, (int) swarmscape::World::perSpecies, (int) w.getProperty ("perSpecies", 16)), saved = o.getProperty ("slot", -1);
                const int slot = saved < 0 ? -1 : saved / block * swarmscape::World::perSpecies + saved % block;
                if (! juce::isPositiveAndBelow (slot, (int) swarmscape::World::numAgents)) continue;
                auto& a = p.world.agents[(size_t) slot];
                a.alive = true;
                a.species = slot / swarmscape::World::perSpecies;
                std::array<float, 7> f {};
                read (o["family"], f);
                a.id = (int) f[0];
                a.parent = (int) f[1];
                a.generation = (int) f[2];
                a.children = (int) f[3];
                a.meals = (int) f[4];
                a.kills = (int) f[5];
                a.bornWith = (int) f[6];
                if (a.id <= 0) a.id = ++p.world.nextId; // from before agents had numbers
                a.dna.fill (0.5f);
                read (o["dna"], a.dna);
                for (auto& g : a.dna) g = juce::jlimit (0.0f, 1.0f, g);
                std::array<float, 3> v {};
                read (o["position"], v);
                a.position = swarmscape::Vec3 { v[0], v[1], v[2] }.limited (1.2f);
                v = {};
                read (o["velocity"], v);
                a.velocity = swarmscape::Vec3 { v[0], v[1], v[2] }.limited (1.0f);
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
                if (const auto* notes = o["song"].getArray(); notes != nullptr && notes->size() == swarmscape::Song::maxNotes)
                {
                    a.song.count = juce::jlimit (1, (int) swarmscape::Song::maxNotes, (int) o.getProperty ("songLength", 1));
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
                a.heardAt = swarmscape::Vec3 { v[0], v[1], v[2] }.limited (1.2f);
                a.trail = number (o, "trail", 0, 0, 2.5f);
                // From before there were pairs, cocoons and fused flocks: alone and grown.
                std::array<float, 12> c12 { -1, 0, 0, 0, -1, 0, 0, 1, -1, 0, 0, 0 };
                read (o["company"], c12);
                a.mate = juce::jlimit (-1, (int) swarmscape::World::numAgents - 1, (int) c12[0]);
                a.mateId = (int) c12[1];
                a.otherParent = (int) c12[2];
                a.leads = c12[3] > 0.5f;
                a.cue = juce::jlimit (-1.0f, 60.0f, c12[4]);
                a.widowed = juce::jlimit (0.0f, 25.0f, c12[5]);
                a.gap = juce::jlimit (0.0f, 20.0f, c12[6]);
                a.grown = c12[7] > 0.5f;
                a.flock = juce::jlimit (-1, (int) swarmscape::World::numAgents - 1, (int) c12[8]);
                a.flockSize = juce::jlimit (0, (int) swarmscape::World::perSpecies, (int) c12[9]);
                a.fused = juce::jlimit (0.0f, 1.0f, c12[10]);
                a.lag = juce::jlimit (-0.2f, 0.2f, c12[11]);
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
