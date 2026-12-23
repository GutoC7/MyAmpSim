#pragma once
#include <JuceHeader.h>
#include <cmath>
#include "../PluginProcessor.h"
#include "MidiKnob.h"
#include "PedalChassis.h"

// CUSTOM EQ UI BLOCK (FFT + OSCILLOSCOPE)
class EqUIBlock : public juce::Component, private juce::Timer
{
public:
    explicit EqUIBlock(MyAmpSimAudioProcessor& p) : processor(p)
    {
        for (auto* id : { "eq_low", "eq_mid", "eq_high" })
            addAndMakeVisible(knobs.add(new MidiKnob(processor, id)));
        startTimerHz(30); // 30 FPS Graphics
    }

    void paint(juce::Graphics& g) override
    {
        paintPedalChassis(g, *this);

        // Draw the Glass Screen
        const auto screen = getScreenArea();
        g.setColour(juce::Colours::black);
        g.fillRoundedRectangle(screen, 5.0f);
        g.setColour(juce::Colours::cyan.withAlpha(0.3f));
        g.drawRoundedRectangle(screen, 5.0f, 2.0f);

        // Draw UI Grid Lines inside the screen
        const float splitY = screen.getCentreY();
        g.setColour(juce::Colours::cyan.withAlpha(0.4f));
        g.drawLine(screen.getX(), splitY, screen.getRight(), splitY, 1.0f); // Divider

        const float zeroY = splitY + (screen.getBottom() - splitY) * 0.5f;
        g.setColour(juce::Colours::limegreen.withAlpha(0.8f));
        g.drawLine(screen.getX(), zeroY, screen.getRight(), zeroY, 1.0f); // Zero-crossing

        // --- DRAW THE LIVE GRAPHS ---
        g.setColour(juce::Colours::cyan);
        g.strokePath(spectrumPath, juce::PathStrokeType(2.0f));

        g.setColour(juce::Colours::limegreen); // Contrast color for the time-domain wave
        g.strokePath(wavePath, juce::PathStrokeType(1.5f));

        // Draw Parameter Labels
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        const int itemWidth = getWidth() / 3;
        const char* labels[] = { "Low", "Mid", "High" };
        for (int i = 0; i < 3; ++i)
            g.drawText(labels[i], i * itemWidth, getHeight() - 85, itemWidth, 20, juce::Justification::centred);
    }

    void resized() override
    {
        const int itemWidth = getWidth() / 3;
        const int knobSize = juce::jmin(itemWidth - 20, 60);
        const int width = juce::jmin(itemWidth - 20, knobSize + 110); // Wider than the knob itself, so the MIDI badge sits beside it

        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds(i * itemWidth + (itemWidth - width) / 2, getHeight() - 65, width, knobSize);
    }

private:
    static constexpr int fftSize = MyAmpSimAudioProcessor::fftSize;

    void timerCallback() override
    {
        // While another pedal is shown there is nothing to draw
        if (!isVisible() || !processor.nextFFTBlockReady.load(std::memory_order_acquire)) return;

        const auto screen = getScreenArea();
        buildSpectrumPath(screen.withBottom(screen.getCentreY()));
        buildWavePath(screen.withTop(screen.getCentreY()));
        processor.nextFFTBlockReady.store(false, std::memory_order_release); // Ask the audio thread for the next block
        repaint();
    }

    juce::Rectangle<float> getScreenArea() const
    {
        return { 20.0f, 20.0f, (float)getWidth() - 50.0f, (float)getHeight() - 120.0f };
    }

    // The raw audio over time
    void buildWavePath(juce::Rectangle<float> area)
    {
        wavePath.clear();
        for (int i = 0; i < fftSize; ++i) {
            const float x = area.getX() + ((float)i / (float)fftSize) * area.getWidth();
            const float y = juce::jmap(processor.waveData[i], -1.2f, 1.2f, area.getBottom(), area.getY());
            addPoint(wavePath, area, x, y, i == 0);
        }
    }

    // How loud each frequency is, from low to high on a logarithmic scale
    void buildSpectrumPath(juce::Rectangle<float> area)
    {
        processor.window.multiplyWithWindowingTable(processor.fftData, fftSize);
        processor.forwardFFT.performFrequencyOnlyForwardTransform(processor.fftData);

        const double hostRate = processor.getSampleRate();
        const float sampleRate = hostRate > 0.0 ? (float)hostRate : 48000.0f; // 0 until the host starts audio
        const float binWidth = sampleRate / (float)fftSize; // In Hz
        const float maxFreq = juce::jmin(20000.0f, sampleRate * 0.5f);
        const float numDecades = std::log10(maxFreq / binWidth);
        const float fullScale = juce::Decibels::gainToDecibels((float)fftSize);

        spectrumPath.clear();
        for (int bin = 1; bin < fftSize / 2 && (float)bin * binWidth <= maxFreq; ++bin) {
            const float x = area.getX() + (std::log10((float)bin) / numDecades) * area.getWidth();
            const float level = juce::Decibels::gainToDecibels(processor.fftData[bin]) - fullScale;
            addPoint(spectrumPath, area, x, juce::jmap(level, -80.0f, 0.0f, area.getBottom(), area.getY()), bin == 1);
        }
    }

    // Keeps the line inside the glass
    static void addPoint(juce::Path& path, juce::Rectangle<float> area, float x, float y, bool isFirst)
    {
        y = juce::jlimit(area.getY(), area.getBottom(), y);
        if (isFirst) path.startNewSubPath(x, y);
        else path.lineTo(x, y);
    }

    MyAmpSimAudioProcessor& processor;
    juce::OwnedArray<MidiKnob> knobs;
    juce::Path spectrumPath, wavePath;
};
