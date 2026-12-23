// The audio engine: startup, audio processing and MIDI
#include "PluginProcessor.h"
#include "Effects.h"
#include "PluginEditor.h"
#include "PresetFactory.h"

void MyAmpSimAudioProcessor::setMidiLearnActive(bool active)
{
    learnTarget.store(nullptr);
    lastMovedCC.store(-1);
    lastLearnedCC.store(-1);
    isMidiLearnActive.store(active);
}

void MyAmpSimAudioProcessor::learnParameter(const juce::String& paramID)
{
    auto* param = apvts.getParameter(paramID);
    const int cc = lastMovedCC.exchange(-1);
    if (cc >= 0) assignCC(cc, param);
    else learnTarget.store(param);
}

void MyAmpSimAudioProcessor::unbindParameter(const juce::String& paramID)
{
    auto* param = apvts.getParameter(paramID);
    for (auto& binding : ccBindings)
        if (binding.load() == param) binding.store(nullptr);
}

void MyAmpSimAudioProcessor::unbindAll()
{
    for (auto& binding : ccBindings) binding.store(nullptr);
}

int MyAmpSimAudioProcessor::findCC(const juce::RangedAudioParameter* param) const
{
    for (size_t cc = 0; cc < ccBindings.size(); ++cc)
        if (ccBindings[cc].load() == param) return (int)cc;
    return -1;
}

void MyAmpSimAudioProcessor::pushNextSampleIntoFifo(float sample)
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

MyAmpSimAudioProcessor::MyAmpSimAudioProcessor()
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
    pedalboard.push_back(std::make_unique<AutoWahPedal>(apvts.getRawParameterValue("wah_rate"), apvts.getRawParameterValue("wah_depth"), apvts.getRawParameterValue("wah_q"),
        apvts.getRawParameterValue("wah_mode"), apvts.getRawParameterValue("wah_sens"), guitarInput));
    pedalboard.push_back(std::make_unique<PhaserPedal>(apvts.getRawParameterValue("phs_rate"), apvts.getRawParameterValue("phs_depth"), apvts.getRawParameterValue("phs_freq"), apvts.getRawParameterValue("phs_feed")));
    pedalboard.push_back(std::make_unique<FlangerPedal>(apvts.getRawParameterValue("flg_rate"), apvts.getRawParameterValue("flg_depth"), apvts.getRawParameterValue("flg_feed")));
    pedalboard.push_back(std::make_unique<TremoloPedal>(apvts.getRawParameterValue("trem_depth"), apvts.getRawParameterValue("trem_rate")));
    pedalboard.push_back(std::make_unique<ChorusPedal>(apvts.getRawParameterValue("cho_rate"), apvts.getRawParameterValue("cho_depth"), apvts.getRawParameterValue("cho_mix")));
    pedalboard.push_back(std::make_unique<DelayPedal>(apvts.getRawParameterValue("delay_time"), apvts.getRawParameterValue("delay_feed"), apvts.getRawParameterValue("delay_mix")));
    pedalboard.push_back(std::make_unique<ReverbPedal>(apvts.getRawParameterValue("rvb_room"), apvts.getRawParameterValue("rvb_damp"), apvts.getRawParameterValue("rvb_mix")));
    pedalboard.push_back(std::make_unique<AcousticSimPedal>(apvts.getRawParameterValue("ac_body"), apvts.getRawParameterValue("ac_air"), apvts.getRawParameterValue("ac_reso")));
    pedalboard.push_back(std::make_unique<GuitarSynthPedal>(apvts.getRawParameterValue("syn_type"), apvts.getRawParameterValue("syn_mix"), apvts.getRawParameterValue("syn_tone"), &currentPitchHz, &midiPitchHz));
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

void MyAmpSimAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    tuner.prepare(sampleRate);

    guitarInput.setSize(1, samplesPerBlock);
    guitarInput.clear();
    masterGain.reset(sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue(apvts.getRawParameterValue("master_vol")->load());
    levelBeforeLooper.reset(sampleRate, 0.02);
    levelAtEnd.reset(sampleRate, 0.02);
    updatePresetLevel(true);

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

bool MyAmpSimAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    // The pedals keep state for two channels, so nothing wider than stereo is allowed in
    const auto input = layouts.getMainInputChannelSet();
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo());
}

void MyAmpSimAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    // (avoidReallocating = true: this only allocates if the host exceeds its own maximum block size)
    guitarInput.setSize(1, buffer.getNumSamples(), false, false, true);
    guitarInput.copyFrom(0, 0, buffer, 0, 0, buffer.getNumSamples());

    inputPeak.store(buffer.getMagnitude(0, 0, buffer.getNumSamples()));

    auto* readPointer = buffer.getReadPointer(0);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        tuner.process(readPointer[i]);
    }
    currentPitchHz.store(tuner.getHz()); // Update the shared variable for the GUI to read


    updatePresetLevel(false);

    // PROCESS AUDIO USING THE DYNAMIC ROUTING MAP
    for (int i = 0; i < 20; ++i)
    {
        int pedalIndex = routingMap[i].load();
        if (pedalIndex == looperPedalIndex) levelBeforeLooper.applyGain(buffer, buffer.getNumSamples());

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

    levelAtEnd.applyGain(buffer, buffer.getNumSamples());
    masterGain.setTargetValue(apvts.getRawParameterValue("master_vol")->load());
    masterGain.applyGain(buffer, buffer.getNumSamples());

    // Calculate the maximum volume of this block and send it to the UI
    float currentPeak = buffer.getMagnitude(0, buffer.getNumSamples());
    outputPeak.store(currentPeak);
}

bool MyAmpSimAudioProcessor::isPresetLevelBeforeLooper() const
{
    for (int slot = numSlots - 1; slot >= 0; --slot) {
        const int pedalID = routingMap[slot].load();
        if (pedalID == looperPedalIndex) return true;
        if (pedalID >= 0 && pedalID < (int)pedalboard.size() && pedalboard[(size_t)pedalID]->isBypassed->load() < 0.5f) return false;
    }
    return false;
}

void MyAmpSimAudioProcessor::updatePresetLevel(bool jump)
{
    const float level = juce::Decibels::decibelsToGain(presetLevel->load());
    const bool beforeLooper = isPresetLevelBeforeLooper();
    for (auto* gain : { &levelBeforeLooper, &levelAtEnd }) {
        const float target = (gain == &levelBeforeLooper) == beforeLooper ? level : 1.0f;
        if (jump) gain->setCurrentAndTargetValue(target);
        else gain->setTargetValue(target);
    }
}

void MyAmpSimAudioProcessor::assignCC(int cc, juce::RangedAudioParameter* param)
{
    if (cc < 0 || cc >= (int)ccBindings.size() || param == nullptr) return;
    for (auto& binding : ccBindings)
        if (binding.load() == param) binding.store(nullptr);
    ccBindings[(size_t)cc].store(param);
    lastLearnedCC.store(cc);
}

juce::AudioProcessorEditor* MyAmpSimAudioProcessor::createEditor() { return new MyAmpSimEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MyAmpSimAudioProcessor(); }
