# Auspex

Successor to BoidGran, Swarmscape and Auspex (2023): an ecosystem you listen to.

Three species of up to 16 agents hunt each other in a ring, flock, breed, age and die through the seasons. The world is made of sounds, and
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
sudden changes, up to 256 calls. They are placed by similarity: left to right is noisiness, bottom to top brightness, depth how much the sound moves.
The lowest third is born into the low species, and so on, and each species' octave range comes from its own third. The old world plays until the new
one is ready, and the folder is loaded again next time. Your files are only read. Hover over a dot to see which recording it came from.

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
- `tests/`: `core` (equations), `world` (ecology), `grain` (sub-sample accuracy, limits, CPU), `corpus` (cutting and placing), `niche` (making room, wiring, saved moments).

## Next

Timbre-based placement (MFCC, UMAP); output to more speakers (VBAP); ESP32-S3 speakers. May-Leonard stays parked for now.
