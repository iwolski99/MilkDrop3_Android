# MilkDrop 3 for Android

The classic MilkDrop music visualizer on your phone, with the effects from MilkDrop 3 Player for PC.

- 552 MilkDrop presets that change in time with the music
- Plays your own files (MP3, FLAC, WAV, M4A, OGG and whatever else your phone can decode), reacts to other apps, or listens through the microphone
- Kaleidoscope, bloom, god rays, color looks, glitch, echo trails, trip layer and more, all adjustable
- Version 2: 15 Neo scenes (fractals, curved space, 4D shapes, fluid, particles), 3D mode for every preset, Auto VJ and preset breeding. One tap on **V2** in the top bar goes back to version 1
- Needs Android 10 or newer and a 64-bit phone

**Download:** open the [latest release](../../releases/tag/latest) on your phone and tap `MilkDrop3.apk`.

## Controls
Swipe left or right to change presets. Tap to show the controls. Double tap to play or pause.

## Building
Every push to `main` builds the APK with GitHub Actions. Locally: clone with `--recurse-submodules`, then `gradle assembleRelease` (JDK 17, Android SDK 35, NDK, CMake).
`app/debug.keystore` is a public throwaway key, used so new builds install over old ones. Use your own private key for a store release.

## Credits
- Presets belong to their authors, named in each preset title.
- Preset engine: [projectM](https://github.com/projectM-visualizer/projectm), LGPL 2.1, used unmodified as a shared library (`libprojectM`).
- MilkDrop by Ryan Geiss; MilkDrop 3 by milkdrop2077.
