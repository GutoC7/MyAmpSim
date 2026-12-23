#pragma once
#include <JuceHeader.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "AmpMath.h"
#include "Effects.h"
#include "PresetFactory.h"

// --- THE PROCESSOR (Audio Engine) ---
class MyAmpSimAudioProcessor : public juce::AudioProcessor
{
public:
    PitchTracker tuner;
    std::atomic<float> currentPitchHz{ 0.0f }; // So the GUI can read it
    std::atomic<float> midiPitchHz{ 0.0f };   // Tracks the MIDI keyboard
    std::atomic<float> outputPeak{ 0.0f }; // Tracks the master output volume
    std::atomic<float> inputPeak{ 0.0f }; // Tracks the raw guitar level, before any pedal

    // --- MIDI LEARN SYSTEM ---
    // In learn mode, clicking a knob makes it wait for the next controller you move.
    // Moving the controller first and then clicking the knob works too.
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> ccBindings{}; // Fast lookup array, shared by the UI and audio threads
    std::atomic<bool> isMidiLearnActive{ false }; // Flag controlled by the UI
    std::atomic<juce::RangedAudioParameter*> learnTarget{ nullptr }; // The knob waiting for a controller
    std::atomic<int> lastMovedCC{ -1 }; // Moved in learn mode, but not mapped yet
    std::atomic<int> lastLearnedCC{ -1 }; // Ignored above, so a pedal still settling is not mapped twice

    void setMidiLearnActive(bool active)
    {
        learnTarget.store(nullptr);
        lastMovedCC.store(-1);
        lastLearnedCC.store(-1);
        isMidiLearnActive.store(active);
    }

    // Called when a knob is clicked in learn mode
    void learnParameter(const juce::String& paramID)
    {
        auto* param = apvts.getParameter(paramID);
        const int cc = lastMovedCC.exchange(-1);
        if (cc >= 0) assignCC(cc, param);
        else learnTarget.store(param);
    }

    // Safely binds a physical CC number to an APVTS parameter ID
    void bindCC(int ccNumber, const juce::String& paramID) { assignCC(ccNumber, apvts.getParameter(paramID)); }

    void unbindParameter(const juce::String& paramID)
    {
        auto* param = apvts.getParameter(paramID);
        for (auto& binding : ccBindings)
            if (binding.load() == param) binding.store(nullptr);
    }

    void unbindAll()
    {
        for (auto& binding : ccBindings) binding.store(nullptr);
    }

    // -1 when the parameter has no controller
    int findCC(const juce::RangedAudioParameter* param) const
    {
        for (size_t cc = 0; cc < ccBindings.size(); ++cc)
            if (ccBindings[cc].load() == param) return (int)cc;
        return -1;
    }

    // --- FFT VISUALIZER TUNNEL ---
    enum { fftOrder = 10, fftSize = 1 << fftOrder };

    juce::dsp::FFT forwardFFT{ fftOrder };
    juce::dsp::WindowingFunction<float> window{ fftSize, juce::dsp::WindowingFunction<float>::hann };

    float fifo[fftSize];
    std::atomic<int> fifoIndex{ 0 };
    std::atomic<bool> nextFFTBlockReady{ false }; // Hands fftData and waveData back and forth between the threads

    float fftData[fftSize * 2]; // 2x size because FFT calculates complex numbers
    float waveData[fftSize]; // copy for the oscilloscope

    // The Audio Thread calls this thousands of times a second
    void pushNextSampleIntoFifo(float sample)
    {
        // When the tunnel is full...
        if (fifoIndex == fftSize) {
            // ...and the UI has finished drawing the last frame...
            if (!nextFFTBlockReady.load(std::memory_order_acquire)) {
                // ...push the new block of audio into the public array for the UI to read
                std::fill(fftData, fftData + (fftSize * 2), 0.0f);
                std::copy(fifo, fifo + fftSize, fftData);
                std::copy(fifo, fifo + fftSize, waveData);
                nextFFTBlockReady.store(true, std::memory_order_release);
            }
            fifoIndex = 0;
        }
        fifo[fifoIndex++] = sample;
    }

    // --- CABINET ---
    enum class CabinetSource { none, factory, file };

    // Loads the user's own .wav. If the file is gone, its path is still remembered so nothing is lost on the next save.
    void loadCabinetIR(const juce::File& file)
    {
        const bool found = file.existsAsFile();
        if (found) getCabinet().loadImpulseResponse(file);
        else getCabinet().clearImpulseResponse();
        rememberCabinet(CabinetSource::file, file.getFullPathName(), !found);
    }

