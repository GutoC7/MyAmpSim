#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

class MultiDistortion
{
public:
    static float process(float input, float drive, int type)
    {
        float x = input * drive;

        if (type == 0) // 1. TUBE: Smooth analog clipping
            return std::tanh(x);

        if (type == 1) // 2. OVERDRIVE: Asymmetrical clipping (tube-amp style)
            return x > 0 ? std::tanh(x) : (std::exp(x) - 1.0f);

        if (type == 2) // 3. FUZZ: Brutal, square-wave hard clipping
            return x > 0.1f ? 1.0f : (x < -0.1f ? -1.0f : x * 10.0f);

        return x;
    }
};

class SimpleOscillator
{
public:
    SimpleOscillator() = default;

    // type: 0 = Sine, 1 = Square, 2 = Saw
    float process(float sampleRate, float frequency, int type = 0)
    {
        if (frequency <= 0.0f) return 0.0f;

        float phaseIncrement = 6.28318530718f * frequency / sampleRate;
        currentPhase += phaseIncrement;
        if (currentPhase > 6.28318530718f) currentPhase -= 6.28318530718f;

        if (type == 0) return std::sin(currentPhase);
        if (type == 1) return currentPhase < 3.14159265359f ? 1.0f : -1.0f;
        return (currentPhase / 3.14159265359f) - 1.0f; // Sawtooth
    }
    void reset() { currentPhase = 0.0f; }
private:
    float currentPhase = 0.0f;
};

class EnvelopeFollower
{
public:
    float process(float sample, float attackMs, float releaseMs, float sampleRate)
    {
        float absSample = std::abs(sample);
        float attackCoef = std::exp(-1.0f / (attackMs * 0.001f * sampleRate));
        float releaseCoef = std::exp(-1.0f / (releaseMs * 0.001f * sampleRate));

        if (absSample > envelope)
            envelope = attackCoef * envelope + (1.0f - attackCoef) * absSample;
        else
            envelope = releaseCoef * envelope + (1.0f - releaseCoef) * absSample;

        return envelope;
    }
private:
    float envelope = 0.0f;
};

class DelayLine
{
public:
    DelayLine() { buffer.resize(96000, 0.0f); }

    void prepare(double sampleRate)
    {
        if (buffer.size() < 2 * sampleRate) buffer.resize((int)(2 * sampleRate));
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
    }

    float process(float inputSample, float feedbackAmount, float delayTimeSeconds, float sampleRate)
    {
        float delaySamples = delayTimeSeconds * sampleRate;
        float readIndex = (float)writeIndex - delaySamples;
        if (readIndex < 0.0f) readIndex += buffer.size();

        int cleanReadIndex = (int)readIndex;
        if (cleanReadIndex >= (int)buffer.size()) cleanReadIndex = 0; // Float rounding can land exactly on the end
        float delayedSample = buffer[cleanReadIndex];

        buffer[writeIndex] = inputSample + (delayedSample * feedbackAmount);

        writeIndex++;
        if (writeIndex >= buffer.size()) writeIndex = 0;

        return delayedSample;
    }
private:
    std::vector<float> buffer;
    int writeIndex = 0;
};

class ParameterSmoother
{
public:
    ParameterSmoother() = default;
    void reset(double sampleRate, double smoothingTimeInSeconds)
    {
        if (smoothingTimeInSeconds <= 0.0) coeff = 1.0f;
        else coeff = 1.0f - std::exp(-1.0f / (smoothingTimeInSeconds * sampleRate));
        currentValue = targetValue;
    }
    void setTargetValue(float target) { targetValue = target; }
    float getNextValue()
    {
        currentValue += (targetValue - currentValue) * coeff;
        return currentValue;
    }
    void setCurrentAndTarget(float val) { currentValue = val; targetValue = val; }
private:
    float currentValue = 0.0f;
    float targetValue = 0.0f;
    float coeff = 1.0f;
};

