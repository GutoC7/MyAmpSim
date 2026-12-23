#pragma once
#include <JuceHeader.h>
#include <utility>
#include "AudioEffect.h"

// --- CABINET SIMULATOR ---
// (No APVTS parameters since it has no knobs)
class CabinetPedal : public AudioEffect
{
public:
    void prepare(double sampleRate, int samplesPerBlock) override
    {
        {
            const juce::SpinLock::ScopedLockType lock(requestLock);
            applyRequest();
        }
        convolution.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        // If the lock is taken, the new cabinet simply waits for the next block
        const juce::SpinLock::ScopedTryLockType lock(requestLock);
        if (lock.isLocked()) applyRequest();

        if (isOff()) return;
        processInPlace(convolution, buffer);
    }

    // Both loaders trim silence and normalize the IR automatically
    void loadImpulseResponse(const juce::File& file)
    {
        Request next;
        next.source = Request::Source::file;
        next.file = file;
        post(next);
    }

    void loadImpulseResponseFromMemory(const void* sourceData, size_t sourceDataSize)
    {
        Request next;
        next.source = Request::Source::memory;
        next.data = sourceData;
        next.dataSize = sourceDataSize;
        post(next);
    }

    // Back to no cabinet: a single full-level sample passes the audio through unchanged
    void clearImpulseResponse()
    {
        Request next;
        next.source = Request::Source::passthrough;
        next.passthrough.setSize(1, 1);
        next.passthrough.setSample(0, 0, 1.0f);
        post(next);
    }

private:
    // A cabinet IR is well under a second. Reading at most 10 seconds (at 48 kHz) keeps a whole song,
    // picked by mistake, from overloading the audio thread.
    static constexpr size_t maxImpulseSamples = 480000;

    // The convolution must never be given an IR while it is processing. The window therefore leaves its choice here,
    // and the audio thread picks it up between blocks. Reading and resampling the file still happens in the background.
    struct Request
    {
        enum class Source { none, memory, file, passthrough };
        Source source = Source::none;
        const void* data = nullptr;
        size_t dataSize = 0;
        juce::File file;
        juce::AudioBuffer<float> passthrough;
    };

    void post(Request& next)
    {
        const juce::SpinLock::ScopedLockType lock(requestLock);
        std::swap(request, next); // The old request is freed by the caller, after the lock
    }

    void applyRequest()
    {
        using Convolution = juce::dsp::Convolution;
        switch (std::exchange(request.source, Request::Source::none)) {
        case Request::Source::none:
            break;
        case Request::Source::memory:
            convolution.loadImpulseResponse(request.data, request.dataSize, Convolution::Stereo::yes, Convolution::Trim::yes, maxImpulseSamples);
            break;
        case Request::Source::file:
            convolution.loadImpulseResponse(request.file, Convolution::Stereo::yes, Convolution::Trim::yes, maxImpulseSamples);
            break;
        case Request::Source::passthrough:
            convolution.loadImpulseResponse(std::move(request.passthrough), 48000.0, Convolution::Stereo::no, Convolution::Trim::no, Convolution::Normalise::no);
            break;
        }
    }

    juce::SpinLock requestLock;
    Request request;
    juce::dsp::Convolution convolution;
};
