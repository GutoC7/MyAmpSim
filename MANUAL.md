# 🎸 My Amp Sim - Official User Manual

Welcome to **My Amp Sim (V1.0)**, a low-latency digital guitar rig. This manual covers everything from basic signal routing to live-performance MIDI integration.

---

## 🎛️ 1. The User Interface
The UI is divided into three main sections:
1. **The Pedal Rack (Top):** 20 draggable buttons representing your signal chain.
2. **The Global Controls (Middle):** Master bypass, Tuner, MIDI Learn, and Preset management.
3. **The Active Pedal Screen (Bottom):** The main chassis where you adjust the parameters, view real-time graphs, or load custom IRs for the currently selected pedal.

---

## 🔗 2. The Dynamic Routing Matrix
Unlike physical pedalboards, you are not restricted by cables. My Amp Sim features a fully dynamic **20-slot routing matrix**.

* **To view a pedal:** Click any of the 20 buttons in the top rack to bring its controls to the main screen.
* **To rearrange your signal chain:** Click and hold a pedal in the top rack, and drag it along the rack. The other pedals slide aside and a blue outline shows where it will land when you release. Drop it away from the rack to put it back.
* **To bypass a pedal:** Click the `[ PEDAL OFF ]` checkbox on the left side of the screen, or right-click (or double-click) the pedal's button in the rack. Its LED glows green when the pedal is on, and turns dark red when it is off.
* **To undo a change:** Click the curved arrows next to `[ STEREO IN ]`, or press `Ctrl+Z` to undo and `Ctrl+Shift+Z` (or `Ctrl+Y`) to redo. This covers knobs, switches, pedal order, cabinets, presets and `[ RESET ALL SETTINGS ]`. Changes from a MIDI controller or DAW automation, and the looper's buttons, are not part of the history. Some DAWs keep `Ctrl+Z` for themselves, so use the arrows there.

---

## 🎹 3. Hardware Integration (MIDI Learn)
My Amp Sim is designed for live performance. You can map any physical MIDI controller (expression pedals, mod-wheels, or keyboard knobs) to any knob on the screen.

**How to map a controller:**
1. Click the `[ MIDI LEARN ]` toggle on the UI.
2. Click the knob on the screen you want to control. It shows `Move MIDI` while it waits.
3. Wiggle the physical knob or rock the expression pedal on your MIDI hardware. The knob now shows its controller number, such as `CC 11`.
4. Repeat for other knobs, then uncheck `[ MIDI LEARN ]`.

You can also right-click any knob to learn a controller, remove it, or remove all mappings. Each knob has one controller, so a new one replaces the old.

Your mappings are saved with your DAW session and in any preset you save. Loading a preset that has no mappings keeps your current ones.

### 📱 Phone and tablet remote
You can control everything you play with from an Android phone or tablet: presets, pedals and their order, knobs, cabinets, the looper, the tuner, undo and the master volume. The computer and the phone have to be on the same network.

**The first time:**
1. Install `MyAmpSimRemote.apk` on the phone or tablet (see below).
2. On the computer, click the small phone button to the left of the pedal screen, and tick **Allow phone and tablet control**. If Windows asks about the network, allow access on **private networks**.
3. Open the app and tap your computer in the list.
4. Type the pairing code shown on the computer. You only do this once for each device.

Phone control is off every time My Amp Sim starts, so repeat step 2 when you want to use it. The app then connects by itself.

**On the phone:** drag a knob up or down, or double-tap it for its default. Tap a pedal to open it, double-tap it to switch it on or off, and hold it to drag it to another place in the chain.

**Installing the app:** copy `MyAmpSimRemote.apk` to the phone, open it from the file manager, and allow that app to install unknown apps when Android asks.

**If the computer does not show up:** check that both are on the same Wi-Fi and not on a guest network. You can also type the address shown next to the pairing code. If that does not work either, Windows is probably blocking it: open **Allow an app through Windows Firewall** and tick **Private** for My Amp Sim. If your Wi-Fi is set to **Public network** in the Windows settings, change it to **Private network**.

**Who can connect:** only devices that gave the pairing code. **Forget all devices** in the same window makes every device pair again. The connection is not encrypted, so use it on a network you trust, such as your home Wi-Fi. Loading your own cabinet files and MIDI Learn stay on the computer.

Without the app, the same screen opens in any browser on the network, at the address shown next to the pairing code.

---

## 📊 4. Real-Time Audio Visualizer & Tuner
* **The Tuner:** Click `[ SHOW TUNER ]` to activate the heads-up display. The dots show how far off the note is (10 cents each), and the arrow shows whether to tune up or down. Everything turns green when the string is in tune. The input level is shown at the bottom: if it says "weak", turn up the gain on your audio interface.
* **The EQ Visualizer:** Click the `EQ` pedal in the top rack. The dark glass screen features a dual-graph display:
  * **Cyan Graph (Top):** A real-time FFT Spectrum Analyzer showing your exact frequency curve.
  * **Green Graph (Bottom):** A time-domain Oscilloscope showing the physical shape of your audio waveform, allowing you to visually see when your signal begins to clip.

---

## 🗄️ 5. The Tone Vault (Presets)
My Amp Sim comes pre-loaded with over 75 historically accurate rigs, emulating iconic guitarists like Steve Vai, EVH, and Yngwie Malmsteen.