// Monophonic pitch detection based on the YIN method: it compares the signal with a delayed copy of
// itself, like AMDF, but normalises the result. That gives a confidence value that does not depend on
// how loud the guitar is, and picks the true period instead of a multiple of it (an octave error).
class PitchTracker
{
public:
    void prepare(double sr)
    {
        // The analysis window only holds 2048 samples, so high sample rates are averaged
        // down to the 44.1-64 kHz range first. 44.1 and 48 kHz are left untouched.
        decimation = std::max(1, static_cast<int>(sr / 44100.0));
        sampleRate = sr / decimation;

        std::fill(buffer, buffer + windowSize, 0.0f);
        writeIdx = 0;
        decimationSum = 0.0f;
        decimationCount = 0;
        gateOpen = false;
        misses = 0;
        stableHz = 0.0f;
        candidateHz = 0.0f;

        const double pi = 3.14159265358979;
        lowPassCoeff = static_cast<float>(1.0 - std::exp(-2.0 * pi * 1500.0 / sampleRate));
        const double w = std::tan(pi * 75.0 / sampleRate), norm = 1.0 / (1.0 + std::sqrt(2.0) * w + w * w);
        highPassGain = static_cast<float>(norm);
        highPassA1 = static_cast<float>(2.0 * (w * w - 1.0) * norm);
        highPassA2 = static_cast<float>((1.0 - std::sqrt(2.0) * w + w * w) * norm);
        lowPass1 = lowPass2 = highPass1 = highPass2 = 0.0f;
    }

    void process(float sample)
    {
        if (decimation > 1) {
            decimationSum += sample;
            if (++decimationCount < decimation) return;
            sample = decimationSum / static_cast<float>(decimation);
            decimationSum = 0.0f;
            decimationCount = 0;
        }

        buffer[writeIdx++] = filterInput(sample);

        if (writeIdx >= windowSize) {
            const float hz = updateGate() ? detectPitch() : 0.0f;
            if (hz > 0.0f) accept(hz);
            else reject();

            // Shift the second half of the buffer to the front to overlap the analysis
            std::memmove(buffer, buffer + halfWindow, halfWindow * sizeof(float));
            writeIdx = halfWindow;
        }
    }

    // 0 when no clear note is playing
    float getHz() const { return stableHz; }

private:
    static constexpr int windowSize = 2048, halfWindow = 1024;

    double sampleRate = 48000.0;
    float buffer[windowSize] = {};
    float difference[halfWindow + 1] = {}, normalised[halfWindow + 1] = {};
    int writeIdx = 0;
    int decimation = 1, decimationCount = 0;
    float decimationSum = 0.0f;

    float lowPassCoeff = 1.0f, lowPass1 = 0.0f, lowPass2 = 0.0f;
    float highPassGain = 1.0f, highPassA1 = 0.0f, highPassA2 = 0.0f, highPass1 = 0.0f, highPass2 = 0.0f;

    // Takes out hiss above the notes and most of the mains hum below them. Only the tuner hears this.
    float filterInput(float x)
    {
        const float y = highPassGain * x + highPass1;
        highPass1 = -2.0f * highPassGain * x - highPassA1 * y + highPass2;
        highPass2 = highPassGain * x - highPassA2 * y;

        lowPass1 += lowPassCoeff * (y - lowPass1);
        lowPass2 += lowPassCoeff * (lowPass1 - lowPass2);
        return lowPass2;
    }

    bool gateOpen = false;
    int misses = 0;
    float stableHz = 0.0f, candidateHz = 0.0f;

    // Opens at about -60 dBFS and closes at -68, so a fading note does not flicker around one threshold
    bool updateGate()
    {
        float sum = 0.0f;
        for (int i = halfWindow; i < windowSize; ++i) sum += buffer[i] * buffer[i];
        const float rms = std::sqrt(sum / halfWindow);
        gateOpen = rms > (gateOpen ? 0.0004f : 0.0010f);
        return gateOpen;
    }