    // Loads a built-in factory IR from RAM using its dynamic index
    void loadBuiltInIR(int index)
    {
        if (index < 0 || index >= BinaryData::namedResourceListSize) return;

        int dataSizeInBytes = 0;
        const char* resourceData = BinaryData::getNamedResource(BinaryData::namedResourceList[index], dataSizeInBytes);
        if (resourceData == nullptr) return;

        getCabinet().loadImpulseResponseFromMemory(resourceData, static_cast<size_t>(dataSizeInBytes));
        rememberCabinet(CabinetSource::factory, BinaryData::originalFilenames[index], false);
    }

    void clearCabinet()
    {
        getCabinet().clearImpulseResponse();
        rememberCabinet(CabinetSource::none, {}, false);
    }

    struct CabinetInfo
    {
        CabinetSource source = CabinetSource::none;
        juce::String name; // Factory file name, or the full path of a custom file
        bool missing = false;
    };

    CabinetInfo getCabinetInfo() const
    {
        const juce::ScopedLock lock(cabinetLock);
        return cabinetInfo;
    }

    std::atomic<int> cabinetVersion{ 0 }; // Goes up on every change, so the UI knows when to refresh

    static int findFactoryCabinet(const juce::String& fileName)
    {
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            if (fileName == BinaryData::originalFilenames[i]) return i;
        return -1;
    }

    // THE CENTRAL DATABASE
    juce::AudioProcessorValueTreeState apvts;
    juce::File presetDirectory;

    // THE PEDALBOARD
    std::vector<std::unique_ptr<AudioEffect>> pedalboard;

    static constexpr int numSlots = 20;
    static constexpr int cabPedalIndex = 7, looperPedalIndex = 17;
    static constexpr int eqPedalIndex = 4; // Position of the EQ in the pedalboard, where the visualizer listens
    std::atomic<int> routingMap[numSlots];

