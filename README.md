# Auspex

Successor to BoidGran, Swarmscape and Auspex (2023): an ecosystem you listen to.

Three species of up to 48 agents hunt each other in a ring, flock, breed, age and die through the seasons. The world is made of sounds, and
the sounds are the food. An agent is **born with a sound** (usually its parent's) and **changed by what it eats**; a killer takes on its
victim's voice. Each species transposes whatever it has swallowed into its own octave range.

Every agent is a grain stream, computed sample by sample:

- **Sub-sample timing.** Onsets, grain lengths, windows and read positions are all fractional (the method of InnerSpace's `RealtimeGranulator`).
- **Audio-rate modulation.** Every sample, another agent modulates its reading speed, read position, grain rate and level: the nearest, its kin, its
  prey, its predator, or whichever its genes prefer. With *Genes* up, depths are inherited too, so the patch evolves.
- **Niches.** Agents listen to the mix (16 half-octave bands) while they are silent themselves. *Find a gap* moves their pitch towards quieter bands,
  children inherit the place, and clear callers have more young. *Give way* holds a call back while its band is busy.
- **Audio-rate life.** World speed goes from 0.1x to 400x. Above about 50x the agents' calls are tones and the seasons are an LFO.

## Your own sounds

**Load sounds**, or drop a folder on the window. Recordings (mono or stereo, any rate; subfolders included) are cut into calls at silences and at
sudden changes, up to 256 calls. They are placed by similarity: neighbours sound alike, and as far as that allows, left to right is noisiness and bottom to top brightness.
Each species is born from one family of similar sounds, and brings foreign sounds into its own range by octaves. The old world plays until the new
one is ready, and the folder is loaded again next time. Your files are only read. Hover over a dot to see which recording it came from.

## Timbre, taste, hunting by ear, and the microphone

- **Families.** Sounds are described by MFCCs, noisiness, spectral width, roughness, height and movement (`core/sound/Timbre.h`), laid out with a small
  UMAP, and split into three families: one per species, the lowest first. No recording supplies more than about a quarter of the sounds, unless there
  are only a few recordings.
- **Taste.** Genes hold a favourite place on the map and how picky the agent is. *Taste* sets how much that matters for seeking food and for its value.
- **Hunt by ear.** Turned up, hunters find mostly those who call, and search where they last heard them; agents their kin don't hear hardly breed.
- **Listen.** Opens the microphone. Calls that rise 12 dB above the room are cut out, placed next to the sounds they resemble, and become food (up to
  24 at once, shown with a ring). They stay in memory only: presets don't include them, and nothing from the room is saved, except as agents sing it
  in a recording. Use headphones, or the world also hears itself.

## Songs, bodies, the place, and the land

- **Agents.** Room for 12 to 144. Food grows with the limit, and eyesight shrinks, so the ecology keeps its balance.
- **Song.** Phrases of up to six notes with their own rhythm, pitch, glide and loudness. Children inherit them and neighbours of a kind learn from
  each other, a little wrong each time, so groups drift into dialects.
- **Body** (`core/sound/Body.h`). Three resonances per agent, set by genes.
- **Space** and **Decay** (`core/sound/Place.h`). One shared reverb. Far agents are duller and wetter, and the agents hear it too.
- **Clean pitch.** Every sound also exists in band-limited lower octaves (`SoundUnit::halves`), so playing it fast doesn't alias.
- **The picture.** The ground glows where many sounds lie together, in the colours of their families. The light follows the seasons. The spectrogram
  analyses each species separately; the dots beside it are the agents at the pitch where they now sing.

## Recording and presets

**Record** writes a 24-bit WAV to `~/Music/Auspex`, even while Sound is off. **Save moment** stores the world exactly as it is, every knob and the
folder of sounds, as a readable `.auspex` file; the Presets menu lists those in `~/Music/Auspex`. Every recording also gets a preset of the moment it
began. Knob movements are not recorded. If a preset's folder has changed since, you get its knobs but a new world.

## Build and run (macOS)

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
open build/Auspex_artefacts/Release/Auspex.app
```

JUCE is taken from `~/Downloads/Software/JUCE`; pass `-DJUCE_DIR=...` to use another checkout. Tests: `ctest --test-dir build -j 3`.

## Layout

- `core/`: the ecosystem. Plain C++, no allocation while running, **no JUCE**, so it can also run on the ESP32-S3 speakers later.
  - `agents/World.h`: the rules of life. `sound/SoundBank.h`: the sounds. `sound/Corpus.h`: recordings to sounds. `sound/GrainVoice.h`: one grain stream.
  - `WorldEngine.h`: world + voices + modulation between agents. `sound/Hearing.h`: the ear. `Engine.h`, `dynamics/MayLeonard.h`: the parked equations.
- `app/Main.cpp`: the app; `app/Habitat.h`: folder loading; `app/Preset.h`; `app/Recorder.h`. `Auspex --snapshot file.png [folder]` saves a picture of the window lists the calls
  and checks presets and recording, without opening audio.
- `app/MayLeonardMain.cpp`: the two-equation instrument from step 1, parked: `cmake --build build --target MayLeonard`.
- `tests/`: `core` (equations), `world` (ecology), `grain` (sub-sample accuracy, limits, CPU), `corpus` (cutting and placing), `niche` (making room, wiring, saved moments), `voice` (clean pitch, songs, bodies, the place).

## Next

Output to more speakers (quad first); ESP32-S3 speakers. May-Leonard stays parked for now.
