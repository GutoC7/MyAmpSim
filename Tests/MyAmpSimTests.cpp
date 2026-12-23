// Headless tests for the audio engine, saved state and rack buttons.
// They run the real processor with synthetic signals, so no DAW or audio device is needed.
#include <atomic>
#include <cstdlib>
#include <new>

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

class MyAmpSimTests : public juce::UnitTest
{
public:
    MyAmpSimTests() : juce::UnitTest("MyAmpSim") {}

    void runTest() override
    {
        testAllocations();
        testInputModes();
        testBitcrusher();
        testAcousticSim();
        testGuitarSynth();
        testLooper();
        testLatency();
        testPitchTracker();
        testMidiCC();
        testRackSync();
        testState();
    }

private:
    using Processor = MyAmpSimAudioProcessor;
    enum Pedal { eq = 4, dist = 3, acoustic = 15, synth = 16, looper = 17, crusher = 18, chorus = 12, reverb = 14 };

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
        beginTest("The tuner finds low notes at every sample rate");
        for (double sampleRate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 }) {
            for (double hz : { 82.41, 110.0, 146.83, 196.0 }) {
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
                expectLessThan(std::abs(1200.0 * std::log2(p.currentPitchHz.load() / hz)), 25.0,
                    juce::String(hz) + " Hz at " + juce::String(sampleRate));
            }
        }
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
        editor->swapRouting(0, 5);
        expectEquals(countMisplacedButtons(p, *editor), 0, "after a drag");

        editor.reset();
        editor = open();
        expectEquals(countMisplacedButtons(p, *editor), 0, "after reopening the window");

        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        editor->swapRouting(2, 3);
        p.setStateInformation(saved.getData(), (int)saved.getSize());
        editor->timerCallback();
        expectEquals(countMisplacedButtons(p, *editor), 0, "after the DAW restores a session");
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
