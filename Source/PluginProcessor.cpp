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

void MyAmpSimAudioProcessor::sendToVisualizer(const float* samples, int numSamples)
{
    while (numSamples > 0) {
        // When the tunnel is full...
        if (fifoIndex == fftSize) {
            // ...and the UI has finished drawing the last frame...
            if (!nextFFTBlockReady.load(std::memory_order_acquire)) {
                // ...copy the new block of audio into the public arrays for the UI to read
                std::fill(fftData + fftSize, fftData + fftSize * 2, 0.0f);
                std::copy(fifo, fifo + fftSize, fftData);
                std::copy(fifo, fifo + fftSize, waveData);
                nextFFTBlockReady.store(true, std::memory_order_release);
            }
            fifoIndex = 0;
        }

        const int count = juce::jmin(numSamples, fftSize - fifoIndex);
        std::copy(samples, samples + count, fifo + fifoIndex);
        fifoIndex += count;
        samples += count;
        numSamples -= count;
    }
}

MyAmpSimAudioProcessor::MyAmpSimAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
    // Initialize the APVTS with our parameter layout
    apvts(*this, nullptr, "Parameters", createParameterLayout())
{
    // Create a dedicated folder in the user's AppData/Application Support directory
    presetDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile("Application Support") // JUCE only goes as far as ~/Library
#endif
        .getChildFile("MyAmpSim").getChildFile("Presets");

    presetDirectory.createDirectory();
    PresetFactory::installDefaultPresets(presetDirectory); // run the first-time setup to populate the folder with some presets

    // The live value of a knob, which the pedals read while they play
    const auto knob = [this](const juce::String& id) { return apvts.getRawParameterValue(id); };

    // The position in this list is the pedal's ID, so keep it in the order of getPedalNames()
    // 0-7: Dynamics, Pitch, and Drive (Top Row)
    pedalboard.push_back(std::make_unique<NoiseGatePedal>(knob("ng_thresh"), knob("ng_ratio"), knob("ng_att"), knob("ng_rel")));
    pedalboard.push_back(std::make_unique<CompressorPedal>(knob("cmp_thresh"), knob("cmp_ratio"), knob("cmp_att"), knob("cmp_rel")));
    pedalboard.push_back(std::make_unique<BoosterPedal>(knob("bst_gain")));
    pedalboard.push_back(std::make_unique<DistortionPedal>(knob("drive"), knob("dist_type")));
    pedalboard.push_back(std::make_unique<EqPedal>(knob("eq_low"), knob("eq_mid"), knob("eq_high")));
    pedalboard.push_back(std::make_unique<PitchShifterPedal>(knob("ps_semi"), knob("ps_mix")));
    pedalboard.push_back(std::make_unique<OctaverPedal>(knob("oct_semi"), knob("oct_mix")));
    pedalboard.push_back(std::make_unique<CabinetPedal>());

    // 8-19: Modulation, Time, and Synths (Bottom Row)
    pedalboard.push_back(std::make_unique<AutoWahPedal>(knob("wah_rate"), knob("wah_depth"), knob("wah_q"),
        knob("wah_mode"), knob("wah_sens"), guitarInput));
    pedalboard.push_back(std::make_unique<PhaserPedal>(knob("phs_rate"), knob("phs_depth"), knob("phs_freq"), knob("phs_feed")));
    pedalboard.push_back(std::make_unique<FlangerPedal>(knob("flg_rate"), knob("flg_depth"), knob("flg_feed")));
    pedalboard.push_back(std::make_unique<TremoloPedal>(knob("trem_depth"), knob("trem_rate")));
    pedalboard.push_back(std::make_unique<ChorusPedal>(knob("cho_rate"), knob("cho_depth"), knob("cho_mix")));
    pedalboard.push_back(std::make_unique<DelayPedal>(knob("delay_time"), knob("delay_feed"), knob("delay_mix")));
    pedalboard.push_back(std::make_unique<ReverbPedal>(knob("rvb_room"), knob("rvb_damp"), knob("rvb_mix")));
    pedalboard.push_back(std::make_unique<AcousticSimPedal>(knob("ac_body"), knob("ac_air"), knob("ac_reso")));
    pedalboard.push_back(std::make_unique<GuitarSynthPedal>(knob("syn_type"), knob("syn_mix"), knob("syn_tone"), &currentPitchHz, &midiPitchHz));
    pedalboard.push_back(std::make_unique<LooperPedal>(knob("loop_state"), knob("loop_level")));
    pedalboard.push_back(std::make_unique<BitcrusherPedal>(knob("bc_bits"), knob("bc_down")));
    pedalboard.push_back(std::make_unique<RingModPedal>(knob("rm_freq"), knob("rm_mix")));

    jassert((int)pedalboard.size() == numSlots);
    for (int i = 0; i < numSlots; ++i) {
        routingMap[i].store(i);
        const auto bypassID = "byp_" + juce::String(i);
        pedalboard[(size_t)i]->isBypassed = knob(bypassID);
        // Already the default, but setting it makes saved sessions and presets list every switch
        apvts.getParameter(bypassID)->setValueNotifyingHost(1.0f);
    }
}

void MyAmpSimAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    tuner.prepare(sampleRate);

    guitarInput.setSize(1, samplesPerBlock);
    guitarInput.clear();
    masterGain.reset(sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue(masterVolume->load());
    levelBeforeLooper.reset(sampleRate, 0.02);
    levelAtEnd.reset(sampleRate, 0.02);
    updatePresetLevel(true);

    int latency = 0;
    for (auto& pedal : pedalboard) {
        pedal->prepare(sampleRate, samplesPerBlock);
        latency += pedal->getLatencySamples();
    }
    setLatencySamples(latency); // Tells the DAW how late the audio comes out, so it can line it up with other tracks
}

bool MyAmpSimAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    // The pedals keep state for two channels, so nothing wider than stereo is allowed in
    const auto input = layouts.getMainInputChannelSet();
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo());
}

void MyAmpSimAudioProcessor::handleMidi(const juce::MidiMessage& msg)
{
    if (msg.isNoteOn()) {
        midiPitchHz.store((float)juce::MidiMessage::getMidiNoteInHertz(msg.getNoteNumber()));
    }
    else if (msg.isNoteOff()) {
        // Letting go of an older key does not stop the newest note
        const auto releasedHz = (float)juce::MidiMessage::getMidiNoteInHertz(msg.getNoteNumber());
        if (std::abs(releasedHz - midiPitchHz.load()) < 1.0f) midiPitchHz.store(0.0f);
    }
    else if (msg.isController()) { // Hardware knobs and expression pedals
        const int cc = msg.getControllerNumber();

        // 1. In learn mode, give it to the waiting knob, or remember it for the next knob clicked
        if (auto* waiting = learnTarget.exchange(nullptr)) assignCC(cc, waiting);
        else if (isMidiLearnActive.load() && cc != lastLearnedCC.load()) lastMovedCC.store(cc);

        // 2. If it is mapped, turn the knob
        auto* param = cc < (int)ccBindings.size() ? ccBindings[(size_t)cc].load() : nullptr;
        if (param != nullptr) param->setValueNotifyingHost((float)msg.getControllerValue() / 127.0f);
    }
}

// One corrupted sample from an interface or another plugin would stay in the filters and echoes, and silence everything
// until the audio restarts. Real audio peaks around 1, so anything beyond 1000 is not audio either.
static void removeInvalidSamples(juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
        auto* data = buffer.getWritePointer(channel);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (!(std::abs(data[i]) < 1000.0f)) data[i] = 0.0f; // Written this way round to catch NaN too
    }
}

void MyAmpSimAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // Longer messages (SysEx) mean nothing here, and reading one would allocate memory
    for (const auto metadata : midiMessages)
        if (metadata.numBytes <= 3) handleMidi(metadata.getMessage());

    removeInvalidSamples(buffer);

    // Mono: the guitar on input 1 feeds both sides. Stereo keeps the right input as it is.
    const bool keepStereoInput = getTotalNumInputChannels() > 1 && inputMode->load() > 0.5f;
    if (!keepStereoInput) buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

    // (avoidReallocating = true: this only allocates if the host exceeds its own maximum block size)
    guitarInput.setSize(1, numSamples, false, false, true);
    guitarInput.copyFrom(0, 0, buffer, 0, 0, numSamples);
    inputPeak.store(guitarInput.getMagnitude(0, numSamples));

    const auto* guitar = guitarInput.getReadPointer(0);
    for (int i = 0; i < numSamples; ++i) tuner.process(guitar[i]);
    currentPitchHz.store(tuner.getHz());

    updatePresetLevel(false);

    // Run the pedals in the order of the rack
    for (auto& slot : routingMap)
    {
        const int pedalID = slot.load();
        if (pedalID == looperPedalIndex) levelBeforeLooper.applyGain(buffer, numSamples);
        pedalboard[(size_t)pedalID]->process(buffer);
        if (pedalID == eqPedalIndex) sendToVisualizer(buffer.getReadPointer(0), numSamples); // Left is enough for visuals
    }

    levelAtEnd.applyGain(buffer, numSamples);
    masterGain.setTargetValue(masterVolume->load());
    masterGain.applyGain(buffer, numSamples);

    outputPeak.store(buffer.getMagnitude(0, numSamples));
}

std::array<int, MyAmpSimAudioProcessor::numSlots> MyAmpSimAudioProcessor::orderWithPedalAt(int pedalID, int toSlot) const
{
    juce::Array<int> pedals;
    for (auto& slot : routingMap)
        if (slot.load() != pedalID) pedals.add(slot.load());
    pedals.insert(toSlot, pedalID);

    std::array<int, numSlots> order;
    for (int slot = 0; slot < numSlots; ++slot) order[(size_t)slot] = pedals[slot];
    return order;
}

void MyAmpSimAudioProcessor::movePedal(int pedalID, int toSlot)
{
    const auto order = orderWithPedalAt(pedalID, toSlot);
    undoHistory.perform("Move " + getPedalNames()[pedalID], [&] {
        for (int slot = 0; slot < numSlots; ++slot) routingMap[slot].store(order[(size_t)slot]);
        });
}

void MyAmpSimAudioProcessor::resetAllSettings()
{
    undoHistory.perform("Reset All Settings", [this] {
        for (auto* param : getParameters())
            if (auto* rangedParam = dynamic_cast<juce::RangedAudioParameter*>(param))
                rangedParam->setValueNotifyingHost(rangedParam->getDefaultValue());
        });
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
