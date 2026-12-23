#pragma once
#include <JuceHeader.h>
#include <atomic>

// --- THE INTERFACE ---
// The audio thread calls process(), so it must never allocate memory, lock or touch files.
// Buffers are always stereo: isBusesLayoutSupported() refuses anything else.
class AudioEffect
{
public:
    static constexpr int numChannels = 2;

    virtual ~AudioEffect() = default;
    virtual void prepare(double sampleRate, int samplesPerBlock) = 0;
    virtual void process(juce::AudioBuffer<float>& buffer) = 0;
    virtual int getLatencySamples() const { return 0; }

    std::atomic<float>* isBypassed = nullptr;

protected:
    bool isOff() const { return isBypassed != nullptr && isBypassed->load() > 0.5f; }

    static juce::dsp::ProcessSpec stereoSpec(double sampleRate, int samplesPerBlock)
    {
        return { sampleRate, static_cast<juce::uint32>(samplesPerBlock), static_cast<juce::uint32>(numChannels) };
    }

    // Runs a JUCE DSP module over the whole buffer
    template <typename Processor>
    static void processInPlace(Processor& processor, juce::AudioBuffer<float>& buffer)
    {
        juce::dsp::AudioBlock<float> block(buffer);
        processor.process(juce::dsp::ProcessContextReplacing<float>(block));
    }
};
