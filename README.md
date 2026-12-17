# Sanctum — Church Reverb (VST3)

A church / cathedral reverb for Ableton Live 12 and any VST3 host.

## Installing in Ableton Live 12 (Windows)

1. Unzip `Sanctum\_Church\_Reverb\_VST3\_Windows\_x64.zip`.
2. Copy the whole **`Sanctum Church Reverb.vst3`** folder to
`C:\\Program Files\\Common Files\\VST3\\`
3. In Live: **Options › Settings › Plug-Ins**, turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
4. In the Browser, open **Plug-Ins › Sanctum Audio › Sanctum Church Reverb** and drag it onto a track.

Tip: for the classic setup, put it on a **Return track** and choose the preset
*Return Track - 100% Wet*, then send each instrument to it.

## macOS

A Mac build has to be compiled on a Mac (or by the included GitHub Actions workflow):

```bash
# needs Xcode + CMake (brew install cmake)
cmake -B build -G Xcode
cmake --build build --config Release --target Sanctum\_VST3 Sanctum\_AU
cp -R "build/Sanctum\_artefacts/Release/VST3/Sanctum Church Reverb.vst3" \~/Library/Audio/Plug-Ins/VST3/
cp -R "build/Sanctum\_artefacts/Release/AU/Sanctum Church Reverb.component" \~/Library/Audio/Plug-Ins/Components/



codesign --force --deep -s - "build/Sanctum\_artefacts/Release/VST3/Sanctum Church Reverb.vst3"

cp -R "build/Sanctum\_artefacts/Release/VST3/Sanctum Church Reverb.vst3" \~/Library/Audio/Plug-Ins/VST3/
```

Or push this folder to a GitHub repository: `.github/workflows/build.yml` builds a universal
(Apple Silicon + Intel) VST3/AU and a Windows VST3, which you download from the Actions tab.
If macOS blocks a downloaded build: `xattr -dr com.apple.quarantine \~/Library/Audio/Plug-Ins/VST3/Sanctum\*`.

## The controls

|Section|Control|What it does|
|-|-|-|
|Space|Chapel / Church / Cathedral / Basilica|Room geometry of the early reflections (stone image-source model) and base size of the tail|
|Reverb|Pre-Delay|Gap before the first reflection (0–250 ms)|
||Size|Scales the room: echo spacing and density|
||Decay|RT60 of the mid band (0.4–12 s)|
||Diffusion|Grainy, distinct stone echoes (low) to a smooth bloom (high)|
||Motion|Slow modulation of the tail; removes metallic ringing|
|Damping|Low Freq / Low Ratio|Bass decay multiplier below the crossover (stone holds the lows: 1.2–1.5x)|
||High Freq / High Ratio|Treble decay multiplier above the crossover (air absorption: 0.4–0.6x)|
|Reverb EQ|Lo Cut / Hi Cut|Filters on the reverb only|
|Levels|Early / Reverb / Width|Balance of reflections vs tail, stereo width up to 150 %|
|Output|Dry/Wet, Output|Equal-power mix and output gain|

**The graphs are editable**: drag the pre-delay flag and the decay handle on the envelope; drag the
LOW / HIGH nodes, the gold decay curve and the LO CUT / HI CUT flags on the frequency graph.
Double-click a handle or a knob to reset it. Ctrl/Cmd-drag a knob for fine adjustment, or click a value box and type.

Toolbar: Undo / Redo, A/B comparison with A→B copy, preset browser with < > stepping,
and Save / Load of `.sanctum` preset files (stored in `Documents/Sanctum Presets`).

## Under the hood

* Early reflections from a 3rd-order image-source model of a rectangular stone nave (up to \~60 taps, panned by arrival direction).
* Late field: 4-stage allpass diffuser into a 16-line feedback delay network with a Hadamard mixing matrix,
per-line low-shelf / high-shelf decay filters (3-band RT60), and quadrature-LFO delay modulation with Hermite interpolation.
* Measured RT60 is within 2 % of the Decay setting; the Gothic Cathedral preset measures 6.7 s at 125 Hz, 5.2 s at 1 kHz
and 2.7 s at 8 kHz, the bass-heavy, darkening decay typical of large stone churches.

## Building from source

```bash
cmake -B build -DCMAKE\_BUILD\_TYPE=Release        # downloads JUCE 8.0.9 automatically
cmake --build build --config Release --target Sanctum\_VST3
```

Windows cross-build from Linux (MinGW, which needs JUCE 7.0.12):

```bash
cmake -B build-win -G Ninja -DCMAKE\_BUILD\_TYPE=Release \\
      -DCMAKE\_TOOLCHAIN\_FILE=cmake-mingw-toolchain.cmake -DSANCTUM\_JUCE\_PATH=/path/to/JUCE-7.0.12
cmake --build build-win --target Sanctum\_VST3
```

`-DSANCTUM\_BUILD\_TESTS=ON` builds `SanctumTests`, which measures RT60, checks every preset for
stability and writes an impulse response and a UI snapshot.

Built with JUCE (GPLv3 / commercial licence). VST is a trademark of Steinberg Media Technologies GmbH.