    MyAmpSimAudioProcessor()
        : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
            .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
        // Initialize the APVTS with our parameter layout
        apvts(*this, nullptr, "Parameters", createParameterLayout())
    {
        // Create a dedicated folder in the user's AppData/Application Support directory
        presetDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("MyAmpSim").getChildFile("Presets");

        if (!presetDirectory.exists()) {
            presetDirectory.createDirectory();
        }

		PresetFactory::installDefaultPresets(presetDirectory); // run the first-time setup to populate the folder with some presets

        // 0-7: Dynamics, Pitch, and Drive (Top Row)
        pedalboard.push_back(std::make_unique<NoiseGatePedal>(apvts.getRawParameterValue("ng_thresh"), apvts.getRawParameterValue("ng_ratio"), apvts.getRawParameterValue("ng_att"), apvts.getRawParameterValue("ng_rel")));
        pedalboard.push_back(std::make_unique<CompressorPedal>(apvts.getRawParameterValue("cmp_thresh"), apvts.getRawParameterValue("cmp_ratio"), apvts.getRawParameterValue("cmp_att"), apvts.getRawParameterValue("cmp_rel")));
        pedalboard.push_back(std::make_unique<BoosterPedal>(apvts.getRawParameterValue("bst_gain")));
        pedalboard.push_back(std::make_unique<DistortionPedal>(apvts.getRawParameterValue("drive"), apvts.getRawParameterValue("dist_type")));
        pedalboard.push_back(std::make_unique<EqPedal>(apvts.getRawParameterValue("eq_low"), apvts.getRawParameterValue("eq_mid"), apvts.getRawParameterValue("eq_high")));
        pedalboard.push_back(std::make_unique<PitchShifterPedal>(apvts.getRawParameterValue("ps_semi"), apvts.getRawParameterValue("ps_mix")));
        pedalboard.push_back(std::make_unique<OctaverPedal>(apvts.getRawParameterValue("oct_semi"), apvts.getRawParameterValue("oct_mix")));
        pedalboard.push_back(std::make_unique<CabinetPedal>());

        // 8-19: Modulation, Time, and Synths (Bottom Row)
        pedalboard.push_back(std::make_unique<AutoWahPedal>(apvts.getRawParameterValue("wah_rate"), apvts.getRawParameterValue("wah_depth"), apvts.getRawParameterValue("wah_q")));
        pedalboard.push_back(std::make_unique<PhaserPedal>(apvts.getRawParameterValue("phs_rate"), apvts.getRawParameterValue("phs_depth"), apvts.getRawParameterValue("phs_freq"), apvts.getRawParameterValue("phs_feed")));
        pedalboard.push_back(std::make_unique<FlangerPedal>(apvts.getRawParameterValue("flg_rate"), apvts.getRawParameterValue("flg_depth"), apvts.getRawParameterValue("flg_feed")));
        pedalboard.push_back(std::make_unique<TremoloPedal>(apvts.getRawParameterValue("trem_depth"), apvts.getRawParameterValue("trem_rate")));
        pedalboard.push_back(std::make_unique<ChorusPedal>(apvts.getRawParameterValue("cho_rate"), apvts.getRawParameterValue("cho_depth"), apvts.getRawParameterValue("cho_mix")));
        pedalboard.push_back(std::make_unique<DelayPedal>(apvts.getRawParameterValue("delay_time"), apvts.getRawParameterValue("delay_feed"), apvts.getRawParameterValue("delay_mix")));
        pedalboard.push_back(std::make_unique<ReverbPedal>(apvts.getRawParameterValue("rvb_room"), apvts.getRawParameterValue("rvb_damp"), apvts.getRawParameterValue("rvb_mix")));
        pedalboard.push_back(std::make_unique<AcousticSimPedal>(apvts.getRawParameterValue("ac_body"), apvts.getRawParameterValue("ac_air"), apvts.getRawParameterValue("ac_reso")));
        pedalboard.push_back(std::make_unique<GuitarSynthPedal>(apvts.getRawParameterValue("syn_type"), apvts.getRawParameterValue("syn_mix"), &currentPitchHz, &midiPitchHz));
        pedalboard.push_back(std::make_unique<LooperPedal>(apvts.getRawParameterValue("loop_state"), apvts.getRawParameterValue("loop_level")));
        pedalboard.push_back(std::make_unique<BitcrusherPedal>(apvts.getRawParameterValue("bc_bits"), apvts.getRawParameterValue("bc_down")));
        pedalboard.push_back(std::make_unique<RingModPedal>(apvts.getRawParameterValue("rm_freq"), apvts.getRawParameterValue("rm_mix")));

        // Setup Routing mapping and FORCE default state to Bypassed (Off)
        for (int i = 0; i < 20; ++i) {
            routingMap[i].store(i); // Safely initialize the map

            // Only attempt to bind the bypass switch if the pedal actually exists
            if (i < pedalboard.size()) {
                juce::String bypassID = "byp_" + juce::String(i);
                pedalboard[i]->isBypassed = apvts.getRawParameterValue(bypassID);

                if (auto* param = apvts.getParameter(bypassID)) {
                    param->setValueNotifyingHost(1.0f);
                }
            }
        }
    }