* **Load a Preset:** Click the blue `[ PRESETS ]` button to open the sliding side-drawer. Double-click any preset to instantly snap all 20 pedals to the correct settings and routing order.
* **What stays put:** Switching presets leaves the master volume, the input mode and the looper alone, so a recorded loop keeps playing while you change tones. If you have not picked a cabinet yet, factory presets load a default one.
* **Preset Level:** The small `Preset dB` knob next to the master volume is saved with each preset and evens out their loudness, so you do not have to touch the master volume when you switch.
* **Updates:** When a new version of the plugin brings new or improved presets, they are installed the first time it opens. Presets you saved over or deleted stay that way. The ones that were replaced are kept in a `Previous Factory Presets` folder next to `Presets`, so you can still open them with `[ LOAD PRESET ]`.
* **Save a Preset:** Dial in your perfect tone and click the orange `[ SAVE PRESET ]` button. Your routing map, knob positions, cabinet and MIDI mappings will be safely written to an XML file on your hard drive.
* **Reset:** Panic button. Click the dark red `[ RESET ALL SETTINGS ]` button to instantly return every parameter to default. Pressed it by accident? Undo brings everything back.

---

## 🎨 6. Customization
If you prefer a specific aesthetic, you can replace the dark studio gradient background with an image of your choice.
* Click the `[ BG ]` button in the bottom right corner to open your file explorer and load a `.jpg` or `.png`.
* Click the `[ X ]` button to clear it and return to the default metallic theme.

---

## 🎛️ 7. The Pedal Glossary
* **Gate / Comp / Boost:** Studio-grade dynamics processing.
* **Distortion:** Features a 4x Oversampling engine to prevent digital aliasing. Choose between Tube, Overdrive, or Fuzz wave-shaping algorithms, or play through a whole amp: **British Amp** for cranked Marshall-style rock, and **High Gain** for tight Mesa-style metal and leads.
* **Pitch / Octaver:** Polyphonic shifting utilizing a granular delay buffer and Triangle Windowing to prevent zipper noise.
* **Chorus / Flanger / Phaser / Tremolo:** Analog-modeled modulation. The Chorus pedal utilizes a custom IIR low-pass filter on the wet signal to mimic the warmth of vintage "Bucket Brigade" chips. At Chorus Mix 0 your dry sound is untouched.
* **Auto-Wah:** A resonant bandpass filter with two modes. **LFO** sweeps by itself at the Wah LFO Rate. **Envelope** opens as you pick harder, set by Env Sensitivity, and always listens to your clean guitar, so it works anywhere in the chain.
* **Delay / Reverb:** Time-based effects capable of everything from slapback to massive cathedral echoes.
* **Acoustic Sim:** Hollows out magnetic pickups and injects a 3ms micro-delay to simulate the resonance of a wooden body.
* **Guitar Synth:** Monophonic synthesizer that follows the note you play, or a MIDI key. Choose between Sine, Square, or Sawtooth oscillators, and turn Synth Tone down for a darker sound.
* **Looper:** A 60-second tape machine. Features a custom state machine for seamless Stop -> Record -> Play -> Overdub transitions.
* **Bitcrusher / Ring Mod:** Destructive retro-hardware emulation for glitchy, lo-fi textures.
* **Cabinet (IR Loader):** A convolution engine that applies acoustic profiles to your raw signal. Use the built-in dropdown to select factory profiles, or click `LOAD .WAV IMPULSE` to import your own files.

---

## 🍎 8. Installing on a Mac
You need a Mac with an Apple chip (M1 or newer). The app is not registered with Apple, so macOS blocks it until you allow it.

**The app:**
1. Unzip `MyAmpSim-macOS.zip` and drag `My Amp Sim` into the Applications folder.
2. Open it. macOS says it can't check the app, so click **Done** (not **Move to Trash**).
3. Go to **System Settings > Privacy & Security**, scroll down to **Security** and click **Open Anyway**. The button stays there for about an hour after step 2.
4. Confirm with your Mac password. From then on it opens normally.
5. When macOS asks for the microphone, click **Allow**. That covers every audio input, including your interface. If you hear nothing afterwards, quit the app and open it again.
6. Click **Options > Audio/MIDI Settings**, pick your interface as input and output, and untick **Mute audio input**.

If you clicked **Don't Allow** by mistake, turn it on in **System Settings > Privacy & Security > Microphone**. After installing a new version, macOS may ask for all of this again.

**The VST3, for a DAW:** copy `My Amp Sim.vst3` into `/Library/Audio/Plug-Ins/VST3` (in Finder, use **Go > Go to Folder**). Then open Terminal, run the line below, and scan for plugins again in the DAW. The DAW itself also needs microphone permission.

`sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/My Amp Sim.vst3"`

Shortcuts use `Cmd` instead of `Ctrl`. A cabinet file you loaded on Windows has to be picked again on the Mac.

---

## 📜 9. Credits & Open Source Acknowledgements
My Amp Sim is a passion project built on the shoulders of the audio engineering community. 

**Impulse Response Audio Assets**
The factory Cabinet Impulse Responses embedded within this software are derived from the exceptional **AC30BMS Impulse Response Pack**.
* **Creator:** km.202257 
* **Source / Documentation:** Included in the repository as `AC30BMS IR Pack Guide (km.202257).pdf`. 
* **Forum:** [Fractal Audio Systems Forum Profile](https://forum.fractalaudio.com/members/km-202257.62317/)

**C++ & DSP Framework**
Built utilizing the **JUCE** audio plugin framework, leveraging its core DSP module for FFT transforms, convolution, and oversampling protocols.
