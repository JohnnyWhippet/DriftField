# Driftfield 0.3

> **This is a very early version.** Expect bugs and rough edges. It has only been tried on Windows 11
> with Cubase and Reaper, and controls, presets and saved projects may not carry over to later versions.

An ambient synthesiser for Windows, as a VST3 plugin and a standalone app. Five layers play together:
**Pad, Drone, Atmos, Sample** and **Grain**.

- Wavetable synth layers, with eight built-in waves and your own imported wavetables
- A sample layer for your field recordings, or white, pink and brown noise
- A granular layer
- Per layer: envelopes, two LFOs, filter, key range, MIDI channel, note hold and an 8 x 8
  modulation matrix
- Factory presets, and saving your own

There are no built-in effects or sequencer; use your DAW's.

## Install

There is no ready-built download yet: [BUILDING.md](BUILDING.md) covers what you need, how to get
JUCE, compiling, and where to copy the plugin. Then, in Reaper: Options > Preferences > Plug-ins >
VST > Re-scan, and Track > Insert virtual instrument on new track > Driftfield.

## Playing it

- **Layers:** click a name along the top to edit it. Each strip has on/off, level and pan. In the
  starting patch only Pad is on.
- **Keys + MIDI:** each layer has a lowest and highest key and a MIDI channel (or All). The
  on-screen keyboard plays channel 1, and what you play on it is not recorded by your DAW.
- **Controllers:** velocity, pitch bend (2 semitones), mod wheel, channel and polyphonic
  aftertouch, and sustain pedal.
- **Note Hold** and the sustain pedal keep drones going.
- **Voices:** up to 10 notes per layer.

## Presets

Along the top. **<** and **>** step through them, and **Init** is the starting patch. **Save...**
keeps your own, and **Delete** moves one of yours to the recycle bin. Loading a preset replaces
unsaved changes without asking, and leaves the master volume alone.

## Wavetables

On Pad, Drone and Atmos, **Import...** (or drop files or a folder on the panel) copies WAV
wavetables into the library. A wavetable here is a WAV made of 2048-sample frames, up to 256 of
them. They appear in the wave menu below the built-in waves, grouped by folder. **Delete...** moves
the selected table, or its whole folder, to the recycle bin.

No third-party wavetables are included. Wavetable import was developed and tested with the free
[Core Wavetable Collection from Echo Sound Works](https://www.echosoundworks.com/eswcorewavetables),
which you can download from their site under their terms.

## The layers

- **Pad, Drone, Atmos:** **Harmonic** moves through the wave, or through all the frames of an
  imported table. **Mirror** at full makes the middle oscillator move the opposite way to the outer
  two; at zero all three move together.
- **Sample:** load or drop in a recording (WAV, AIFF, FLAC, OGG or MP3; the first 5 minutes are
  used), or pick a noise source. The loop runs from **Start** to the end with a crossfade.
  **Follow Keys** off plays it at its original pitch on every key; on, C4 is the original pitch.
- **Grain:** granular playback of a loaded file, or the built-in choir. **Position** picks the spot
  and **Scan** moves it (negative runs backwards, centre or **Freeze** holds it). **Spray**
  scatters where grains start; **Size** and **Density** (or tempo sync) set how thick the cloud is,
  and **Jitter** how irregular. **Scatter** randomises grain pitch, and the menu that starts on
  **Any pitch** sets how: detune, or (Octaves, Fifths, Major, Minor) some grains jumping to those
  intervals. **Reverse** is the chance of a backwards grain, **Shape** runs from percussive through
  smooth to swelling, and **Spread** is stereo width.

## Controls

- **Filter:** low-, high- or band-pass at 6, 12, 24 or 48 dB per octave. Band-pass is per side and
  stops at 24. Resonance does nothing on 6 dB low- or high-pass.
- **Tempo sync:** in the Grain and LFO menus, **D** is dotted and **T** is triplet.
- **Matrix:** drag a cell up (positive) or down (negative); double-click clears it. The four
  right-hand columns can each be pointed at a different destination.
- **Typing values:** click a control's name, type a number and press Enter (Esc cancels).
  Double-click the Scan knob to set it to zero.

## Your files

| What | Where |
|---|---|
| Your presets | `%TMP%\DriftfieldPresets` |
| Wavetable library | `%TMP%\DriftfieldLibrary` |

These are in your temporary folder (paste a path into Explorer to open it). Windows Storage Sense,
Disk Cleanup and other clean-up tools may empty it, so back up anything you want to keep. Plan is to move
these to %APPDATA%

A DAW project and a preset remember **where** recordings and wavetables are, not the audio, so keep
those files in place. If one is missing, Driftfield says so: a synth layer plays its built-in wave,
and a sample or grain layer is silent until you load another file.

## Good to know

- Each new note starts at a random point in its waveform, and the **Drift** LFO shape is random, so
  two renders of the same part are not sample-for-sample identical.
- Starting the standalone once stopped all audio on a laptop, so it now uses DirectSound only.
  See [BUILDING.md](BUILDING.md#the-standalone-app-and-audio-drivers).

## Licence

Copyright (C) 2026-2027 Jonathan Leaver

Driftfield is free software: you can redistribute it and/or modify it under the terms of the GNU
Affero General Public License, version 3, as published by the Free Software Foundation. It is
distributed without any warranty. See [LICENSE](LICENSE) for the full text.

It is built with JUCE and the VST3 SDK, which have their own licences; see
[BUILDING.md](BUILDING.md#licences).

