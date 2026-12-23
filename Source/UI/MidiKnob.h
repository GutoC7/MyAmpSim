#pragma once
#include <JuceHeader.h>
#include <memory>
#include "../PluginProcessor.h"

// KNOB WITH MIDI LEARN
// Stays in step with its parameter, and shows its MIDI controller in the corner. Right-click to learn or remove one.
class MidiKnob : public juce::Slider, private juce::Timer
{
public:
    MidiKnob(MyAmpSimAudioProcessor& p, const juce::String& id)
        : processor(p), paramID(id), param(p.apvts.getParameter(id))
    {
        setSliderStyle(juce::Slider::Rotary);
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 20);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, id, *this);
        refresh();
        startTimerHz(10); // Mappings also change from the audio thread and when a session loads
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) {
            showMidiMenu();
            return;
        }
        if (processor.isMidiLearnActive.load()) {
            processor.learnParameter(paramID);
            refresh();
        }
        juce::Slider::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseUp(e); }

    void paintOverChildren(juce::Graphics& g) override
    {
        if (shownCC < 0 && !waiting) return;

        const auto badge = getLocalBounds().toFloat().removeFromTop(15.0f).removeFromRight(waiting ? 58.0f : 42.0f).reduced(0.5f);
        g.setColour(waiting ? juce::Colours::orange : juce::Colour(20, 60, 75));
        g.fillRoundedRectangle(badge, 4.0f);
        g.setColour(waiting ? juce::Colours::black : juce::Colours::cyan);
        g.setFont(11.0f);
        g.drawText(waiting ? juce::String("Move MIDI") : "CC " + juce::String(shownCC), badge, juce::Justification::centred);
    }

    int getShownCC() const { return shownCC; }

    void refresh()
    {
        const int cc = processor.findCC(param);
        const bool isWaiting = processor.learnTarget.load() == param;
        if (cc == shownCC && isWaiting == waiting && getTooltip().isNotEmpty()) return;

        shownCC = cc;
        waiting = isWaiting;
        setTooltip(waiting ? juce::String("Move a knob or pedal on your MIDI controller")
            : cc >= 0 ? "Controlled by MIDI CC " + juce::String(cc) + ". Right-click to change or remove."
            : juce::String("Right-click to control this with MIDI"));
        repaint();
    }

private:
    MyAmpSimAudioProcessor& processor;
    juce::String paramID;
    juce::RangedAudioParameter* param;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    int shownCC = -1;
    bool waiting = false;

    void timerCallback() override { refresh(); }

    void showMidiMenu()
    {
        const int cc = processor.findCC(param);
        juce::PopupMenu menu;
        menu.addSectionHeader(param->getName(100));
        if (waiting) menu.addItem(1, "Cancel MIDI learn");
        else menu.addItem(2, "Learn MIDI controller");
        menu.addItem(3, cc >= 0 ? "Remove CC " + juce::String(cc) : juce::String("Remove MIDI controller"), cc >= 0);
        menu.addSeparator();
        menu.addItem(4, "Remove all MIDI mappings");

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
            [safeThis = juce::Component::SafePointer<MidiKnob>(this)](int choice) {
                if (safeThis == nullptr) return;
                auto& p = safeThis->processor;
                if (choice == 1) p.learnTarget.store(nullptr);
                else if (choice == 2) p.learnTarget.store(safeThis->param);
                else if (choice == 3) p.unbindParameter(safeThis->paramID);
                else if (choice == 4) p.unbindAll();
                safeThis->refresh();
            });
    }
};
