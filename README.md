# Dark Creatures

A lo-fi tangent synth by Fintonlabs. VST3, AU, CLAP and a standalone app on macOS; VST3 and CLAP on Windows. The Mac builds are universal (Apple silicon and Intel).

Dark Creatures plays the usual sound of its patch (the "body") and, next to it, the sound of what each knob does to that patch (the "tangents"). The tangents are thin, nasal and a little unstable, which is why it suits lo-fi.

![Dark Creatures, dusk theme](docs/dark-creatures-dusk.png)

## Quick start

1. Install it with [Audio by Fintonlabs](https://github.com/justynroberts/audio-by-fintonlabs/releases/latest) (Mac and Windows), or take the disk image from this repo's releases. Then quit and reopen your music software so it sees the plug-in.
2. Put Dark Creatures on a MIDI or instrument track.
3. It opens on the Init patch. Click the patch name in the header, choose Keys, then Dust Keys. The arrows either side of the name step through the patches one at a time.
4. Play a few notes or hold a chord. The scope under the header draws the normal sound (BODY) and, in amber, the sound of the knobs (TANGENTS).
5. Turn BODY down and an amber knob in the TANGENT group up, starting with T CUTOFF. The tone gets thinner and more lo-fi the further you go.
6. In ROAM, raise AMOUNT and hold a chord: the tangents now drift by themselves. RATE sets how fast.
7. Each effect in the lower part of the panel is switched on and off by clicking its name (DRIVE, CRUSH, DELAY, REVERB and the rest). The knobs of an effect that is off are dimmed.
8. Double-click any knob to put it back to its default. If a patch from the Soundscapes group seems to do nothing, hold a chord and give it ten seconds: those are slow.

The rest of this README covers each tangent, the four-operator mode, the effects and MIDI control.

## Download

The easiest way is [Audio by Fintonlabs](https://github.com/justynroberts/audio-by-fintonlabs), which installs it on Mac and Windows and keeps it
up to date. For a Mac there is also a signed disk image under [Releases](https://github.com/justynroberts/dark-creatures/releases/latest).

## Build

You need Xcode (or the Xcode command line tools) and CMake (`brew install cmake`).

```bash
./build.sh
```

That fetches JUCE 8.0.9, builds everything in Release, runs the DSP tests, and installs:

- `~/Library/Audio/Plug-Ins/VST3/Dark Creatures.vst3`
- `~/Library/Audio/Plug-Ins/Components/Dark Creatures.component`

The first build takes a few minutes because JUCE compiles too. Then rescan plugins in your DAW. If the AU doesn't show up, run `killall -9 AudioComponentRegistrar` and rescan.

Already have JUCE checked out? `DARKCREATURES_JUCE_PATH=/path/to/JUCE ./build.sh` skips the download.

## How the sound works

Each voice is a two-operator FM pair with feedback (or four operators, see below), blended with a saw, into a resonant low-pass filter. The whole voice is computed with dual numbers (`core/Dual.h`), so every sample carries its own derivative with respect to four knobs:

| Knob | Tangent control | What you hear |
|---|---|---|
| FM index | T INDEX | The modulator ring-modulating the carrier: metallic, bell-like |
| FM feedback | T FEEDBK | The grit that feedback adds, without the tone underneath |
| Filter cutoff | T CUTOFF | A band of energy riding the cutoff, like a formant |
| Filter resonance | T RESO | The ring of the filter on its own |
| Osc blend | T BLEND | The difference between the FM and saw sources, filtered |

Three more tangents live in the effects, next to the knob they belong to. Each is mixed in at its own effect, so everything after it in the chain processes it too:

| Effect knob | Tangent control | What you hear |
|---|---|---|
| Drive amount | T DRIVE | What more drive would add. Negative values back the distortion off around the loud parts |
| Wobble depth | T WOBBLE | The motion of the tape wobble as a bright, moving layer, without extra pitch drift |
| Reverb size | T SIZE | The late part of the tail with no attack. Positive values make tails bloom after the note; negative values tighten them towards a gated sound |

Every tangent knob is amber on the panel.

BODY sets the level of the normal sound. Each of the eight tangent knobs runs from -2 to +2: positive values push the patch further in that knob's direction than the knob itself can go, negative values pull the other way. Turn BODY down and the tangents up for the thinnest, most lo-fi tone.

Pitch has no tangent on purpose: that derivative grows without limit over time.

**ROAM** sets the five voice tangents drifting. Each one fades in and out and moves across the stereo field on its own slow clock, so a held chord keeps changing without you touching anything. AMOUNT is how far they wander, RATE is how fast (down to one cycle every 100 seconds).

## Display

The strip under the header has two parts.

- **Scope.** Two traces locked to the lowest note you're holding, about three cycles wide: the body in white (or ink, in the light theme) and the sum of the voice tangents in amber. It's tapped before the effects, so it shows the synthesis and not the reverb. Chords tuned in equal temperament drift slowly on screen, because their notes really do slide against each other.
- **Tangent field.** One bar per voice tangent (I index, F feedback, C cutoff, R resonance, B blend). Left to right is where it sits in the stereo image, height is its level, and a hollow bar means the level is negative. With ROAM up you can watch them wander.

## Four operators

OPS 3+4 adds two more operators, off by default. ROUTE sets how they connect, and the diagram beside the knobs shows it:

| Route | Signal |
|---|---|
| PAIRS | 2 into 1, beside 4 into 3. Two independent sounds, good for solid basses and electric pianos |
| STACK | 4 into 3 into 2 into 1 |
| BRANCH | 2 into 1, and 4 into 3 into 1 |
| FAN | 2, 3 and 4 all into 1 |

Operators 3 and 4 each have a ratio, level, decay and sustain. In PAIRS, operator 3's level is how loud it is; everywhere else a level is modulation depth. The tangents follow all four operators.

## Patches

119 factory patches in nine groups: Keys, Pads, Bass, Leads, Plucks, Textures, Soundscapes, Tangents (built around the newer tangent controls) and Creatures, where each patch moves or calls like the animal it is named after. The Soundscapes are slow: hold a chord and give them ten seconds. All are level-matched, so stepping through them doesn't jump in volume.

- The arrows in the header step through them; clicking the patch name opens the full menu.
- MIDI Program Change selects a factory patch by number (0 is Init).
- "Save patch as..." writes a `.dcpatch` file to `Documents/Fintonlabs/Dark Creatures Patches`. Anything in that folder shows up under "Your patches".
- Loading a patch never touches your MIDI mappings.

To add factory patches, add a line to `tools/make_presets.py` and run `python3 tools/make_presets.py --calibrate`. It regenerates `core/Presets.h` and sets each patch's volume by rendering it.

## Effects

In signal order, each with its own power switch:

DRIVE (saturation), CRUSH (bit depth and sample rate), RADIO (low and high cut), WOBBLE (tape wow and flutter), CHORUS, PHASER, DELAY (tape-style, pitch glides when you move TIME), REVERB (with SHIMMER and FREEZE), NOISE (hiss and vinyl crackle), PUMP (tempo-synced ducking), then WIDTH and VOLUME.

The reverb is an eight-line feedback delay network: the input is smeared through allpass diffusers, the lines are cross-mixed so echoes multiply quickly, and each line's length drifts slowly so long tails stay smooth instead of ringing. SIZE runs from 0.3 seconds to 30.

SHIMMER feeds the reverb tail back into itself an octave higher, so tails rise and bloom. FREEZE holds whatever is in the reverb for as long as it stays on, while you carry on playing dry over the top; it's on CC 66 by default, so a second pedal works well. Attack, decay and release go up to 20 or 30 seconds.

## MIDI control

Every one of the 82 parameters can be driven three ways:

1. **MIDI learn.** Right-click any knob or power switch, choose "Learn MIDI CC", move a control on your device. Mappings are saved with the project and with presets. "Forget" and "Restore factory MIDI map" are in the same menu.
2. **Host automation.** Every parameter is exposed to the DAW, so Ableton's own MIDI map and automation lanes work too.
3. **Factory map.** These work out of the box:

| CC | Parameter |
|---|---|
| 1 (mod wheel) | LFO to tangents |
| 7 | Volume |
| 66 | Reverb freeze |
| 71 | Filter resonance |
| 72 | Amp release |
| 73 | Amp attack |
| 74 | Filter cutoff |
| 91 | Reverb mix |
| 93 | Chorus mix |

Sustain pedal (CC 64), pitch bend (±2 semitones) and all-notes-off are handled directly. Hover a control to see its value and CC in the readout strip at the top.

## Layout of the code

```
core/      DSP with no JUCE dependency: Dual.h, Params.h (the one parameter table), Synth.h, Fx.h, Presets.h
plugin/    JUCE processor (parameters, MIDI learn, state) and editor (panel, light and dark themes)
tests/     core_tests.cpp: tangents checked against finite differences, stability, voice handling, speed
           plugin_tests.cpp: notes, CC control, MIDI learn and state save/restore through the real processor
tools/     render_demo.cpp: renders a WAV through the real engine without a DAW
           make_presets.py: the factory patch list, generates core/Presets.h
           snapshot.cpp: renders the panel to PNG in both themes while a patch plays
assets/    Barlow Condensed (SIL OFL) and four Phosphor icons (MIT)
```

To add a parameter, add one line to the table in `core/Params.h`. The host parameter, the panel knob and MIDI learn all come from that table.

## Design notes

Panel direction: a tape four-track at dusk. Indigo panel, one amber accent reserved for the tangent strip, silk-screen style legends with a rule under each group. Typeface: Barlow Condensed. Icons: Phosphor, regular weight. Both themes (dusk and overcast) are designed separately and the choice is saved with the plugin state.

## Licences

- Dark Creatures' own code is under the MIT licence (`LICENSE`).
- JUCE 8 is dual-licensed: AGPLv3 (your source must be open too), or the JUCE licence, whose free Starter tier has a revenue and funding limit. Read the current EULA at juce.com before distributing builds.
- Giving a Mac build to other people also needs an Apple Developer ID signature and notarisation, or macOS will block it.
- Barlow Condensed: SIL Open Font License 1.1 (`assets/BarlowCondensed-OFL.txt`).
- Phosphor icons: MIT (`assets/Phosphor-LICENSE.txt`).
