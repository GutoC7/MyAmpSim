// Headless tests for the audio engine, saved state and rack buttons.
// They run the real processor with synthetic signals, so no DAW or audio device is needed.
#include <atomic>
#include <cstdlib>
#include <limits>
#include <new>
#include <thread>

// --- ALLOCATION COUNTER ---
// Counts heap allocations made by this thread while counting is on.
// On Linux malloc is counted, which catches everything. Elsewhere only operator new is.
static thread_local bool countAllocations = false;
static thread_local int numAllocations = 0;

#if defined(__linux__) && defined(__GLIBC__)
extern "C" void* __libc_malloc(size_t);
extern "C" void* __libc_calloc(size_t, size_t);
extern "C" void* __libc_realloc(void*, size_t);
extern "C" void* malloc(size_t n) { if (countAllocations) ++numAllocations; return __libc_malloc(n); }
extern "C" void* calloc(size_t a, size_t b) { if (countAllocations) ++numAllocations; return __libc_calloc(a, b); }
extern "C" void* realloc(void* p, size_t n) { if (countAllocations) ++numAllocations; return __libc_realloc(p, n); }
#else
void* operator new(size_t n)
{
    if (countAllocations) ++numAllocations;
    if (auto* p = std::malloc(n > 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
#endif

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/PresetFactory.h"
#include "../Source/DSP/DelayLine.h"
#include "../Source/DSP/SimpleOscillator.h"

class MyAmpSimTests : public juce::UnitTest
{
public:
    MyAmpSimTests() : juce::UnitTest("MyAmpSim") {}

    void runTest() override
    {
        testAllocations();
        testInvalidInput();
        testCabinetWhilePlaying();
        testInputModes();
        testBitcrusher();
        testAcousticSim();
        testGuitarSynth();
        testLooper();
        testLatency();
        testPitchTracker();
        testTunerSteadiness();
        testTunerDisplay();
        testMidiCC();
        testMidiLearn();
        testRackSync();
        testDragging();
        testState();
        testSavedSwitches();
        testHostilePresets();
        testPresetSwitching();
        testCabinetAndMidiState();
        testAmpVoices();
        testPresetInstaller();
        testPresetDrawer();
        testKnobSmoothing();
        testDelayQuality();
        testChorusMix();
        testAutoWah();
        testSynthQuality();
        testUndo();
        testRightClickBypass();
        testParameterNames();
        testRemotePairing();
        testRemoteCommands();
        testRemoteServer();
    }

private:
    using Processor = MyAmpSimAudioProcessor;
    enum Pedal { eq = 4, dist = 3, acoustic = 15, synth = 16, looper = 17, crusher = 18, chorus = 12, reverb = 14,
                 booster = 2, wah = 8, delay = 13, ringMod = 19 };

    juce::MidiBuffer noMidi;

    static void set(Processor& p, const juce::String& id, float value)
    {
        if (auto* param = p.apvts.getParameter(id)) param->setValueNotifyingHost(param->convertTo0to1(value));
    }
    static float get(Processor& p, const juce::String& id) { return p.apvts.getRawParameterValue(id)->load(); }
    static void turnOn(Processor& p, int pedal) { set(p, "byp_" + juce::String(pedal), 0.0f); }

    static void prepare(Processor& p, double sampleRate = 48000.0, int blockSize = 128)
    {
        p.setRateAndBufferSizeDetails(sampleRate, blockSize);
        p.prepareToPlay(sampleRate, blockSize);
    }

    // Continuous sine. The right side is inverted and at half level if stereo is true.
    struct Sine
    {
        double sampleRate, hz;
        bool stereo = false;
        juce::int64 position = 0;

        void fill(juce::AudioBuffer<float>& b)
        {
            for (int i = 0; i < b.getNumSamples(); ++i, ++position) {
                auto s = 0.3f * (float)std::sin(juce::MathConstants<double>::twoPi * hz * (double)position / sampleRate);
                b.setSample(0, i, s);
                b.setSample(1, i, stereo ? s * -0.5f : s);
            }
        }
    };

    static float maxLeftRightDifference(const juce::AudioBuffer<float>& b)
    {
        float d = 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i) d = juce::jmax(d, std::abs(b.getSample(0, i) - b.getSample(1, i)));
        return d;
    }

    void testInvalidInput()
    {
        beginTest("Corrupted input samples never silence the pedals or the tuner");
        for (int pedal = -1; pedal < 20; ++pedal) {
            Processor clean, corrupted;
            float levels[2];
            for (auto* p : { &clean, &corrupted }) {
                prepare(*p);
                if (pedal >= 0) turnOn(*p, pedal);
                juce::AudioBuffer<float> b(2, 128);
                Sine sine{ 48000.0, 196.0 };
                float peak = 0.0f;
                for (int block = 0; block < 600; ++block) {
                    sine.fill(b);
                    if (p == &corrupted && block == 50)
                        for (int channel = 0; channel < 2; ++channel) {
                            b.setSample(channel, 10, std::numeric_limits<float>::quiet_NaN());
                            b.setSample(channel, 20, std::numeric_limits<float>::infinity());
                            b.setSample(channel, 30, -1.0e30f);
                            b.setSample(channel, 40, 999.0f);
                        }
                    p->processBlock(b, noMidi);
                    if (block >= 500) for (int i = 0; i < 128; ++i) {
                        const float value = std::abs(b.getSample(0, i));
                        peak = value <= peak ? peak : value; // Keeps a NaN
                    }
                }
                levels[p == &corrupted] = peak;
                expectWithinAbsoluteError(p->currentPitchHz.load(), 196.0f, 1.0f, "tuner, pedal " + juce::String(pedal));
            }
            expect(std::isfinite(levels[1]) && levels[1] > 0.5f * levels[0], "pedal " + juce::String(pedal) + ": " + juce::String(levels[1]));
        }
    }

    void testCabinetWhilePlaying()
    {
        beginTest("Cabinets change while playing, without allocating on the audio thread");
        Processor p;
        prepare(p);
        turnOn(p, MyAmpSimAudioProcessor::cabPedalIndex);
        std::atomic<bool> stop{ false }, valid{ true };
        std::atomic<int> allocations{ 0 };
        std::thread audio([&] {
            juce::AudioBuffer<float> b(2, 128);
            Sine sine{ 48000.0, 196.0 };
            while (!stop) {
                sine.fill(b);
                numAllocations = 0;
                countAllocations = true;
                p.processBlock(b, noMidi);
                countAllocations = false;
                allocations += numAllocations;
                if (!(b.getMagnitude(0, 128) < 100.0f)) valid = false;
                juce::Thread::sleep(1);
            }
        });
        for (int i = 0; i < 60; ++i) {
            if (i % 3 == 2) p.clearCabinet(); else p.loadBuiltInIR(i % 3);
            juce::Thread::sleep(i % 7);
        }
        p.clearCabinet();
        juce::Thread::sleep(500);
        stop = true;
        audio.join();
        expect(valid);
        expectEquals(allocations.load(), 0);

        // The last choice wins: no cabinet, so the audio passes unchanged
        juce::AudioBuffer<float> b(2, 128);
        Sine sine{ 48000.0, 196.0 };
        float peak = 0.0f;
        for (int i = 0; i < 100; ++i) { sine.fill(b); const float in = b.getMagnitude(0, 128); p.processBlock(b, noMidi); if (i > 50) peak = juce::jmax(peak, std::abs(b.getMagnitude(0, 128) - in)); }
        expectLessThan(peak, 0.001f);
    }

    void testAllocations()
    {
        beginTest("The audio thread never allocates");
        for (int pedal = -1; pedal < 20; ++pedal) {
            Processor p;
            prepare(p);
            if (pedal >= 0) turnOn(p, pedal);

            juce::AudioBuffer<float> b(2, 128);
            Sine sine{ 48000.0, 196.0 };
            int total = 0;
            for (int block = 0; block < 100; ++block) {
                sine.fill(b);
                set(p, "eq_low", (float)(block % 10)); // Keep the filter knobs moving
                set(p, "ac_body", (float)(block % 10));
                set(p, "wah_mode", (float)(block % 2));
                numAllocations = 0;
                countAllocations = block > 10;
                p.processBlock(b, noMidi);
                countAllocations = false;
                total += numAllocations;
            }
            expectEquals(total, 0, "pedal " + juce::String(pedal));
        }
    }

    void testInputModes()
    {
        beginTest("Mono mode feeds input 1 to both sides, stereo mode keeps both inputs");
        for (bool stereo : { false, true }) {
            Processor p;
            prepare(p);
            set(p, "input_mode", stereo ? 1.0f : 0.0f);
            juce::AudioBuffer<float> b(2, 512);
            Sine sine{ 48000.0, 196.0, true };
            sine.fill(b);
            p.processBlock(b, noMidi);
            expectWithinAbsoluteError(b.getMagnitude(1, 100, 400) / b.getMagnitude(0, 100, 400), stereo ? 0.5f : 1.0f, 0.001f);
        }

        beginTest("A mono input bus reaches both sides, and surround inputs are refused");
        Processor p;
        auto layout = p.getBusesLayout();
        layout.inputBuses.set(0, juce::AudioChannelSet::mono());
        expect(p.setBusesLayout(layout));
        prepare(p);
        juce::AudioBuffer<float> b(2, 512);
        Sine sine{ 48000.0, 196.0 };
        sine.fill(b);
        b.clear(1, 0, 512);
        p.processBlock(b, noMidi);
        expectGreaterThan(b.getMagnitude(1, 100, 400), 0.2f);

        layout.inputBuses.set(0, juce::AudioChannelSet::create5point1());
        expect(!p.setBusesLayout(layout));
    }

    void testBitcrusher()
    {
        beginTest("Bitcrusher treats both channels the same");
        for (int blockSize : { 32, 64, 512 }) {
            Processor p;
            prepare(p, 48000.0, blockSize);
            turnOn(p, crusher);
            set(p, "bc_down", 10.0f);
            juce::AudioBuffer<float> b(2, blockSize);
            Sine sine{ 48000.0, 196.0 };
            for (int block = 0; block < 50; ++block) {
                sine.fill(b);
                p.processBlock(b, noMidi);
                expectEquals(maxLeftRightDifference(b), 0.0f);
            }
        }

        beginTest("Bitcrusher at downsample 1 and full depth is clean");
        Processor p;
        prepare(p);
        turnOn(p, crusher);
        set(p, "bc_down", 1.0f);
        set(p, "bc_bits", 24.0f);
        juce::AudioBuffer<float> wet(2, 128), dry(2, 128);
        Processor bypassed;
        prepare(bypassed);
        Sine a{ 48000.0, 196.0 }, c{ 48000.0, 196.0 };
        float worst = 0.0f;
        for (int block = 0; block < 5; ++block) {
            a.fill(wet);
            c.fill(dry);
            p.processBlock(wet, noMidi);
            bypassed.processBlock(dry, noMidi);
            for (int i = 0; i < 128; ++i) worst = juce::jmax(worst, std::abs(wet.getSample(0, i) - dry.getSample(0, i)));
        }
        expectLessThan(worst, 0.0001f);
    }

    void testAcousticSim()
    {
        beginTest("Acoustic Sim keeps left and right apart");
        Processor p;
        prepare(p);
        turnOn(p, acoustic);
        set(p, "ac_reso", 1.0f);
        juce::AudioBuffer<float> b(2, 128);
        Sine sine{ 48000.0, 196.0 };
        for (int block = 0; block < 50; ++block) {
            sine.fill(b);
            p.processBlock(b, noMidi);
            expectEquals(maxLeftRightDifference(b), 0.0f);
        }
    }

    void testGuitarSynth()
    {
        beginTest("Guitar Synth at mix 0 keeps the stereo image");
        Processor p;
        prepare(p, 48000.0, 512);
        turnOn(p, reverb);
        turnOn(p, synth);
        set(p, "rvb_mix", 1.0f);
        set(p, "syn_mix", 0.0f);
        juce::AudioBuffer<float> b(2, 512);
        Sine sine{ 48000.0, 196.0 };
        for (int block = 0; block < 50; ++block) {
            sine.fill(b);
            p.processBlock(b, noMidi);
        }
        expectGreaterThan(maxLeftRightDifference(b), 0.05f);
    }

    void testLooper()
    {
        beginTest("The looper keeps the take, with or without pressing Stop before Play");
        for (bool viaStop : { false, true }) {
            Processor p;
            prepare(p);
            turnOn(p, looper);
            set(p, "loop_level", 1.0f);
            juce::AudioBuffer<float> b(2, 128);
            Sine sine{ 48000.0, 196.0 };
            auto silentBlock = [&] { b.clear(); p.processBlock(b, noMidi); return b.getMagnitude(0, 128); };

            // A long take followed by a short one: the end of the long one must never come back
            set(p, "loop_state", 1.0f);
            for (int i = 0; i < 100; ++i) { sine.fill(b); p.processBlock(b, noMidi); }
            set(p, "loop_state", 0.0f);
            for (int i = 0; i < 2; ++i) silentBlock();

            set(p, "loop_state", 1.0f);
            sine.fill(b);
            p.processBlock(b, noMidi);
            for (int i = 0; i < 9; ++i) silentBlock();
            if (viaStop) { set(p, "loop_state", 0.0f); silentBlock(); }

            set(p, "loop_state", 2.0f);
            for (int i = 0; i < 30; ++i) {
                float peak = silentBlock();
                if (i % 10 == 0) expectGreaterThan(peak, 0.2f);
                else if (i % 10 >= 2) expectLessThan(peak, 0.0001f); // The plugin's latency spills into the block after
            }
        }
    }

    void testLatency()
    {
        beginTest("The reported latency is what comes out, with distortion on or off");
        for (bool on : { false, true }) {
            Processor p;
            prepare(p, 48000.0, 512);
            if (on) turnOn(p, dist);
            set(p, "drive", 1.0f);
            juce::AudioBuffer<float> b(2, 512);
            b.clear();
            b.setSample(0, 0, 0.01f);
            p.processBlock(b, noMidi);
            int peakPosition = 0;
            for (int i = 0; i < 512; ++i)
                if (std::abs(b.getSample(0, i)) > std::abs(b.getSample(0, peakPosition))) peakPosition = i;
            expectWithinAbsoluteError(peakPosition, p.getLatencySamples(), 1);
            expectGreaterThan(p.getLatencySamples(), 0);
        }
    }

    void testPitchTracker()
    {
        beginTest("The tuner finds the open strings at every sample rate");
        for (double sampleRate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 }) {
            for (double hz : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26 }) {
                Processor p;
                prepare(p, sampleRate);
                juce::AudioBuffer<float> b(2, 128);
                for (double t = 0.0; t < 1.0;) { // Decaying tone with ten harmonics, like a plucked string
                    for (int i = 0; i < 128; ++i, t += 1.0 / sampleRate) {
                        double s = 0.0;
                        for (int h = 1; h <= 10; ++h)
                            s += std::sin(juce::MathConstants<double>::twoPi * hz * h * std::sqrt(1.0 + 0.00008 * h * h) * t + h) / h
                                 * std::exp(-t * (0.8 + 0.5 * h));
                        b.setSample(0, i, 0.3f * (float)s);
                    }
                    p.processBlock(b, noMidi);
                }
                expectLessThan(std::abs(1200.0 * std::log2(p.currentPitchHz.load() / hz)), 3.0,
                    juce::String(hz) + " Hz at " + juce::String(sampleRate));
            }
        }
    }

    void testTunerSteadiness()
    {
        beginTest("The tuner holds one steady note on a weak, noisy signal");
        for (double hz : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63 }) {
            Processor p;
            prepare(p);
            juce::Random random(1);
            juce::AudioBuffer<float> b(2, 128);
            int wrong = 0;
            for (int block = 0; block < 560; ++block) { // 1.5 seconds, peaking near -30 dBFS, with hiss and 60 Hz hum
                for (int i = 0; i < 128; ++i) {
                    const double t = (block * 128 + i) / 48000.0;
                    double s = 0.0;
                    for (int h = 1; h <= 10; ++h)
                        s += (h == 1 ? 0.5 : 1.0) * std::sin(juce::MathConstants<double>::twoPi * hz * h * t + h) / h * std::exp(-t * (0.6 + 0.3 * h));
                    const double hum = 0.0006 * std::sin(juce::MathConstants<double>::twoPi * 60.0 * t);
                    b.setSample(0, i, (float)(0.0176 * s + hum) + 0.0003f * (random.nextFloat() - 0.5f));
                }
                p.processBlock(b, noMidi);
                const float found = p.currentPitchHz.load();
                if (block > 40 && (found <= 0.0f || std::abs(1200.0 * std::log2(found / hz)) > 10.0)) ++wrong;
            }
            expectEquals(wrong, 0, juce::String(hz) + " Hz");
        }
    }

    void testTunerDisplay()
    {
        beginTest("The tuner display shows which way and how far to tune");
        TunerDisplay display;
        auto show = [&](float hz) { for (int i = 0; i < 40; ++i) display.update(hz, 0.1f); };

        show(110.0f * std::exp2(-20.0f / 1200.0f));
        expectEquals(display.getNote(), 45);
        expectWithinAbsoluteError(display.getCents(), -20.0f, 0.5f);
        expect(!display.isInTune());

        show(110.0f);
        expect(display.isInTune());

        show(110.0f * std::exp2(55.0f / 1200.0f)); // Just past halfway to the next note must not flip the name
        expectEquals(display.getNote(), 45);

        for (int i = 0; i < 60; ++i) display.update(0.0f, 0.0f);
        expectEquals(display.getNote(), -1);
    }

    void testMidiCC()
    {
        beginTest("A mapped MIDI controller moves its knob");
        Processor p;
        prepare(p);
        p.bindCC(11, "drive");
        juce::AudioBuffer<float> b(2, 128);
        b.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 0);
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 12, 0), 1); // Not mapped
        p.processBlock(b, midi);
        expectEquals(get(p, "drive"), 100.0f);
    }

    static void sendCC(Processor& p, int cc, int value)
    {
        juce::AudioBuffer<float> b(2, 128);
        b.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, cc, value), 0);
        p.processBlock(b, midi);
    }

    static void collectKnobs(juce::Component& parent, juce::Array<MidiKnob*>& knobs)
    {
        for (auto* child : parent.getChildren()) {
            if (auto* knob = dynamic_cast<MidiKnob*>(child)) knobs.add(knob);
            collectKnobs(*child, knobs);
        }
    }

    void testMidiLearn()
    {
        beginTest("MIDI Learn works knob first or controller first");
        Processor p;
        prepare(p);
        auto* drive = p.apvts.getParameter("drive");
        auto* master = p.apvts.getParameter("master_vol");
        auto* eqLow = p.apvts.getParameter("eq_low");

        sendCC(p, 5, 10); // Before learn mode: must not count
        p.setMidiLearnActive(true);
        p.learnParameter("master_vol");
        expectEquals(p.findCC(master), -1);
        sendCC(p, 11, 127);
        expectEquals(p.findCC(master), 11);
        expectEquals(get(p, "master_vol"), 3.0f);

        sendCC(p, 11, 100); // The same pedal still settling must not be given to the next knob
        p.learnParameter("eq_low");
        expectEquals(p.findCC(eqLow), -1);
        sendCC(p, 12, 0);
        expectEquals(p.findCC(eqLow), 12);

        sendCC(p, 13, 64);
        p.learnParameter("drive");
        expectEquals(p.findCC(drive), 13);

        beginTest("Each knob has one controller, and mappings can be removed");
        p.learnParameter("drive");
        sendCC(p, 14, 64);
        expectEquals(p.findCC(drive), 14);
        expect(p.ccBindings[13].load() == nullptr);

        p.setMidiLearnActive(false);
        sendCC(p, 20, 64);
        expectEquals(p.lastMovedCC.load(), -1);
        p.unbindParameter("drive");
        expectEquals(p.findCC(drive), -1);
        expectEquals(p.findCC(master), 11);
        p.unbindAll();
        expectEquals(p.findCC(master), -1);

        beginTest("Every knob supports MIDI Learn and shows its controller");
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        juce::Array<MidiKnob*> knobs;
        collectKnobs(*editor, knobs);
        int sliders = 0;
        for (auto* param : p.getParameters())
            if (dynamic_cast<juce::AudioParameterFloat*>(param) != nullptr) ++sliders;
        expectEquals(knobs.size(), sliders);

        p.bindCC(7, "eq_mid");
        int shown = 0;
        for (auto* knob : knobs) { knob->refresh(); if (knob->getShownCC() == 7) ++shown; }
        expectEquals(shown, 1);

        p.setMidiLearnActive(true);
        editor.reset();
        expect(!p.isMidiLearnActive.load(), "closing the window ends learn mode");
    }

    static int countMisplacedButtons(Processor& p, juce::Component& editor)
    {
        int misplaced = 0;
        for (auto* child : editor.getChildren())
            if (auto* btn = dynamic_cast<DraggableRackButton*>(child))
                if (p.routingMap[btn->currentSlotIndex].load() != btn->fixedPedalID) ++misplaced;
        return misplaced;
    }

    void testRackSync()
    {
        beginTest("Rack buttons follow the audio engine's pedal order");
        Processor p;
        auto open = [&] { return std::unique_ptr<MyAmpSimEditor>(static_cast<MyAmpSimEditor*>(p.createEditor())); };

        auto editor = open();
        editor->movePedal(0, 5);
        expectEquals(countMisplacedButtons(p, *editor), 0, "after a drag");

        editor.reset();
        editor = open();
        expectEquals(countMisplacedButtons(p, *editor), 0, "after reopening the window");

        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        editor->movePedal(p.routingMap[2].load(), 3);
        p.setStateInformation(saved.getData(), (int)saved.getSize());
        editor->timerCallback();
        expectEquals(countMisplacedButtons(p, *editor), 0, "after the DAW restores a session");
    }

    void testDragging()
    {
        beginTest("Dragging previews the new order, and dropping applies it");
        Processor p;
        std::unique_ptr<MyAmpSimEditor> editor(static_cast<MyAmpSimEditor*>(p.createEditor()));
        auto button = [&](int pedal) {
            for (auto* child : editor->getChildren())
                if (auto* btn = dynamic_cast<DraggableRackButton*>(child))
                    if (btn->fixedPedalID == pedal) return btn;
            return static_cast<DraggableRackButton*>(nullptr);
        };
        const int slotWidth = editor->getWidth() / 10;

        // Pedal 1 to slot 4: pedals 2, 3 and 4 shift left to make room
        editor->dragPedal(*button(1), { 4 * slotWidth + 20, 20 });
        expectEquals(button(2)->currentSlotIndex, 1);
        expectEquals(button(4)->currentSlotIndex, 3);
        expectEquals(button(5)->currentSlotIndex, 5);
        expectEquals(p.routingMap[1].load(), 1, "the sound must not change before the drop");
        editor->timerCallback();
        expectEquals(button(2)->currentSlotIndex, 1, "the preview must survive a UI refresh");

        editor->dropPedal();
        for (int slot = 0; slot < 6; ++slot)
            expectEquals(p.routingMap[slot].load(), juce::Array<int>(0, 2, 3, 4, 1, 5)[slot]);
        expectEquals(countMisplacedButtons(p, *editor), 0);

        beginTest("Dropping a pedal away from the rack puts it back");
        editor->dragPedal(*button(0), { 5 * slotWidth + 20, 60 });
        editor->dragPedal(*button(0), { 400, 300 });
        editor->dropPedal();
        expectEquals(p.routingMap[0].load(), 0);
        expectEquals(countMisplacedButtons(p, *editor), 0);
    }

    void testState()
    {
        beginTest("A saved session comes back the same");
        Processor a, b;
        set(a, "drive", 72.0f);
        set(a, "input_mode", 1.0f);
        a.routingMap[0].store(7);
        a.routingMap[7].store(0);
        juce::MemoryBlock saved;
        a.getStateInformation(saved);
        b.setStateInformation(saved.getData(), (int)saved.getSize());
        expectWithinAbsoluteError(get(b, "drive"), 72.0f, 0.01f);
        expectEquals(b.routingMap[0].load(), 7);
        expectEquals(b.routingMap[7].load(), 0);
        expectEquals(b.apvts.getParameter("input_mode") != nullptr ? get(b, "input_mode") : -1.0f, 1.0f);

        beginTest("A session saved while recording does not reopen recording");
        set(a, "loop_state", 1.0f);
        saved.reset();
        a.getStateInformation(saved);
        b.setStateInformation(saved.getData(), (int)saved.getSize());
        expectEquals(get(b, "loop_state"), 0.0f);

        beginTest("Presets repair a broken pedal order and leave the input mode alone");
        juce::TemporaryFile preset(".xml");
        preset.getFile().replaceWithText("<Parameters><PARAM id=\"drive\" value=\"33\"/><ROUTING slot0=\"5\" slot1=\"5\" slot2=\"99\"/></Parameters>");
        b.loadPresetSilently(preset.getFile());
        expectWithinAbsoluteError(get(b, "drive"), 33.0f, 0.01f);
        expectEquals(b.routingMap[0].load(), 5);
        bool used[20] = { false };
        for (auto& slot : b.routingMap) {
            const int pedal = slot.load();
            expect(pedal >= 0 && pedal < 20 && !used[pedal]);
            if (pedal >= 0 && pedal < 20) used[pedal] = true;
        }
        expectEquals(b.apvts.getParameter("input_mode") != nullptr ? get(b, "input_mode") : -1.0f, 1.0f);

        beginTest("A file that is not a preset changes nothing");
        juce::TemporaryFile other(".xml");
        other.getFile().replaceWithText("<SomethingElse><ROUTING slot0=\"9\"/></SomethingElse>");
        b.loadPresetSilently(other.getFile());
        expectWithinAbsoluteError(get(b, "drive"), 33.0f, 0.01f);
        expectEquals(b.routingMap[0].load(), 5);
    }

    void testSavedSwitches()
    {
        beginTest("A saved preset lists every pedal switch, on or off");
        juce::TemporaryFile file(".xml");
        Processor p;
        p.savePreset(file.getFile());
        const auto xml = juce::parseXML(file.getFile());
        for (int i = 0; i < Processor::numSlots; ++i) {
            auto* param = xml->getChildByAttribute("id", "byp_" + juce::String(i));
            expect(param != nullptr && param->getDoubleAttribute("value") == 1.0);
        }
    }

    void testHostilePresets()
    {
        juce::TemporaryFile file(".xml");
        const auto load = [&](Processor& p, const juce::String& text) {
            file.getFile().replaceWithText(text);
            return p.loadPresetSilently(file.getFile());
            };

        beginTest("A preset with an impossible value cannot break the sound");
        Processor p;
        prepare(p);
        for (auto* value : { "nan", "inf", "-inf" }) {
            expect(load(p, "<Parameters><PARAM id=\"eq_low\" value=\"" + juce::String(value) + "\"/><PARAM id=\"drive\" value=\"33\"/>"
                "<PARAM id=\"byp_4\" value=\"0\"/></Parameters>"));
            expectWithinAbsoluteError(get(p, "eq_low"), 0.0f, 0.001f, value);
            expectWithinAbsoluteError(get(p, "drive"), 33.0f, 0.01f, "the rest of the preset still loads");
        }

        beginTest("A preset never opens a cabinet on another computer");
        for (auto* path : { "\\\\server\\share\\cab.wav", "//server/share/cab.wav", "\\/server/cab.wav", "\\??\\UNC\\server\\cab.wav" }) {
            expect(load(p, "<Parameters><CABINET file=\"" + juce::String(path) + "\"/></Parameters>"));
            const auto cabinet = p.getCabinetInfo();
            expect(cabinet.missing && !juce::File::isAbsolutePath(cabinet.name), cabinet.name);
            expect(cabinet.name.endsWith("cab.wav"));
        }

        beginTest("Presets with a DOCTYPE or an unreasonable size are refused");
        expect(!load(p, "<!DOCTYPE Parameters [<!ENTITY a \"33\">]><Parameters><PARAM id=\"drive\" value=\"&a;\"/></Parameters>"));
        expect(!load(p, "<Parameters>" + juce::String::repeatedString(" ", 1100000) + "</Parameters>"));
    }

    void testPresetSwitching()
    {
        beginTest("Switching presets keeps the master volume and the recorded loop");
        juce::TemporaryFile factoryStyle(".xml"), saved(".xml");
        factoryStyle.getFile().replaceWithText("<Parameters><PARAM id=\"drive\" value=\"33\"/><PARAM id=\"preset_level\" value=\"-12\"/></Parameters>");
        { Processor other; set(other, "master_vol", 0.2f); other.savePreset(saved.getFile()); }

        Processor p;
        prepare(p);
        turnOn(p, looper);
        set(p, "loop_level", 1.0f);
        set(p, "master_vol", 2.0f);
        juce::AudioBuffer<float> b(2, 128);
        Sine sine{ 48000.0, 196.0 };
        set(p, "loop_state", 1.0f);
        for (int i = 0; i < 100; ++i) { sine.fill(b); p.processBlock(b, noMidi); }
        set(p, "loop_state", 2.0f);
        const auto loopPeak = [&] {
            float peak = 0.0f;
            for (int i = 0; i < 50; ++i) { b.clear(); p.processBlock(b, noMidi); peak = juce::jmax(peak, b.getMagnitude(0, 128)); }
            return peak;
        };
        const float peakBefore = loopPeak();

        for (auto* file : { &factoryStyle, &saved }) {
            expect(p.loadPresetSilently(file->getFile()));
            expectWithinAbsoluteError(get(p, "master_vol"), 2.0f, 0.001f);
            const float peak = loopPeak();
            expectGreaterThan(peak, 0.5f, "the loop keeps playing");
            expectWithinAbsoluteError(peak, peakBefore, 0.05f, "at the same volume");
        }
        expectWithinAbsoluteError(get(p, "drive"), 50.0f, 0.01f, "the tone itself does change");

        beginTest("The preset level changes the guitar, wherever the looper is");
        for (bool looperFirst : { false, true }) {
            Processor q;
            prepare(q);
            if (looperFirst) { q.routingMap[0].store(looper); q.routingMap[looper].store(0); turnOn(q, booster); }
            Sine tone{ 48000.0, 196.0 };
            float peaks[2];
            for (int step : { 0, 1 }) {
                set(q, "preset_level", step == 0 ? 0.0f : 6.0206f);
                for (int i = 0; i < 100; ++i) { tone.fill(b); q.processBlock(b, noMidi); }
                peaks[step] = b.getMagnitude(0, 128);
            }
            expectWithinAbsoluteError(peaks[1] / peaks[0], 2.0f, 0.02f);
        }

        beginTest("A saved session still restores its own master volume");
        juce::MemoryBlock session;
        p.getStateInformation(session);
        Processor q;
        q.setStateInformation(session.getData(), (int)session.getSize());
        expectWithinAbsoluteError(get(q, "master_vol"), 2.0f, 0.001f);
    }

    static juce::MemoryBlock saveSession(Processor& p) { juce::MemoryBlock m; p.getStateInformation(m); return m; }
    static void restoreSession(Processor& p, const juce::MemoryBlock& m) { p.setStateInformation(m.getData(), (int)m.getSize()); }

    // Lets the background thread finish loading, then measures how much an impulse is spread out
    float measureCabinet(Processor& p)
    {
        turnOn(p, 7);
        prepare(p, 48000.0, 512);
        juce::AudioBuffer<float> b(2, 512);
        for (int i = 0; i < 60; ++i) { b.clear(); p.processBlock(b, noMidi); juce::Thread::sleep(2); }
        b.clear();
        b.setSample(0, 0, 0.5f);
        p.processBlock(b, noMidi);
        float total = 0.0f, peak = 0.0f;
        for (int i = 0; i < 512; ++i) { total += std::abs(b.getSample(0, i)); peak = juce::jmax(peak, std::abs(b.getSample(0, i))); }
        return total / peak;
    }

    void testCabinetAndMidiState()
    {
        using Source = Processor::CabinetSource;
        const juce::String factoryName = BinaryData::originalFilenames[1];

        beginTest("A session restores the factory cabinet and MIDI mappings");
        Processor a;
        a.loadBuiltInIR(1);
        a.bindCC(11, "drive");
        a.bindCC(74, "wah_rate");
        Processor b;
        b.bindCC(20, "eq_low");
        restoreSession(b, saveSession(a));
        expect(b.getCabinetInfo().source == Source::factory);
        expectEquals(b.getCabinetInfo().name, factoryName);
        expect(b.ccBindings[11].load() == b.apvts.getParameter("drive"));
        expect(b.ccBindings[74].load() == b.apvts.getParameter("wah_rate"));
        expect(b.ccBindings[20].load() == nullptr);
        expectGreaterThan(measureCabinet(b), 2.0f, "the cabinet is really loaded");

        beginTest("A session without a cabinet or mappings clears them");
        Processor empty;
        restoreSession(b, saveSession(empty));
        expect(b.getCabinetInfo().source == Source::none);
        expect(b.ccBindings[11].load() == nullptr);
        expectLessThan(measureCabinet(b), 1.1f, "the sound passes straight through");

        beginTest("A custom cabinet comes back, and a missing one is remembered");
        juce::TemporaryFile wav(".wav");
        int size = 0;
        auto* data = BinaryData::getNamedResource(BinaryData::namedResourceList[0], size);
        wav.getFile().replaceWithData(data, (size_t)size);
        a.loadCabinetIR(wav.getFile());
        const auto session = saveSession(a);
        restoreSession(b, session);
        expect(b.getCabinetInfo().source == Source::file && !b.getCabinetInfo().missing);
        expectGreaterThan(measureCabinet(b), 2.0f);

        wav.getFile().deleteFile();
        Processor c;
        restoreSession(c, session);
        expect(c.getCabinetInfo().missing);
        Processor d;
        restoreSession(d, saveSession(c));
        expectEquals(d.getCabinetInfo().name, wav.getFile().getFullPathName());

        beginTest("Presets: factory ones get a default cabinet, and mappings stay unless the preset has its own");
        juce::TemporaryFile factoryStyle(".xml"), withMap(".xml");
        factoryStyle.getFile().replaceWithText("<Parameters><PARAM id=\"drive\" value=\"33\"/></Parameters>");
        Processor e;
        e.bindCC(11, "drive");
        e.loadPresetSilently(factoryStyle.getFile());
        expect(e.getCabinetInfo().source == Source::factory);
        expect(e.ccBindings[11].load() != nullptr);

        e.loadBuiltInIR(1);
        e.loadPresetSilently(factoryStyle.getFile());
        expectEquals(e.getCabinetInfo().name, factoryName, "a cabinet you picked stays");

        Processor f;
        f.bindCC(30, "eq_mid");
        f.loadBuiltInIR(0);
        f.savePreset(withMap.getFile());
        e.loadPresetSilently(withMap.getFile());
        expect(e.ccBindings[11].load() == nullptr && e.ccBindings[30].load() != nullptr);
        expectEquals(e.getCabinetInfo().name, juce::String(BinaryData::originalFilenames[0]));
    }

    void testAmpVoices()
    {
        beginTest("Amp voices: silent at rest, no DC, more drive gives more distortion");
        for (int type : { 3, 4 }) {
            Processor p;
            turnOn(p, dist);
            set(p, "dist_type", (float)type);
            juce::AudioBuffer<float> b(2, 128);

            // How much of the output is harmonics, for a sine at a given drive
            const auto harmonics = [&](float drive) {
                set(p, "drive", drive);
                prepare(p);
                Sine sine{ 48000.0, 375.0 };
                double re = 0.0, im = 0.0, total = 0.0, sum = 0.0;
                for (int block = 0; block < 400; ++block) {
                    sine.fill(b);
                    b.applyGain(0.3f); // About as loud as a guitar
                    p.processBlock(b, noMidi);
                    if (block < 200) continue;
                    for (int i = 0; i < 128; ++i) {
                        const double angle = juce::MathConstants<double>::twoPi * i / 128.0, x = b.getSample(0, i);
                        re += x * std::cos(angle); im += x * std::sin(angle); total += x * x; sum += x;
                    }
                }
                const double n = 200.0 * 128.0;
                expectWithinAbsoluteError((float)(sum / n), 0.0f, 0.01f, "no DC");
                expectLessThan((float)b.getMagnitude(0, 128), 2.0f);
                return 1.0 - 2.0 * (re * re + im * im) / n / total;
            };
            const double low = harmonics(1.0f), high = harmonics(90.0f);
            expectGreaterThan(high, 0.1);
            expectGreaterThan(high, low * 4.0);

            for (int i = 0; i < 400; ++i) { b.clear(); p.processBlock(b, noMidi); }
            expectLessThan((float)b.getMagnitude(0, 128), 0.0001f, "silent at rest");
        }
    }

    void testPresetInstaller()
    {
        const juce::StringArray added { "AC-DC", "EVH - Spanish Fly", "Pink Floyd - Animals",
                                        "Steve Vai - Tender Surrender (Dist)", "Tone - Sitar Simulator",
                                        "Steve Vai - Bad Horsie", "Steve Vai - Tender Surrender (Clean)", "EVH - Cathedral",
                                        "Jason Becker - Perspective", "Tone - Pipe Organ" };
        const auto parent = juce::File::createTempFile("installer"); // The backups go beside the preset folder
        const auto folder = parent.getChildFile("Presets");
        folder.createDirectory();
        const auto preset = [&](const juce::String& name) { return folder.getChildFile(name + ".xml"); };
        const auto count = [&] { return folder.getNumberOfChildFiles(juce::File::findFiles, "*.xml"); };

        beginTest("Preset installer: a new folder gets every preset, once");
        PresetFactory::installDefaultPresets(folder);
        const int total = count();
        for (auto& name : added) expect(preset(name).existsAsFile(), name);
        preset("Bon Jovi").deleteFile();
        PresetFactory::installDefaultPresets(folder);
        expectEquals(count(), total - 1, "a deleted preset stays deleted");

        beginTest("Preset installer: an update adds the new presets and leaves yours alone");
        folder.getChildFile("factory-version.txt").deleteFile(); // As left by the first release
        for (auto& name : added) preset(name).deleteFile();
        preset("Aerosmith").replaceWithText("edited");
        preset("EVH - Spanish Fly").replaceWithText("mine");
        PresetFactory::installDefaultPresets(folder);
        expectEquals(count(), total - 1);
        for (auto& name : added) expect(preset(name).existsAsFile(), name);
        expect(!preset("Bon Jovi").existsAsFile());
        expectEquals(preset("Aerosmith").loadFileAsString(), juce::String("edited"));
        expectEquals(preset("EVH - Spanish Fly").loadFileAsString(), juce::String("mine"));

        beginTest("Preset installer: an update refreshes the untouched presets, with a backup");
        {
            const auto original = "<Parameters><PARAM id=\"drive\" value=\"60\"/></Parameters>";
            const auto saved = "<Parameters><PARAM id=\"drive\" value=\"61\"/><PARAM id=\"master_vol\" value=\"1\"/></Parameters>";
            preset("Led Zeppelin").replaceWithText(original);
            preset("Dimebag Darrell").replaceWithText(saved);
            folder.getChildFile("factory-version.txt").replaceWithText("3");
            PresetFactory::installDefaultPresets(folder);
            const auto backups = folder.getSiblingFile("Previous Factory Presets");
            expect(preset("Led Zeppelin").loadFileAsString().contains("preset_level"));
            expectEquals(backups.getChildFile("Led Zeppelin.xml").loadFileAsString(), juce::String(original));
            expectEquals(preset("Dimebag Darrell").loadFileAsString(), juce::String(saved));
            expectEquals(backups.getNumberOfChildFiles(juce::File::findFiles, "*.xml"), 1, "only what changed is backed up");

            // An update that stopped halfway runs again, and must not back up the new presets over the old ones
            folder.getChildFile("factory-version.txt").replaceWithText("3");
            PresetFactory::installDefaultPresets(folder);
            expectEquals(backups.getChildFile("Led Zeppelin.xml").loadFileAsString(), juce::String(original));
        }

        beginTest("Preset installer: Pipe Organ plays the synth first");
        {
            Processor p;
            p.loadPresetSilently(preset("Tone - Pipe Organ"));
            expectEquals(p.routingMap[0].load(), (int) synth);
            expectEquals(p.routingMap[3].load(), (int) reverb);
        }

        beginTest("Factory presets: every setting exists and is in range, and the levels are close");
        folder.deleteRecursively();
        folder.createDirectory();
        PresetFactory::installDefaultPresets(folder);
        for (const auto& file : folder.findChildFiles(juce::File::findFiles, false, "*.xml"))
        {
            const auto name = file.getFileNameWithoutExtension();
            Processor p;
            const auto xml = juce::parseXML(preset(name));
            expect(xml != nullptr, name);
            if (xml == nullptr) continue;
            for (auto* e : xml->getChildWithTagNameIterator("PARAM"))
            {
                const auto id = e->getStringAttribute("id");
                const auto value = (float) e->getDoubleAttribute("value");
                auto* param = p.apvts.getParameter(id);
                expect(param != nullptr, name + ": " + id);
                if (param != nullptr) expectWithinAbsoluteError(param->convertFrom0to1(param->convertTo0to1(value)), value, 0.01f, name + ": " + id);
            }

            expect(p.loadPresetSilently(preset(name)), name);
            p.setRateAndBufferSizeDetails(48000.0, 512);
            p.prepareToPlay(48000.0, 512);
            juce::AudioBuffer<float> buffer(2, 512);
            juce::MidiBuffer midi;
            double sum = 0.0;
            for (int block = 0; block < 200; ++block)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const double t = (block * 512 + i) / 48000.0;
                    const float s = 0.15f * (float) (std::sin(juce::MathConstants<double>::twoPi * 220.0 * t) + 0.5 * std::sin(juce::MathConstants<double>::twoPi * 440.0 * t));
                    buffer.setSample(0, i, s);
                    buffer.setSample(1, i, s);
                }
                p.processBlock(buffer, midi);
                if (block < 100) juce::Thread::sleep(1); // The cabinet loads on another thread
                else sum += std::pow(buffer.getRMSLevel(0, 0, 512), 2.0);
            }
            const auto level = juce::Decibels::gainToDecibels(std::sqrt(sum / 100.0));
            expect(level > -30.0 && level < 0.0, name + ": " + juce::String(level, 1) + " dB");
        }
        parent.deleteRecursively();
    }

    void testPresetDrawer()
    {
        beginTest("The preset drawer lists the presets in alphabetical order");
        const auto folder = juce::File::createTempFile("drawer");
        folder.createDirectory();
        for (auto* name : { "Metallica", "aerosmith", "Tone 10", "Bon Jovi", "Tone 2", "AC-DC" })
            folder.getChildFile(juce::String(name) + ".xml").create();

        juce::StringArray listed;
        PresetDrawer drawer(folder, [&](const juce::File& file) { listed.add(file.getFileNameWithoutExtension()); });
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent click(juce::Desktop::getInstance().getMainMouseSource(), {}, juce::ModifierKeys(),
            1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &drawer, &drawer, now, {}, now, 2, false);
        for (int row = 0; row < drawer.getNumRows(); ++row) drawer.listBoxItemDoubleClicked(row, click);
        expectEquals(listed.joinIntoString(", "), juce::String("AC-DC, aerosmith, Bon Jovi, Metallica, Tone 2, Tone 10"));
        folder.deleteRecursively();
    }

    // Plays a sine and returns the largest jump in slope: a click shows up as a high number
    static float roughness(Processor& p, double hz, const juce::String& knob, float from, float to)
    {
        set(p, knob, from);
        prepare(p, 48000.0, 128);
        juce::AudioBuffer<float> b(2, 128);
        juce::MidiBuffer midi;
        Sine sine{ 48000.0, hz };
        float worst = 0.0f, last = 0.0f, last2 = 0.0f;
        for (int block = 0; block < 60; ++block) {
            if (block == 30) set(p, knob, to);
            sine.fill(b);
            p.processBlock(b, midi);
            for (int i = 0; i < 128; ++i) {
                const float s = b.getSample(0, i);
                if (block >= 20) worst = juce::jmax(worst, std::abs(s - 2.0f * last + last2));
                last2 = last;
                last = s;
            }
        }
        return worst;
    }

    void testKnobSmoothing()
    {
        beginTest("Turning a knob fast does not click");
        struct Case { int pedal; const char* knob; float from, to; };
        for (auto c : { Case{ -1, "master_vol", 0.0f, 1.0f }, Case{ booster, "bst_gain", 0.0f, 12.0f }, Case{ dist, "drive", 1.0f, 3.0f } }) {
            Processor moving, still;
            if (c.pedal >= 0) { turnOn(moving, c.pedal); turnOn(still, c.pedal); }
            const float clean = roughness(still, 100.0, c.knob, c.to, c.to);
            expectLessThan(roughness(moving, 100.0, c.knob, c.from, c.to), clean * 1.5f + 0.001f, c.knob);
        }
    }

    void testDelayQuality()
    {
        beginTest("Delay: a moving delay time stays smooth and keeps the treble");
        DelayLine line;
        line.prepare(48000.0, 1.0);
        float worst = 0.0f, last = 0.0f, last2 = 0.0f;
        for (int i = 0; i < 48000; ++i) {
            const float out = line.process(std::sin(0.0131f * (float)(i % 480000)), 0.0f, 0.3f + 0.0000005f * (float)i);
            if (i > 20000) worst = juce::jmax(worst, std::abs(out - 2.0f * last + last2));
            last2 = last;
            last = out;
        }
        expectLessThan(worst, 0.001f); // Whole-sample steps gave about 0.013

        line.prepare(48000.0, 1.0);
        float peak = 0.0f;
        for (int i = 0; i < 48000; ++i) {
            const float out = line.process(std::sin(juce::MathConstants<float>::twoPi * 0.125f * (float)(i % 8)), 0.0f, 0.30001f);
            if (i > 30000) peak = juce::jmax(peak, std::abs(out));
        }
        expectGreaterThan(peak, 0.9f); // 6 kHz, halfway between two samples
    }

    void testChorusMix()
    {
        beginTest("Chorus at mix 0 leaves the guitar untouched");
        Processor p, bypassed;
        set(p, "cho_mix", 0.0f);
        prepare(p);
        prepare(bypassed);
        turnOn(p, chorus);
        juce::AudioBuffer<float> wet(2, 128), dry(2, 128);
        Sine a{ 48000.0, 8000.0 }, c{ 48000.0, 8000.0 };
        for (int block = 0; block < 20; ++block) {
            a.fill(wet);
            c.fill(dry);
            p.processBlock(wet, noMidi);
            bypassed.processBlock(dry, noMidi);
            for (int i = 0; i < 128; ++i) expectWithinAbsoluteError(wet.getSample(0, i), dry.getSample(0, i), 0.0001f);
        }
    }

    // Level of a high tone through the wah while the guitar is loud or soft
    float wahLevel(float mode, float loudness)
    {
        Processor p;
        prepare(p, 48000.0, 512);
        turnOn(p, wah);
        set(p, "wah_mode", mode);
        set(p, "wah_depth", 1.0f);
        juce::AudioBuffer<float> b(2, 512);
        Sine sine{ 48000.0, 2000.0 };
        float peak = 0.0f;
        for (int block = 0; block < 100; ++block) {
            sine.fill(b);
            b.applyGain(loudness);
            p.processBlock(b, noMidi);
            if (block > 40) peak = juce::jmax(peak, b.getMagnitude(0, 512));
        }
        return peak / loudness;
    }

    void testAutoWah()
    {
        beginTest("Auto-Wah: envelope mode opens with harder picking, LFO mode ignores it");
        expectGreaterThan(wahLevel(1.0f, 1.0f), 5.0f * wahLevel(1.0f, 0.01f));
        expectWithinAbsoluteError(wahLevel(0.0f, 1.0f), wahLevel(0.0f, 0.01f), 0.05f);
    }

    void testSynthQuality()
    {
        beginTest("Synth: far fewer harsh tones on high notes, and Tone darkens the sound");
        for (int type : { 1, 2 }) {
            // 48000 / 20.5: every true harmonic lands on a multiple of hz, everything else is aliasing
            const double hz = 48000.0 / 20.5;
            SimpleOscillator osc;
            std::vector<float> x;
            for (int i = 0; i < 4100; ++i) x.push_back(osc.process(48000.0f, (float)hz, type));
            double total = 0.0, harmonics = 0.0;
            for (float v : x) total += v * v;
            double mean = 0.0;
            for (float v : x) mean += v;
            total -= mean * mean / (double)x.size();
            for (int h = 1; h * hz < 24000.0; ++h) {
                double s = 0.0, c = 0.0;
                for (size_t i = 0; i < x.size(); ++i) { const double w = juce::MathConstants<double>::twoPi * h * hz / 48000.0 * (double)i; s += x[i] * std::sin(w); c += x[i] * std::cos(w); }
                harmonics += 2.0 * (s * s + c * c) / (double)x.size();
            }
            const double aliasDb = 10.0 * std::log10((total - harmonics) / total);
            expectLessThan(aliasDb, -25.0, "waveform " + juce::String(type) + ": " + juce::String(aliasDb, 1) + " dB");
        }

        float levels[2];
        for (int bright : { 0, 1 }) {
            Processor p;
            prepare(p, 48000.0, 512);
            turnOn(p, synth);
            set(p, "syn_mix", 1.0f);
            set(p, "syn_tone", (float)bright);
            juce::MidiBuffer note;
            note.addEvent(juce::MidiMessage::noteOn(1, 81, (juce::uint8)100), 0);
            juce::AudioBuffer<float> b(2, 512);
            Sine sine{ 48000.0, 196.0 };
            for (int block = 0; block < 40; ++block) { sine.fill(b); p.processBlock(b, block == 0 ? note : noMidi); }
            levels[bright] = b.getRMSLevel(0, 0, 512);
        }
        expectGreaterThan(levels[1], 4.0f * levels[0]);
    }

    // The way a knob on the screen changes a value
    static void turnKnob(Processor& p, const juce::String& id, float value)
    {
        auto* param = p.apvts.getParameter(id);
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(value));
        param->endChangeGesture();
    }

    static juce::String currentOrder(Processor& p)
    {
        juce::StringArray order;
        for (auto& slot : p.routingMap) order.add(juce::String(slot.load()));
        return order.joinIntoString(" ");
    }

    void testUndo()
    {
        beginTest("Undo and redo: knobs, one step for each knob you turn");
        Processor p;
        auto& history = p.undoHistory;
        expect(!history.undo() && !history.redo(), "nothing to undo at the start");
        turnKnob(p, "drive", 60.0f);
        turnKnob(p, "drive", 61.0f); // Two clicks of the mouse wheel
        turnKnob(p, "eq_low", 5.0f);
        expectEquals(history.getUndoName(), juce::String("Low (dB)"));
        expect(history.undo());
        expectWithinAbsoluteError(get(p, "eq_low"), 0.0f, 0.01f);
        expectWithinAbsoluteError(get(p, "drive"), 61.0f, 0.01f);
        expect(history.undo());
        expectWithinAbsoluteError(get(p, "drive"), 50.0f, 0.01f);
        expect(!history.undo());
        expect(history.redo() && history.redo() && !history.redo());
        expectWithinAbsoluteError(get(p, "eq_low"), 5.0f, 0.01f);
        expectWithinAbsoluteError(get(p, "drive"), 61.0f, 0.01f);

        beginTest("Undo: a new change replaces what could be redone");
        history.undo();
        turnKnob(p, "eq_mid", 3.0f);
        expect(history.getRedoName().isEmpty());

        beginTest("Undo ignores MIDI and automation, and leaves their knobs alone");
        const auto name = history.getUndoName();
        set(p, "delay_mix", 0.7f);
        expectEquals(history.getUndoName(), name);
        history.undo();
        expectWithinAbsoluteError(get(p, "delay_mix"), 0.7f, 0.01f);

        beginTest("Undo and redo: pedal order");
        std::unique_ptr<MyAmpSimEditor> editor(static_cast<MyAmpSimEditor*>(p.createEditor()));
        const auto oldOrder = currentOrder(p);
        editor->movePedal(3, 9);
        const auto newOrder = currentOrder(p);
        expect(oldOrder != newOrder);
        expect(editor->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)));
        expectEquals(currentOrder(p), oldOrder);
        expectEquals(countMisplacedButtons(p, *editor), 0);
        expect(editor->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)));
        expectEquals(currentOrder(p), newOrder);

        beginTest("Undo and redo: a preset, with its pedal order, cabinet and mappings");
        juce::TemporaryFile preset(".xml");
        {
            Processor other;
            set(other, "drive", 12.0f);
            other.routingMap[0].store(19);
            other.routingMap[19].store(0);
            other.loadBuiltInIR(0);
            other.bindCC(20, "drive");
            other.savePreset(preset.getFile());
        }
        set(p, "drive", 77.0f);
        p.bindCC(11, "eq_low");
        editor->loadPreset(preset.getFile());
        expectWithinAbsoluteError(get(p, "drive"), 12.0f, 0.01f);
        editor->undo();
        expectWithinAbsoluteError(get(p, "drive"), 77.0f, 0.01f);
        expectEquals(currentOrder(p), newOrder);
        expect(p.getCabinetInfo().source == Processor::CabinetSource::none);
        expect(p.ccBindings[11].load() != nullptr && p.ccBindings[20].load() == nullptr);
        editor->redo();
        expectWithinAbsoluteError(get(p, "drive"), 12.0f, 0.01f);
        expectEquals(p.routingMap[0].load(), 19);
        expect(p.getCabinetInfo().source == Processor::CabinetSource::factory);

        beginTest("Undoing a reset never starts the looper");
        set(p, "loop_state", 1.0f);
        history.perform("Reset", [&] { set(p, "loop_state", 0.0f); set(p, "drive", 50.0f); });
        history.undo();
        expectWithinAbsoluteError(get(p, "drive"), 12.0f, 0.01f);
        expectEquals(get(p, "loop_state"), 0.0f);

        beginTest("Undo survives closing the window, and starts over with a new session");
        editor.reset();
        expect(history.getUndoName().isNotEmpty());
        juce::MemoryBlock session;
        p.getStateInformation(session);
        p.setStateInformation(session.getData(), (int)session.getSize());
        expect(history.getUndoName().isEmpty() && history.getRedoName().isEmpty());

        beginTest("Undo keeps the last 100 steps");
        for (int i = 0; i < 130; ++i) turnKnob(p, i % 2 == 0 ? "drive" : "eq_low", 1.0f + (float)(i % 10));
        int steps = 0;
        while (history.undo()) ++steps;
        expectEquals(steps, UndoHistory::maxSteps);
    }

    void testRightClickBypass()
    {
        beginTest("Right-clicking a rack button switches the pedal, and nothing else");
        Processor p;
        std::unique_ptr<MyAmpSimEditor> editor(static_cast<MyAmpSimEditor*>(p.createEditor()));
        DraggableRackButton* button = nullptr;
        for (auto* child : editor->getChildren())
            if (auto* btn = dynamic_cast<DraggableRackButton*>(child))
                if (btn->fixedPedalID == dist) button = btn;

        const auto event = [&](int modifiers) {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, juce::ModifierKeys(modifiers),
                1.0f, 0.0f, 0.0f, 0.0f, 0.0f, button, button, now, { 10.0f, 10.0f }, now, 1, false);
        };
        int clicks = 0;
        button->onClick = [&] { ++clicks; };
        const auto rightClick = [&] { button->mouseDown(event(juce::ModifierKeys::rightButtonModifier)); button->mouseUp(event(juce::ModifierKeys::rightButtonModifier)); };

        expectEquals(get(p, "byp_3"), 1.0f);
        rightClick();
        expectEquals(get(p, "byp_3"), 0.0f);
        rightClick();
        expectEquals(get(p, "byp_3"), 1.0f);
        expectEquals(clicks, 0);
        button->mouseDoubleClick(event(juce::ModifierKeys::leftButtonModifier));
        expectEquals(get(p, "byp_3"), 0.0f);
        editor->undo();
        expectEquals(get(p, "byp_3"), 1.0f);
    }

    void testParameterNames()
    {
        beginTest("Every knob and switch has its own name in the DAW");
        Processor p;
        juce::StringArray names;
        for (auto* param : p.getParameters()) {
            expect(!names.contains(param->getName(100)), param->getName(100));
            names.add(param->getName(100));
        }
    }

    // A processor with its own folders, so the tests never touch your presets or paired devices
    struct RemoteRig
    {
        juce::TemporaryFile folder;
        Processor p;

        RemoteRig()
        {
            folder.getFile().createDirectory();
            p.presetDirectory = folder.getFile().getChildFile("Presets");
            p.presetDirectory.createDirectory();
        }
        ~RemoteRig() { folder.getFile().deleteRecursively(); }

        void say(int client, const juce::String& text) { p.remoteControl.handleMessage(client, text); }
        void pair(int client, const juce::String& name) { say(client, "pair\n" + p.remoteControl.getCode() + "\n" + name); }
    };

    void testRemotePairing()
    {
        beginTest("The phone remote is off at first, and only listens to paired devices");
        RemoteRig rig;
        auto& remote = rig.p.remoteControl;
        expect(!remote.isOn());
        if (!remote.setOn(true)) { logMessage("Skipped: no free network port"); return; }

        const float drive = get(rig.p, "drive");
        rig.say(1, "choose\ndrive\n1");
        rig.say(1, "hello\nmade-up-token");
        rig.say(1, "choose\ndrive\n1");
        expectEquals(get(rig.p, "drive"), drive);
        expect(remote.getConnectedDevices().isEmpty());

        const auto code = remote.getCode();
        expectEquals(code.length(), 6);
        rig.pair(1, "Tablet");
        expectEquals(remote.getConnectedDevices().joinIntoString(","), juce::String("Tablet"));
        expect(remote.getCode() != code, "Each code works once");
        rig.say(1, "choose\ndrive\n1");
        expectEquals(get(rig.p, "drive"), 100.0f);

        for (int i = 0; i < 5; ++i) rig.say(2, "pair\nwrong\nPhone");
        rig.pair(2, "Phone");
        expectEquals(remote.getConnectedDevices().size(), 1, "Guessing locks pairing for a while, even for the right code");

        remote.forgetDevices();
        rig.say(1, "choose\ndrive\n0");
        expectEquals(get(rig.p, "drive"), 100.0f);
        remote.setOn(false);
        expect(!remote.isOn());
    }

    void testRemoteCommands()
    {
        beginTest("The phone remote changes things like the window does, with undo");
        RemoteRig rig;
        auto& p = rig.p;
        auto& history = p.undoHistory;
        if (!p.remoteControl.setOn(true)) { logMessage("Skipped: no free network port"); return; }
        rig.pair(1, "Phone");
        rig.pair(2, "Tablet");

        set(p, "drive", 20.0f);
        for (auto* text : { "begin\ndrive", "set\ndrive\n0.5", "set\ndrive\n0.75" }) rig.say(1, text);
        rig.say(2, "begin\ndrive"); // Someone else is turning it already
        rig.say(2, "set\ndrive\n0");
        rig.say(2, "end\ndrive");
        rig.say(1, "set\ndrive\n1");
        rig.say(1, "end\ndrive");
        expectEquals(get(p, "drive"), 100.0f);
        expect(history.undo());
        expectWithinAbsoluteError(get(p, "drive"), 20.0f, 0.01f);

        rig.say(1, "move\n0\n5");
        expectEquals(p.routingMap[5].load(), 0);
        rig.say(1, "undo");
        expectEquals(p.routingMap[0].load(), 0);

        rig.say(1, "choose\nbyp_3\n0");
        rig.say(1, "save\n../..\\My: Tone\n0");
        const auto files = p.presetDirectory.findChildFiles(juce::File::findFiles, false, "*.xml");
        expectEquals(files.size(), 1, "Stays inside the preset folder");
        rig.say(1, "reset");
        expectEquals(get(p, "byp_3"), 1.0f);
        rig.say(1, "preset\n" + files[0].getFileNameWithoutExtension());
        expectEquals(get(p, "byp_3"), 0.0f);
        expectEquals(p.currentPreset, files[0].getFileNameWithoutExtension());
        rig.say(1, "undo");
        expectEquals(get(p, "byp_3"), 1.0f);

        const auto cabinet = p.getCabinetInfo().name;
        for (auto* text : { "", "set", "set\ndrive", "choose\ndrive\nnan", "choose\ndrive\ninf", "choose\nnothing\n1", "move\n99\n0", "move\n0\n-1",
                            "preset\n../../secret", "cabinet\n/etc/passwd", "save\n...\n1", "nonsense\n\n\n" }) rig.say(1, text);
        const float drive = get(p, "drive");
        expect(std::isfinite(drive) && drive >= 1.0f && drive <= 100.0f);
        expectEquals(p.getCabinetInfo().name, cabinet);
        expectEquals(p.presetDirectory.getNumberOfChildFiles(juce::File::findFiles), 1);
    }

    void testRemoteServer()
    {
        beginTest("The remote server answers phones and refuses other websites");
        expectEquals(RemoteServer::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="), juce::String("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")); // From RFC 6455

        RemoteServer server;
        juce::WaitableEvent received, left;
        juce::String message;
        server.onMessage = [&](int, const juce::String& text) { message = text; received.signal(); };
        server.onDisconnect = [&](int) { left.signal(); };
        if (!server.start()) { logMessage("Skipped: no free network port"); return; }

        const auto ask = [&](juce::StreamingSocket& socket, const juce::String& request) {
            juce::String reply;
            if (!socket.connect("127.0.0.1", server.getPort(), 2000)) return reply;
            socket.write(request.toRawUTF8(), (int)request.getNumBytesAsUTF8());
            char buffer[64];
            if (socket.waitUntilReady(true, 2000) == 1) reply = juce::String::fromUTF8(buffer, juce::jmax(0, socket.read(buffer, 12, true)));
            return reply;
        };
        const juce::String host = "Host: 127.0.0.1:" + juce::String(server.getPort()) + "\r\n";
        const juce::String upgrade = "Upgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";
        juce::StreamingSocket page, elsewhere, otherSite, missing, phone;
        expectEquals(ask(page, "GET / HTTP/1.1\r\n" + host + "\r\n"), juce::String("HTTP/1.1 200"));
        expectEquals(ask(missing, "GET /../secret HTTP/1.1\r\n" + host + "\r\n"), juce::String("HTTP/1.1 404"));
        expectEquals(ask(elsewhere, "GET / HTTP/1.1\r\nHost: example.com\r\n\r\n"), juce::String("HTTP/1.1 403"));
        expectEquals(ask(otherSite, "GET /ws HTTP/1.1\r\n" + host + upgrade + "Origin: http://example.com\r\n\r\n"), juce::String("HTTP/1.1 403"));
        expectEquals(ask(phone, "GET /ws HTTP/1.1\r\n" + host + upgrade + "\r\n"), juce::String("HTTP/1.1 101"));

        const unsigned char ping[] = { 0x81, 0x84, 1, 2, 3, 4, 'p' ^ 1, 'i' ^ 2, 'n' ^ 3, 'g' ^ 4 };
        phone.write(ping, (int)sizeof(ping));
        expect(received.wait(2000));
        expectEquals(message, juce::String("ping"));

        const unsigned char tooLong[] = { 0x81, 0xff, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 1, 2, 3, 4 };
        phone.write(tooLong, (int)sizeof(tooLong));
        expect(left.wait(2000), "A message with an impossible length ends the connection");
        server.stop();
    }
};

static MyAmpSimTests myAmpSimTests;

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    struct ConsoleRunner : juce::UnitTestRunner
    {
        void logMessage(const juce::String& message) override { std::cout << message << std::endl; }
    } runner;

    runner.setAssertOnFailure(false);
    runner.runAllTests();

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i) failures += runner.getResult(i)->failures;
    std::cout << (failures == 0 ? "All tests passed" : juce::String(failures) + " checks failed") << std::endl;
    return failures == 0 ? 0 : 1;
}