    ~MyAmpSimAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override
    {
        tuner.prepare(sampleRate);

        // Prepare every pedal in the chain
        for (auto& pedal : pedalboard)
        {
            pedal->prepare(sampleRate, samplesPerBlock);
        }

        // Tell the DAW how late the audio comes out, so it can line it up with other tracks
        int latency = 0;
        for (auto& pedal : pedalboard) latency += pedal->getLatencySamples();
        setLatencySamples(latency);
    }

    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        // The pedals keep state for two channels, so nothing wider than stereo is allowed in
        const auto input = layouts.getMainInputChannelSet();
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo());
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override
    {
        juce::ScopedNoDenormals noDenormals;

        // read MIDI keyboard events
        for (const auto metadata : midiMessages)
        {
            auto msg = metadata.getMessage();
            if (msg.isNoteOn()) {
                midiPitchHz.store((float)juce::MidiMessage::getMidiNoteInHertz(msg.getNoteNumber()));
            }
            else if (msg.isNoteOff()) {
                if (std::abs((float)juce::MidiMessage::getMidiNoteInHertz(msg.getNoteNumber()) - midiPitchHz.load()) < 1.0f) {
                    midiPitchHz.store(0.0f);
                }
            }
            // ---> ADD THIS NEW BLOCK: Catch hardware knobs & expression pedals <---
            else if (msg.isController()) {
                int cc = msg.getControllerNumber();
                float val = msg.getControllerValue() / 127.0f; // Normalize 0-127 into 0.0-1.0

                // 1. In learn mode, give it to the waiting knob, or remember it for the next knob clicked
                if (auto* waiting = learnTarget.exchange(nullptr)) assignCC(cc, waiting);
                else if (isMidiLearnActive.load() && cc != lastLearnedCC.load()) lastMovedCC.store(cc);

                // 2. If it's already mapped, physically turn the parameter under the hood!
                if (cc >= 0 && cc < (int)ccBindings.size()) {
                    if (auto* param = ccBindings[(size_t)cc].load())
                        param->setValueNotifyingHost(val);
                }
            }
        }

        // Clear garbage memory
        for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        {
            buffer.clear(i, 0, buffer.getNumSamples());
        }

        // Mono: the guitar on input 1 feeds both sides. Stereo keeps the right input as it is.
        const bool keepStereoInput = getTotalNumInputChannels() > 1 && inputMode->load() > 0.5f;
        if (!keepStereoInput && buffer.getNumChannels() > 1)
            buffer.copyFrom(1, 0, buffer, 0, 0, buffer.getNumSamples());

        inputPeak.store(buffer.getMagnitude(0, 0, buffer.getNumSamples()));

        auto* readPointer = buffer.getReadPointer(0);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            tuner.process(readPointer[i]);
        }
        currentPitchHz.store(tuner.getHz()); // Update the shared variable for the GUI to read


        // PROCESS AUDIO USING THE DYNAMIC ROUTING MAP
        for (int i = 0; i < 20; ++i)
        {
            int pedalIndex = routingMap[i].load();

            // Never access the vector unless 100% sure the pedal exists
            if (pedalIndex >= 0 && pedalIndex < pedalboard.size())
            {
                pedalboard[pedalIndex]->process(buffer);

                // Capture the audio immediately after the EQ pedal processes it
                if (pedalIndex == eqPedalIndex) {
                    auto* readPtr = buffer.getReadPointer(0); // We only need the Left channel for visuals
                    for (int s = 0; s < buffer.getNumSamples(); ++s) {
                        pushNextSampleIntoFifo(readPtr[s]);
                    }
                }
            }
        }

        buffer.applyGain(apvts.getRawParameterValue("master_vol")->load());

        // Calculate the maximum volume of this block and send it to the UI
        float currentPeak = buffer.getMagnitude(0, buffer.getNumSamples());
        outputPeak.store(currentPeak);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "My Amp Sim"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int index) override {}
    const juce::String getProgramName(int index) override { return {}; }
    void changeProgramName(int index, const juce::String& newName) override {}
    void getStateInformation(juce::MemoryBlock& destData) override
    {
        auto xml = createStateXml();
        if (xml->getChildByName("MIDIMAP") == nullptr) xml->createNewChildElement("MIDIMAP"); // Remember "no mappings" too
        copyXmlToBinary(*xml, destData);
    }

    void setStateInformation(const void* data, int sizeInBytes) override
    {
        if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
            // The recorded loop is never saved in a session, so never come back mid-recording either
            setParameterInXml(*xml, "loop_state", 0.0f);
            applyStateXml(*xml);
        }
    }

    // Writes the knobs, pedal order, cabinet and MIDI mappings to a preset file
    bool savePreset(const juce::File& presetFile)
    {
        return createStateXml()->writeTo(presetFile);
    }

    // Returns false, and changes nothing, if the file is not a MyAmpSim preset
    bool loadPresetSilently(const juce::File& presetFile)
    {
        if (!presetFile.existsAsFile()) return false;

        auto xml = juce::XmlDocument::parse(presetFile);
        if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return false;

        // Factory presets only list the knobs they change, while saved ones list every knob
        const bool isFactoryPreset = xml->getChildByAttribute("id", "master_vol") == nullptr;

        // These belong to the player and not to the tone, so switching presets leaves them alone.
        // Keeping all of the looper's settings lets a loop play on while the tone changes.
        for (auto* id : { "input_mode", "master_vol", "loop_state", "loop_level", "byp_17" })
            setParameterInXml(*xml, id, apvts.getRawParameterValue(id)->load());

        applyStateXml(*xml);

        // Factory presets are built around a cabinet. If none has been picked yet, load the default one.
        if (isFactoryPreset && getCabinetInfo().source == CabinetSource::none)
            loadBuiltInIR(juce::jmax(0, findFactoryCabinet("AC30BMS SM57 0 (km.202257).wav")));

        return true;
    }