    float detectPitch()
    {
        // Search range: ~60 Hz (Low B string) to ~1400 Hz (High frets)
        const int minLag = static_cast<int>(sampleRate / 1400.0);
        const int maxLag = std::min(halfWindow - 1, static_cast<int>(sampleRate / 60.0));

        float runningSum = 0.0f;
        for (int lag = 1; lag <= maxLag + 1; ++lag) {
            float sum = 0.0f;
            for (int i = 0; i < halfWindow; ++i) {
                const float d = buffer[i] - buffer[i + lag];
                sum += d * d;
            }
            difference[lag] = sum;
            runningSum += sum;
            normalised[lag] = runningSum > 0.0f ? sum * static_cast<float>(lag) / runningSum : 1.0f;
        }

        // Take the FIRST clear dip. Later dips are multiples of the period.
        int best = -1;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            if (normalised[lag] < 0.15f) {
                while (lag < maxLag && normalised[lag + 1] < normalised[lag]) ++lag;
                best = lag;
                break;
            }
        }

        // As a note fades, hum can make a multiple of its period look cleaner. If the note that was
        // already ringing still fits well, keep it.
        if (stableHz > 0.0f) {
            int current = static_cast<int>(static_cast<float>(sampleRate) / stableHz + 0.5f);
            if (current > minLag && current < maxLag && (best < 0 || best > current + current / 2)) {
                while (current > minLag && normalised[current - 1] < normalised[current]) --current;
                while (current < maxLag && normalised[current + 1] < normalised[current]) ++current;
                if (normalised[current] < 0.3f) best = current;
            }
        }
        if (best < 0) return 0.0f; // Noise, a chord or a pick attack: no confident answer

        // The period also repeats at its multiples. Measuring a later repeat divides the rounding error.
        const float period = refine(best);
        const int repeats = std::max(1, static_cast<int>(static_cast<float>(maxLag - 2) / period));
        int centre = static_cast<int>(period * static_cast<float>(repeats) + 0.5f);
        while (centre > 2 && difference[centre - 1] < difference[centre]) --centre;
        while (centre < maxLag && difference[centre + 1] < difference[centre]) ++centre;

        const float longPeriod = refine(centre) / static_cast<float>(repeats);
        const bool agrees = std::abs(longPeriod - period) < period * 0.02f && normalised[centre] < 0.2f;
        return static_cast<float>(sampleRate) / (agrees ? longPeriod : period);
    }

    // Finds the bottom of the dip between samples by fitting a parabola
    float refine(int lag) const
    {
        const float a = difference[lag - 1], b = difference[lag], c = difference[lag + 1];
        const float curve = a - 2.0f * b + c;
        const float offset = curve > 0.0f ? 0.5f * (a - c) / curve : 0.0f;
        return static_cast<float>(lag) + std::max(-0.5f, std::min(0.5f, offset));
    }

    static float centsBetween(float from, float to) { return 1200.0f * std::log2(to / from); }

    // Small changes are smoothed. A jump to another note needs two readings in a row that agree.
    void accept(float hz)
    {
        misses = 0;

        if (stableHz > 0.0f) {
            const float change = centsBetween(stableHz, hz);
            if (std::abs(change) < 70.0f) {
                stableHz *= std::exp2(0.35f * change / 1200.0f);
                candidateHz = 0.0f;
                return;
            }
        }

        if (candidateHz > 0.0f && std::abs(centsBetween(candidateHz, hz)) < 50.0f) {
            stableHz = hz;
            candidateHz = 0.0f;
        }
        else {
            candidateHz = hz;
        }
    }

    // Holds the note through a few unclear readings (about 170 ms) before letting go
    void reject()
    {
        candidateHz = 0.0f;
        if (++misses > 8) stableHz = 0.0f;
    }
};
