# 🎸 My Amp Sim
**A guitar amp and multi-effects simulator for Windows and macOS, with an Android remote control. Built in C++ with JUCE.**

![C++](https://img.shields.io/badge/C++-17-blue.svg)
![JUCE](https://img.shields.io/badge/JUCE-8.0-darkorange.svg)
![CMake](https://img.shields.io/badge/CMake-3.22+-green.svg)
![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20macOS-lightgrey.svg)
![Formats](https://img.shields.io/badge/Formats-VST3%20%7C%20Standalone-lightgrey.svg)
[![Build](https://github.com/GutoC7/MyAmpSim/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/GutoC7/MyAmpSim/actions/workflows/build.yml)

My Amp Sim is a complete guitar rig: 20 pedals you can put in any order, amp and cabinet sounds, a tuner, a looper and 81 presets inspired by famous guitarists. Use it on its own as an app, or as a VST3 plugin in your DAW. It began as a deep dive into Digital Signal Processing (DSP) and real-time audio.

![My Amp Sim with the EQ pedal open, showing the live spectrum and waveform](Assets/ui_screenshot.png)

## ⬇️ Download
Get the latest version from the **[Releases page](https://github.com/GutoC7/MyAmpSim/releases)**.

| Your device | File | What you need |
| --- | --- | --- |
| Windows PC | `MyAmpSim-Windows.zip` | 64-bit Windows |
| Mac | `MyAmpSim-macOS.zip` | Apple chip (M1 or newer), macOS 11 or newer |
| Android phone or tablet | `MyAmpSimRemote.apk` | Android 8 or newer, and My Amp Sim running on a computer |

Each zip has the standalone app, the VST3 plugin and the manual.

* **Windows:** unzip it and open `My Amp Sim.exe`. If Windows says it protected your PC, click **More info**, then **Run anyway**.
* **Mac:** macOS blocks the app the first time, because it is not registered with Apple. [Chapter 8 of the manual](MANUAL.md#-8-installing-on-a-mac) shows how to allow it.
* **VST3 on Windows:** copy `My Amp Sim.vst3` into `C:\Program Files\Common Files\VST3` and scan for plugins in your DAW.

The **[manual](MANUAL.md)** explains every pedal and button.

## ✨ Features
* **20 pedals in any order:** drag a pedal along the rack to move it, and right-click it to switch it on or off.
* **Five distortion voices:** Tube, Overdrive and Fuzz, plus two whole amps: British Amp for cranked Marshall-style rock and High Gain for Mesa-style metal and leads.
* **Cabinets:** choose a built-in cabinet or load your own impulse response (`.wav`).
* **81 presets:** tones inspired by Steve Vai, EVH, Malmsteen, Metallica, Pink Floyd and many more. Their loudness is evened out, and your own presets save the pedal order, knobs, cabinet and MIDI mappings.
* **Tuner:** dots and arrows show how far off the string is, and which way to turn the peg.
* **Looper:** record up to 60 seconds, play it back and add more on top. The loop keeps playing while you change presets.
* **Live spectrum and waveform:** the EQ pedal shows the frequencies and the shape of your sound as you play.
* **MIDI Learn:** control any knob with an expression pedal or a MIDI controller. Click the knob, move the controller, and you're done.
* **Undo and redo:** for knobs, switches, pedal order, cabinets and whole presets, up to 100 steps.

| Group | Pedals |
| --- | --- |
| Dynamics and tone | Noise Gate, Compressor, Booster, Distortion, EQ, Cabinet |
| Pitch | Pitch Shifter, Octaver, Guitar Synth |
| Modulation | Auto-Wah (LFO or envelope), Phaser, Flanger, Tremolo, Chorus, Ring Modulator |
| Time | Delay, Reverb, Looper |
| Character | Acoustic Simulator, Bitcrusher |

## 📱 Phone and tablet remote
Control the rig from an Android phone or tablet on the same network: presets, pedals and their order, knobs, cabinets, the looper, the tuner and undo. Click the phone button in My Amp Sim, allow phone control, and type the pairing code on your device once. Without the app, the same screen opens in any web browser on the network.

![The remote control on a tablet, with the preset list, the pedals and the Auto-Wah knobs](Assets/remote_screenshot.png)

Phone control is off every time the program starts. The connection is not encrypted, so use it on a network you trust. The [manual](MANUAL.md#-phone-and-tablet-remote) has the full steps.

## 🛠️ How it works
* **Distortion:** runs at 4x oversampling to reduce aliasing. This adds about 1.3 ms of latency at 48 kHz, which is reported to the DAW so tracks stay lined up.
* **Pitch tracking:** the tuner and the Guitar Synth detect single notes with a method based on YIN. It gives a confidence value for each reading and rejects octave errors.
* **Guitar Synth:** sine, square and sawtooth oscillators with PolyBLEP anti-aliasing. It follows your guitar or a MIDI key.
* **Cabinets:** convolution with impulse responses. CMake finds the `.wav` files in `Assets/` and builds them into the program.
* **Real-time safety:** the audio thread shares data with the window through atomics and never waits for it. The tests check that processing audio does not allocate memory.
* **Remote control:** the plugin serves the control page itself, over HTTP and WebSocket on a background thread that the audio thread never touches.

| Folder | What is in it |
| --- | --- |
| `Source/` | The plugin: processor, window, parameters, saved state, presets and undo |
| `Source/Effects/`, `Source/DSP/` | The pedals, and the building blocks they share |
| `Source/UI/` | The parts of the window |
| `Source/Remote/` | The remote control server and its web page |
| `Android/` | The Android app |
| `Tests/` | Automated tests that run without a DAW or an audio interface |

## 🚀 Build it yourself
You need Git, CMake 3.22 or newer, and Visual Studio 2022 (Windows) or Xcode (Mac). JUCE is included in the repository.

```bash
git clone https://github.com/GutoC7/MyAmpSim.git
cd MyAmpSim
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target MyAmpSim_Standalone
```

The app is then in `build/MyAmpSim_artefacts/Release/Standalone/`. For the plugin, build the target `MyAmpSim_VST3`. It is also copied to your VST3 folder, so on Windows run that command as administrator.

**Tests:**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMYAMPSIM_BUILD_TESTS=ON
cmake --build build --config Release --target MyAmpSimTests
ctest --test-dir build -C Release --output-on-failure
```

**Android app:** run `./gradlew assembleRelease` in the `Android/` folder. You need Java and the Android SDK, and a signing key before Android will install the result.

**Builds between releases:** GitHub Actions builds and tests the Windows and macOS versions for every pull request and every change to `main`. Open a run in the [Actions tab](https://github.com/GutoC7/MyAmpSim/actions/workflows/build.yml) and download them under **Artifacts** (you need to be signed in to GitHub).

**Making a release:** set the new version in `CMakeLists.txt`, and raise `versionCode` in `Android/app/build.gradle` if the Android app changed. Then push a tag with the same number, such as `v1.0.0`. When the builds and tests pass, a draft with the Windows, macOS and Android downloads appears under **Releases**, ready to publish. The Android app is signed with the repository secrets `MYAMPSIM_ANDROID_KEY` (the key file as base64) and `MYAMPSIM_ANDROID_KEY_PASSWORD`.

## 👨‍💻 About the developer
Developed by Augusto (Guto), a Computer Science student in his final year at FC-UNESP. This project is the C++ foundation for an upcoming Course Completion Project (TCC) on real-time musical harmony analysis, which combines Fourier transforms with machine learning models.

## 📜 Licence and credits
* The source code is available under the [GNU General Public License v3](LICENSE).
* Built with [JUCE](https://juce.com), used under the AGPLv3.
* The AC30BMS cabinet sounds are by **km.202257**. See the [IR pack guide](<AC30BMS IR Pack Guide (km.202257).pdf>) and the [credits in the manual](MANUAL.md#-9-credits--open-source-acknowledgements).