private:
    // Each knob has one controller, so a new one replaces the old. Never allocates: the audio thread uses it too.
    void assignCC(int cc, juce::RangedAudioParameter* param)
    {
        if (cc < 0 || cc >= (int)ccBindings.size() || param == nullptr) return;
        for (auto& binding : ccBindings)
            if (binding.load() == param) binding.store(nullptr);
        ccBindings[(size_t)cc].store(param);
        lastLearnedCC.store(cc);
    }

    std::atomic<float>* inputMode = apvts.getRawParameterValue("input_mode");

    // --- SAVING AND LOADING (the only place that reads or writes the state XML) ---
    std::unique_ptr<juce::XmlElement> createStateXml()
    {
        auto xml = apvts.copyState().createXml();
        xml->deleteAllChildElementsWithTagName("ROUTING"); // Drop any routing tags that sneaked in

        auto* routingXml = xml->createNewChildElement("ROUTING");
        for (int i = 0; i < numSlots; ++i) routingXml->setAttribute("slot" + juce::String(i), routingMap[i].load());

        const auto cabinet = getCabinetInfo();
        auto* cabinetXml = xml->createNewChildElement("CABINET");
        // Saved by name: the index changes whenever a file is added to Assets
        if (cabinet.source == CabinetSource::factory) cabinetXml->setAttribute("factory", cabinet.name);
        if (cabinet.source == CabinetSource::file) cabinetXml->setAttribute("file", cabinet.name);

        juce::XmlElement* midiXml = nullptr;
        for (size_t cc = 0; cc < ccBindings.size(); ++cc) {
            if (auto* param = ccBindings[cc].load()) {
                if (midiXml == nullptr) midiXml = xml->createNewChildElement("MIDIMAP");
                auto* binding = midiXml->createNewChildElement("CC");
                binding->setAttribute("number", (int)cc);
                binding->setAttribute("param", param->paramID);
            }
        }
        return xml;
    }

    bool applyStateXml(juce::XmlElement& xml)
    {
        if (!xml.hasTagName(apvts.state.getType())) return false;

        // Use the LAST routing tag (ignores the old corrupted parasite tags)
        juce::XmlElement* routing = nullptr;
        for (auto* child : xml.getChildIterator())
            if (child->hasTagName("ROUTING")) routing = child;

        if (routing != nullptr) applyRouting(*routing);
        xml.deleteAllChildElementsWithTagName("ROUTING");

        // Older files have no cabinet or MIDI section. In that case the current ones stay.
        if (auto* cabinetXml = xml.getChildByName("CABINET")) applyCabinet(*cabinetXml);
        if (auto* midiXml = xml.getChildByName("MIDIMAP")) applyMidiMap(*midiXml);
        xml.deleteAllChildElementsWithTagName("CABINET");
        xml.deleteAllChildElementsWithTagName("MIDIMAP");

        apvts.replaceState(juce::ValueTree::fromXml(xml));
        return true;
    }

    void applyCabinet(const juce::XmlElement& xml)
    {
        const auto current = getCabinetInfo();

        if (xml.hasAttribute("factory")) {
            const auto name = xml.getStringAttribute("factory");
            if (current.source == CabinetSource::factory && current.name == name) return; // Already loaded

            const int index = findFactoryCabinet(name);
            if (index >= 0) {
                loadBuiltInIR(index);
            }
            else {
                getCabinet().clearImpulseResponse();
                rememberCabinet(CabinetSource::factory, name, true);
            }
        }
        else if (xml.hasAttribute("file")) {
            const auto path = xml.getStringAttribute("file");
            if (current.source == CabinetSource::file && current.name == path && !current.missing) return;

            if (juce::File::isAbsolutePath(path)) {
                loadCabinetIR(juce::File(path));
            }
            else { // A path from another operating system
                getCabinet().clearImpulseResponse();
                rememberCabinet(CabinetSource::file, path, true);
            }
        }
        else if (current.source != CabinetSource::none) {
            clearCabinet();
        }
    }

    void applyMidiMap(const juce::XmlElement& xml)
    {
        std::array<juce::RangedAudioParameter*, 128> loaded{};
        for (auto* binding : xml.getChildWithTagNameIterator("CC")) {
            const int cc = binding->getIntAttribute("number", -1);
            if (cc >= 0 && cc < 128) loaded[(size_t)cc] = apvts.getParameter(binding->getStringAttribute("param"));
        }
        for (size_t cc = 0; cc < loaded.size(); ++cc) ccBindings[cc].store(loaded[cc]);
    }

    CabinetPedal& getCabinet() { return static_cast<CabinetPedal&>(*pedalboard[(size_t)cabPedalIndex]); }

    void rememberCabinet(CabinetSource source, const juce::String& name, bool missing)
    {
        {
            const juce::ScopedLock lock(cabinetLock);
            cabinetInfo.source = source;
            cabinetInfo.name = name;
            cabinetInfo.missing = missing;
        }
        ++cabinetVersion;
    }

    juce::CriticalSection cabinetLock; // Never taken by the audio thread
    CabinetInfo cabinetInfo;

    // Loads the pedal order, making sure every pedal ends up in exactly one slot
    void applyRouting(const juce::XmlElement& routing)
    {
        int slots[numSlots];
        bool isPedalUsed[numSlots] = { false };

        for (int slot = 0; slot < numSlots; ++slot) {
            int pedalID = routing.getIntAttribute("slot" + juce::String(slot), slot);
            const bool valid = pedalID >= 0 && pedalID < numSlots && !isPedalUsed[pedalID];
            slots[slot] = valid ? pedalID : -1;
            if (valid) isPedalUsed[pedalID] = true;
        }

        // Heal corrupted or missing slots with the pedals that are left over
        int nextPedal = 0;
        for (auto& pedalID : slots) {
            if (pedalID != -1) continue;
            while (isPedalUsed[nextPedal]) ++nextPedal;
            pedalID = nextPedal;
            isPedalUsed[nextPedal] = true;
        }

        for (int slot = 0; slot < numSlots; ++slot) routingMap[slot].store(slots[slot]);
    }

    static void setParameterInXml(juce::XmlElement& xml, const juce::String& paramID, float value)
    {
        auto* param = xml.getChildByAttribute("id", paramID);
        if (param == nullptr) {
            param = xml.createNewChildElement("PARAM");
            param->setAttribute("id", paramID);
        }
        param->setAttribute("value", value);
    }

    // BUILDS THE DATABASE
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        // Add every parameter here. (ID, Name, Min, Max, Default)
        // Distortion
        layout.add(std::make_unique<juce::AudioParameterFloat>("drive", "Drive", 1.0f, 100.0f, 50.0f));
        // Tremolo
        layout.add(std::make_unique<juce::AudioParameterFloat>("trem_depth", "Tremolo Depth", 0.0f, 1.0f, 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("trem_rate", "Tremolo Rate", 0.1f, 20.0f, 5.0f));
        // Delay
        layout.add(std::make_unique<juce::AudioParameterFloat>("delay_time", "Delay Time", 0.01f, 1.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("delay_feed", "Delay Feedback", 0.0f, 0.9f, 0.3f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("delay_mix", "Delay Mix", 0.0f, 1.0f, 0.0f));
        // Reverb
        layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_room", "Room Size", 0.0f, 1.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_damp", "Damping", 0.0f, 1.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_mix", "Reverb Mix", 0.0f, 1.0f, 0.2f));
        // Chorus
        layout.add(std::make_unique<juce::AudioParameterFloat>("cho_rate", "Chorus Rate", 0.1f, 10.0f, 1.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("cho_depth", "Chorus Depth", 0.0f, 1.0f, 0.3f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("cho_mix", "Chorus Mix", 0.0f, 1.0f, 0.0f));
        // Flanger
        layout.add(std::make_unique<juce::AudioParameterFloat>("flg_rate", "Flanger Rate", 0.1f, 10.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("flg_depth", "Flanger Depth", 0.0f, 1.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("flg_feed", "Flanger Feedback", -0.9f, 0.9f, 0.5f));
        // Phaser
        layout.add(std::make_unique<juce::AudioParameterFloat>("phs_rate", "Phaser Rate", 0.1f, 10.0f, 1.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("phs_depth", "Phaser Depth", 0.0f, 1.0f, 0.5f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("phs_freq", "Phaser Center Freq", 100.0f, 2000.0f, 500.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("phs_feed", "Phaser Feedback", -0.9f, 0.9f, 0.3f));
        // Auto-Wah
        layout.add(std::make_unique<juce::AudioParameterFloat>("wah_rate", "Wah Rate", 0.1f, 10.0f, 2.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("wah_depth", "Wah Depth", 0.0f, 1.0f, 0.8f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("wah_q", "Wah Resonance", 1.0f, 10.0f, 5.0f));
        // Compressor
        layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_thresh", "Threshold", -60.0f, 0.0f, -20.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_ratio", "Ratio", 1.0f, 20.0f, 4.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_att", "Attack", 1.0f, 100.0f, 10.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_rel", "Release", 10.0f, 1000.0f, 100.0f));
        // Boost
        layout.add(std::make_unique<juce::AudioParameterFloat>("bst_gain", "Boost (dB)", 0.0f, 24.0f, 0.0f));
        // EQ
        layout.add(std::make_unique<juce::AudioParameterFloat>("eq_low", "Low (dB)", -15.0f, 15.0f, 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("eq_mid", "Mid (dB)", -15.0f, 15.0f, 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("eq_high", "High (dB)", -15.0f, 15.0f, 0.0f));
        // Noise Gate
        layout.add(std::make_unique<juce::AudioParameterFloat>("ng_thresh", "Threshold", -60.0f, 0.0f, -20.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("ng_ratio", "Ratio", 1.0f, 20.0f, 4.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("ng_att", "Attack", 1.0f, 100.0f, 10.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("ng_rel", "Release", 10.0f, 1000.0f, 100.0f));
        // Pitch Shifter (Snaps strictly to 1-semitone steps)
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            "ps_semi", "Semitones",
            juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 0.0f));

        layout.add(std::make_unique<juce::AudioParameterFloat>("ps_mix", "Pitch Mix", 0.0f, 1.0f, 0.0f));
        // Octaver (Snaps strictly to 12-semitone octave steps)
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            "oct_semi", "Octave Semitones",
            juce::NormalisableRange<float>(-24.0f, 24.0f, 12.0f), 0.0f));

        layout.add(std::make_unique<juce::AudioParameterFloat>("oct_mix", "Octave Mix", 0.0f, 1.0f, 0.0f));
        // Acoustic
        layout.add(std::make_unique<juce::AudioParameterFloat>("ac_body", "Body Resonance", 0.0f, 15.0f, 5.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("ac_air", "String Air", 0.0f, 15.0f, 5.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("ac_reso", "Wood Mix", 0.0f, 1.0f, 0.3f));
        // Synth
        layout.add(std::make_unique<juce::AudioParameterChoice>("syn_type", "Waveform", juce::StringArray{ "Sine", "Square", "Saw" }, 1));
        layout.add(std::make_unique<juce::AudioParameterFloat>("syn_mix", "Synth Mix", 0.0f, 1.0f, 0.5f));

        // Looper 
        layout.add(std::make_unique<juce::AudioParameterChoice>("loop_state", "State", juce::StringArray{ "Stop", "Record", "Play", "Dub" }, 0));
        layout.add(std::make_unique<juce::AudioParameterFloat>("loop_level", "Loop Vol", 0.0f, 1.0f, 0.8f));

        // Bitcrusher
        layout.add(std::make_unique<juce::AudioParameterFloat>("bc_bits", "Bit Depth", 2.0f, 24.0f, 8.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("bc_down", "Downsample", 1.0f, 50.0f, 10.0f));

        // Ring Modulator
        layout.add(std::make_unique<juce::AudioParameterFloat>("rm_freq", "Ring Freq", 20.0f, 2000.0f, 500.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>("rm_mix", "Ring Mix", 0.0f, 1.0f, 0.5f));

        // Master Volume
        layout.add(std::make_unique<juce::AudioParameterFloat>("master_vol", "Master Volume", 0.0f, 3.0f, 1.0f));

        // Input: Mono sends input 1 to both sides, Stereo keeps both inputs
        layout.add(std::make_unique<juce::AudioParameterChoice>("input_mode", "Input Mode", juce::StringArray{ "Mono", "Stereo" }, 0));

        // Distortion Type (0 = Tube, 1 = Overdrive, 2 = Fuzz)
        layout.add(std::make_unique<juce::AudioParameterChoice>("dist_type", "Type", juce::StringArray{ "Tube", "Overdrive", "Fuzz" }, 0));

        // Bypass Switches (True = Off/Bypassed)
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_0", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_1", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_2", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_3", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_4", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_5", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_6", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_7", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_8", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_9", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_10", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_11", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_12", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_13", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_14", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_15", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_16", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_17", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_18", "Bypass", true));
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_19", "Bypass", true));

        return layout;
    }
};
