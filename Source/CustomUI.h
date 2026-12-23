#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// DRAGGABLE RACK BUTTON
// It follows the mouse itself. The editor slides the other pedals around it and decides where it lands.
class DraggableRackButton : public juce::TextButton
{
public:
    int currentSlotIndex = 0;
    int fixedPedalID = 0;
    std::function<void(juce::Point<int>)> onDragMove; // Mouse position, relative to the editor
    std::function<void()> onDragEnd;

    DraggableRackButton(const juce::String& name, int id) : juce::TextButton(name), fixedPedalID(id) {}

    void mouseDown(const juce::MouseEvent& e) override
    {
        grabPoint = e.getPosition();
        juce::TextButton::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        // A small wobble while clicking is still a click
        if (!isDragging && (!e.mods.isLeftButtonDown() || e.getDistanceFromDragStart() < 6)) return;

        isDragging = true;
        const auto mouse = e.getEventRelativeTo(getParentComponent()).getPosition();
        setTopLeftPosition(mouse - grabPoint);
        if (onDragMove) onDragMove(mouse);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!isDragging) {
            juce::TextButton::mouseUp(e);
            return;
        }

        isDragging = false;
        setState(buttonNormal); // The end of a drag is not a click
        if (onDragEnd) onDragEnd();
    }

private:
    juce::Point<int> grabPoint;
    bool isDragging = false;
};

// TUNER
// Dots show how far off the note is, and the arrow shows which way to turn the peg.
class TunerDisplay : public juce::Component
{
public:
    TunerDisplay() { setInterceptsMouseClicks(false, false); }

    // Called 30 times a second with the detected pitch (0 = none) and the raw input level
    void update(float hz, float inputPeak)
    {
        level = juce::jmax(inputPeak, level * 0.93f); // Falls slowly enough to read

        if (hz > 0.0f) {
            const float exactNote = 69.0f + 12.0f * std::log2(hz / 440.0f);

            // Stay on the current note until the pitch is clearly closer to another one
            if (note < 0 || std::abs(exactNote - (float)note) > 0.6f) {
                note = juce::roundToInt(exactNote);
                cents = (exactNote - (float)note) * 100.0f;
                inTune = false;
            }
            cents += ((exactNote - (float)note) * 100.0f - cents) * 0.25f;
            shownHz = hz;
            inTune = std::abs(cents) < (inTune ? 5.0f : 3.0f);
            framesSinceNote = 0;
        }
        else if (note >= 0 && ++framesSinceNote > 45) { // Keep the last reading for 1.5 seconds
            note = -1;
            inTune = false;
        }
        repaint();
    }

    int getNote() const { return note; }
    float getCents() const { return cents; }
    bool isInTune() const { return inTune; }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.85f));
        g.fillRoundedRectangle(area, 5.0f);
        g.setColour(juce::Colours::limegreen.withAlpha(0.5f));
        g.drawRoundedRectangle(area, 5.0f, 2.0f);
        area.reduce(6.0f, 4.0f);

        const bool hasNote = note >= 0;
        const auto colour = !hasNote ? juce::Colours::grey
            : inTune ? juce::Colours::limegreen
            : std::abs(cents) < 15.0f ? juce::Colours::yellow : juce::Colours::orangered;
        const float fade = framesSinceNote > 0 ? 0.5f : 1.0f; // Dimmed while holding the last note

        // 1. Note name, with an arrow on the side the pitch has to move from
        auto top = area.removeFromTop(34.0f);
        g.setColour(colour.withAlpha(fade));
        g.setFont(30.0f);
        g.drawText(hasNote ? juce::MidiMessage::getMidiNoteName(note, true, true, 4) : juce::String("--"), top, juce::Justification::centred);

        if (hasNote && !inTune) {
            const bool flat = cents < 0.0f;
            const auto box = (flat ? top.removeFromLeft(20.0f) : top.removeFromRight(20.0f)).withSizeKeepingCentre(16.0f, 18.0f);
            juce::Path arrow;
            if (flat) arrow.addTriangle(box.getBottomLeft(), box.getBottomRight(), { box.getCentreX(), box.getY() });
            else arrow.addTriangle(box.getTopLeft(), box.getTopRight(), { box.getCentreX(), box.getBottom() });
            g.fillPath(arrow);
        }

        // 2. Eleven dots, 10 cents apart. The middle one is in tune.
        auto dots = area.removeFromTop(16.0f);
        const int lit = !hasNote ? -1 : inTune ? 5 : juce::jlimit(0, 10, 5 + juce::roundToInt(cents / 10.0f));
        for (int i = 0; i < 11; ++i) {
            const float size = i == lit ? 10.0f : (i == 5 ? 7.0f : 4.0f);
            const auto dot = juce::Rectangle<float>(size, size).withCentre({ dots.getX() + dots.getWidth() * ((float)i + 0.5f) / 11.0f, dots.getCentreY() });
            g.setColour(i == lit ? colour.withAlpha(fade) : juce::Colours::white.withAlpha(0.25f));
            g.fillEllipse(dot);
        }

        // 3. What to do
        g.setFont(13.0f);
        g.setColour(colour.withAlpha(fade));
        const auto offset = juce::String(cents > 0.0f ? "+" : "") + juce::String(juce::roundToInt(cents)) + " ct";
        g.drawText(!hasNote ? juce::String("Play one string")
            : inTune ? "In tune  " + juce::String(shownHz, 1) + " Hz"
            : (cents < 0.0f ? "Tune up  " : "Tune down  ") + offset,
            area.removeFromTop(17.0f), juce::Justification::centred);

        // 4. Input level, so a weak signal is easy to spot
        const float db = juce::Decibels::gainToDecibels(level, -99.0f);
        const bool weak = db > -60.0f && db < -36.0f;
        g.setFont(12.0f);
        g.setColour(weak ? juce::Colours::orange : juce::Colours::lightgrey.withAlpha(0.8f));
        g.drawText(db <= -98.0f ? juce::String("No input") : "Input " + juce::String(juce::roundToInt(db)) + " dB" + (weak ? ", weak" : ""),
            area, juce::Justification::centred);
    }

private:
    int note = -1, framesSinceNote = 0;
    float cents = 0.0f, shownHz = 0.0f, level = 0.0f;
    bool inTune = false;
};

// CUSTOM 3D GRAPHICS ENGINE
class CustomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CustomLookAndFeel()
    {
        // Make the text box beneath the knob transparent with white text
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
        float sliderPos, const float rotaryStartAngle,
        const float rotaryEndAngle, juce::Slider& slider) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 4.0f;
        auto centreX = (float)x + (float)width * 0.5f;
        auto centreY = (float)y + (float)height * 0.5f;
        auto rx = centreX - radius;
        auto ry = centreY - radius;
        auto rw = radius * 2.0f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // 1. Drop Shadow
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillEllipse(rx + 2.0f, ry + 4.0f, rw, rw);

        // 2. Metallic Base Ring 
        juce::ColourGradient baseGrad(juce::Colour(180, 180, 180), centreX, ry,
            juce::Colour(60, 60, 60), centreX, ry + rw, false);
        g.setGradientFill(baseGrad);
        g.fillEllipse(rx, ry, rw, rw);

        // 3. Dark Rubber Grip 
        auto gripRadius = radius - 3.0f;
        juce::ColourGradient gripGrad(juce::Colour(40, 40, 40), centreX, centreY - gripRadius,
            juce::Colour(10, 10, 10), centreX, centreY + gripRadius, false);
        g.setGradientFill(gripGrad);
        g.fillEllipse(centreX - gripRadius, centreY - gripRadius, gripRadius * 2.0f, gripRadius * 2.0f);

        // 4. Glowing Cyan Indicator Line
        juce::Path p;
        auto pointerLength = radius * 0.55f;
        auto pointerThickness = 3.0f;
        p.addRoundedRectangle(-pointerThickness * 0.5f, -radius + 5.0f, pointerThickness, pointerLength, 1.5f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));

        g.setColour(juce::Colours::cyan);
        g.fillPath(p);

        // 5. LED Bloom/Glow on the tip
        g.setColour(juce::Colours::cyan.withAlpha(0.4f));
        g.fillEllipse(centreX + std::sin(angle) * (radius - 9.0f) - 4.0f,
            centreY - std::cos(angle) * (radius - 9.0f) - 4.0f, 8.0f, 8.0f);
    }
};

// KNOB WITH MIDI LEARN
// Shows its MIDI controller in the corner. Right-click to learn or remove one.
class MidiKnob : public juce::Slider, private juce::Timer
{
public:
    MidiKnob(MyAmpSimAudioProcessor& p, const juce::String& id)
        : processor(p), paramID(id), param(p.apvts.getParameter(id))
    {
        setSliderStyle(juce::Slider::Rotary);
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 20);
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

// DYNAMIC UI FACTORY COMPONENT
class PedalUIBlock : public juce::Component
{
public:
    PedalUIBlock(MyAmpSimAudioProcessor& p,
        const juce::StringArray& sIDs,
        const juce::String& cID = "",
        const juce::StringArray& comboItems = {})
        : processor(p), sliderIDs(sIDs), comboID(cID)
    {
        // 1. Generate Sliders dynamically
        for (auto& id : sliderIDs) {
            auto* slider = new MidiKnob(processor, id);
            addAndMakeVisible(slider);
            sliders.add(slider);

            // Attach securely to the audio processor database
            sliderAttachments.add(new juce::AudioProcessorValueTreeState::SliderAttachment(processor.apvts, id, *slider));
        }

        // 2. Generate ComboBox dynamically (if a comboID was provided)
        if (comboID.isNotEmpty()) {
            comboBox.addItemList(comboItems, 1);
            addAndMakeVisible(comboBox);
            comboAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, comboID, comboBox);
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(5);

        // 1. Enclosure Drop Shadow
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        // 2. Dark Metallic Chassis 
        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0,
            juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);

        // 3. Inner Chrome Lip
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));

        // Edge Case: Cabinet Simulator
        if (sliderIDs.isEmpty() && comboID.isEmpty()) {
            g.drawText("Cabinet IR Loaded. No parameters to edit.", 20, 20, getWidth() - 40, 20, juce::Justification::centredLeft);
            return;
        }

        // 4. Draw Labels (DYNAMICALLY SPACED)
        int numItems = sliderIDs.size() + (comboID.isNotEmpty() ? 1 : 0);
        if (numItems > 0) {
            int itemWidth = getWidth() / numItems;
            int x = 0;

            for (auto& id : sliderIDs) {
                juce::String name = processor.apvts.getParameter(id)->getName(100);
                g.drawText(name, x, 15, itemWidth, 20, juce::Justification::centred);
                x += itemWidth;
            }
            if (comboID.isNotEmpty()) {
                juce::String name = processor.apvts.getParameter(comboID)->getName(100);
                g.drawText(name, x, 15, itemWidth, 20, juce::Justification::centred);
            }
        }
    }

    void resized() override
    {
        int numItems = sliders.size() + (comboID.isNotEmpty() ? 1 : 0);
        if (numItems == 0) return;

        int itemWidth = getWidth() / numItems;

        // Dynamically scale the knob size based on the window, but cap it at 120px
        int knobSize = juce::jmin(itemWidth - 20, getHeight() - 60);
        knobSize = juce::jmin(knobSize, 120);

        // Center the knobs vertically inside the chassis
        int yOffset = 35 + (getHeight() - 40 - knobSize) / 2;

        int x = 0;
        for (auto* slider : sliders) {
            slider->setBounds(x + (itemWidth - knobSize) / 2, yOffset, knobSize, knobSize);
            x += itemWidth;
        }

        if (comboID.isNotEmpty()) {
            comboBox.setBounds(x + (itemWidth - 100) / 2, yOffset + (knobSize / 2) - 15, 100, 30);
        }
    }

private:
    MyAmpSimAudioProcessor& processor;
    juce::StringArray sliderIDs;
    juce::String comboID;

    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachments;

    juce::ComboBox comboBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment;
};

// CUSTOM CABINET UI BLOCK
class CabinetUIBlock : public juce::Component
{
public:
    CabinetUIBlock(MyAmpSimAudioProcessor& p) : processor(p)
    {
        // 1. The Custom User File Button
        addAndMakeVisible(btnLoadIR);
        btnLoadIR.setButtonText("LOAD CUSTOM .WAV");
        btnLoadIR.setColour(juce::TextButton::buttonColourId, juce::Colours::darkorange);

        btnLoadIR.onClick = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Select IR (.wav)", juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.wav");
            fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    if (fc.getResult().existsAsFile()) {
                        processor.loadCabinetIR(fc.getResult());
                        refresh();
                    }
                });
            };

        // 2. The Built-in Factory Dropdown
        addAndMakeVisible(factorySelector);
        factorySelector.setTextWhenNothingSelected("Select Factory Cabinet...");

        // DYNAMIC UI: Automatically populate the menu using the embedded filenames
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i) {
            // JUCE ComboBox IDs must start at 1, so we use i + 1
            factorySelector.addItem(BinaryData::originalFilenames[i], i + 1);
        }

        factorySelector.onChange = [this] {
            // Convert the ComboBox ID (starts at 1) back to the Array Index (starts at 0)
            processor.loadBuiltInIR(factorySelector.getSelectedId() - 1);
            refresh();
            };

        refresh();
    }

    // Shows the cabinet the audio engine is really using
    void refresh()
    {
        shownVersion = processor.cabinetVersion.load();
        const auto cabinet = processor.getCabinetInfo();
        using Source = MyAmpSimAudioProcessor::CabinetSource;

        factorySelector.setSelectedId(cabinet.source == Source::factory ? MyAmpSimAudioProcessor::findFactoryCabinet(cabinet.name) + 1 : 0,
            juce::dontSendNotification);

        // Taken apart by hand, because the path may come from another operating system
        const auto fileName = cabinet.name.fromLastOccurrenceOf("/", false, false).fromLastOccurrenceOf("\\", false, false);
        if (cabinet.source == Source::none) irName = "No cabinet loaded (sound passes through)";
        else if (cabinet.missing) irName = "File not found: " + fileName;
        else irName = (cabinet.source == Source::factory ? "Loaded: Factory: " : "Loaded: ") + fileName;
        repaint();
    }

    void refreshIfChanged()
    {
        if (shownVersion != processor.cabinetVersion.load()) refresh();
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(5);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0, juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(18.0f, juce::Font::bold));
        g.drawText("Cabinet Impulse Response", 20, 20, 300, 30, juce::Justification::centredLeft);

        g.setFont(juce::Font(14.0f, juce::Font::italic));
        g.setColour(juce::Colours::cyan);
        g.drawText(irName, 20, 60, getWidth() - 40, 30, juce::Justification::centredLeft);
    }

    void resized() override
    {
        factorySelector.setBounds(20, 100, 250, 30);
        btnLoadIR.setBounds(400, 95, 160, 40);
    }

private:
    juce::TextButton btnLoadIR;
    juce::ComboBox factorySelector;
    juce::String irName;
    std::unique_ptr<juce::FileChooser> fileChooser;
    MyAmpSimAudioProcessor& processor;
    int shownVersion = 0;
};

// CUSTOM LOOPER UI BLOCK
class LooperUIBlock : public juce::Component, public juce::Timer
{
public:
    LooperUIBlock(MyAmpSimAudioProcessor& p) : apvts(p.apvts), levelKnob(p, "loop_level")
    {
        // 1. Setup Custom Transport Buttons
        setupButton(btnStop, "STOP", juce::Colours::darkgrey);
        setupButton(btnRec, "REC", juce::Colours::darkred);
        setupButton(btnPlay, "PLAY", juce::Colours::darkgreen);
        setupButton(btnDub, "DUB", juce::Colours::orange);

        // 2. Setup Loop Volume Knob
        addAndMakeVisible(levelKnob);
        levelAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "loop_level", levelKnob);

        startTimerHz(15); // Start the LED checking timer
    }

    void setupButton(juce::TextButton& btn, const juce::String& text, juce::Colour baseColor)
    {
        btn.setButtonText(text);
        btn.setColour(juce::TextButton::buttonColourId, baseColor.withAlpha(0.3f)); // Dim when off
        addAndMakeVisible(btn);

        // When clicked, safely write the new state integer into the APVTS database
        btn.onClick = [this, &btn, text] {
            int stateVal = 0;
            if (text == "REC") stateVal = 1;
            else if (text == "PLAY") stateVal = 2;
            else if (text == "DUB") stateVal = 3;

            // Convert the integer (0-3) into the 0.0-1.0 float format the DAW expects
            if (auto* p = apvts.getParameter("loop_state")) {
                p->setValueNotifyingHost(p->convertTo0to1((float)stateVal));
            }
            };
    }

    void timerCallback() override
    {
        // Read the current state from the Audio Thread
        int currentState = static_cast<int>(apvts.getRawParameterValue("loop_state")->load());

        // 1. Reset all buttons to dim background with WHITE text
        btnStop.setColour(juce::TextButton::buttonColourId, juce::Colours::darkgrey.withAlpha(0.3f));
        btnStop.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnRec.setColour(juce::TextButton::buttonColourId, juce::Colours::darkred.withAlpha(0.3f));
        btnRec.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnPlay.setColour(juce::TextButton::buttonColourId, juce::Colours::darkgreen.withAlpha(0.3f));
        btnPlay.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnDub.setColour(juce::TextButton::buttonColourId, juce::Colours::orange.withAlpha(0.3f));
        btnDub.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        // 2. Illuminate active state
        if (currentState == 0) {
            btnStop.setColour(juce::TextButton::buttonColourId, juce::Colours::white);
            btnStop.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 1) {
            btnRec.setColour(juce::TextButton::buttonColourId, juce::Colours::red);
            btnRec.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 2) {
            btnPlay.setColour(juce::TextButton::buttonColourId, juce::Colours::limegreen);
            btnPlay.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 3) {
            btnDub.setColour(juce::TextButton::buttonColourId, juce::Colours::yellow);
            btnDub.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
    }

    void paint(juce::Graphics& g) override
    {
        // Draw the exact same physical pedal chassis as the standard blocks
        auto area = getLocalBounds().reduced(5);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0,
            juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);

        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        g.drawText("Loop Vol", 430, 10, 100, 20, juce::Justification::centred);
    }

    void resized() override
    {
        // Draw big hardware transport buttons
        btnStop.setBounds(20, 40, 80, 60);
        btnRec.setBounds(110, 40, 80, 60);
        btnPlay.setBounds(200, 40, 80, 60);
        btnDub.setBounds(290, 40, 80, 60);

        levelKnob.setBounds(430, 30, 100, 100);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::TextButton btnStop, btnRec, btnPlay, btnDub;
    MidiKnob levelKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAttach;
};

// PRESET DRAWER (SLIDE-OUT BROWSER)
class PresetDrawer : public juce::Component, public juce::ListBoxModel
{
public:
    PresetDrawer(juce::File directory, std::function<void(const juce::File&)> onLoadFile)
        : presetDir(directory), loadCallback(onLoadFile)
    {
        addAndMakeVisible(presetList);
        presetList.setModel(this);
        presetList.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        presetList.setRowHeight(35);

        refreshPresets();
    }

    void refreshPresets()
    {
        // Scan the directory for all .xml files and populate the array
        presetFiles = presetDir.findChildFiles(juce::File::findFiles, false, "*.xml");
        presetList.updateContent();
    }

    // --- ListBoxModel Overrides ---
    int getNumRows() override { return presetFiles.size(); }

    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override
    {
        if (rowIsSelected) g.fillAll(juce::Colours::dodgerblue.withAlpha(0.4f));

        g.setColour(juce::Colours::white);
        g.setFont(16.0f);

        // Draw the filename without the .xml extension
        juce::String presetName = presetFiles[rowNumber].getFileNameWithoutExtension();
        g.drawText(presetName, 15, 0, width - 20, height, juce::Justification::centredLeft, true);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
    {
        if (loadCallback) {
            loadCallback(presetFiles[row]); // Silently load the preset!
        }
    }

    void paint(juce::Graphics& g) override
    {
        // Draw a dark, semi-transparent glass panel background
        g.fillAll(juce::Colours::black.withAlpha(0.85f));
        g.setColour(juce::Colours::darkgrey);
        g.drawRect(getLocalBounds(), 2.0f);

        g.setColour(juce::Colours::cyan);
        g.setFont(juce::Font(20.0f, juce::Font::bold));
        g.drawText("PRESET LIBRARY", 0, 10, getWidth(), 30, juce::Justification::centred);
        g.drawLine(20, 45, getWidth() - 20, 45, 1.0f);
    }

    void resized() override
    {
        presetList.setBounds(10, 55, getWidth() - 20, getHeight() - 65);
    }

private:
    juce::ListBox presetList;
    juce::File presetDir;
    juce::Array<juce::File> presetFiles;
    std::function<void(const juce::File&)> loadCallback;
};

// CUSTOM EQ UI BLOCK (FFT + OSCILLOSCOPE)
class EqUIBlock : public juce::Component, public juce::Timer
{
public:
    EqUIBlock(MyAmpSimAudioProcessor& p) : processor(p)
    {
        juce::StringArray ids = { "eq_low", "eq_mid", "eq_high" };
        for (auto& id : ids) {
            auto* slider = new MidiKnob(processor, id);
            addAndMakeVisible(slider);
            sliders.add(slider);
            sliderAttachments.add(new juce::AudioProcessorValueTreeState::SliderAttachment(processor.apvts, id, *slider));
        }
        startTimerHz(30); // 30 FPS Graphics
    }

    void timerCallback() override
    {
        if (processor.nextFFTBlockReady.load(std::memory_order_acquire)) {
            drawNextFrameOfSpectrum();
            processor.nextFFTBlockReady.store(false, std::memory_order_release);
            repaint();
        }
    }

    void drawNextFrameOfSpectrum()
    {
        auto bounds = getLocalBounds().reduced(5);
        juce::Rectangle<float> screenBounds(20.0f, 20.0f, (float)bounds.getWidth() - 40.0f, (float)bounds.getHeight() - 110.0f);

        // Split the screen 
        juce::Rectangle<float> fftBounds = screenBounds.removeFromTop(screenBounds.getHeight() * 0.5f);
        juce::Rectangle<float> waveBounds = screenBounds;

        // --- 1. BUILD THE TIME-DOMAIN OSCILLOSCOPE WAVE ---
        juce::Path newWavePath;
        bool firstWave = true;
        for (int i = 0; i < processor.fftSize; ++i) {
            float x = waveBounds.getX() + ((float)i / (float)processor.fftSize) * waveBounds.getWidth();
            // Raw audio ranges from -1.0 to 1.0. Map it to the screen height.
            float y = juce::jmap(processor.waveData[i], -1.2f, 1.2f, waveBounds.getBottom(), waveBounds.getY());
            y = juce::jlimit(waveBounds.getY(), waveBounds.getBottom(), y); // Prevent clipping outside the glass

            if (firstWave) {
                newWavePath.startNewSubPath(x, y);
                firstWave = false;
            }
            else {
                newWavePath.lineTo(x, y);
            }
        }
        wavePath = newWavePath;

        // --- 2. BUILD THE FREQUENCY-DOMAIN FFT GRAPH ---
        processor.window.multiplyWithWindowingTable(processor.fftData, processor.fftSize);
        processor.forwardFFT.performFrequencyOnlyForwardTransform(processor.fftData);

        juce::Path newFftPath;
        int numBins = processor.fftSize / 2;
        bool firstFft = true;
        const double hostRate = processor.getSampleRate();
        const float sampleRate = hostRate > 0.0 ? (float)hostRate : 48000.0f; // 0 until the host starts audio
        float minFreq = sampleRate / (float)processor.fftSize;
        float maxFreq = juce::jmin(20000.0f, sampleRate * 0.5f);

        for (int i = 1; i < numBins; ++i)
        {
            float freq = (i * sampleRate) / (float)processor.fftSize;
            if (freq > maxFreq) break;
            if (freq < minFreq) continue;

            float logX = (std::log10(freq) - std::log10(minFreq)) / (std::log10(maxFreq) - std::log10(minFreq));
            float xPos = fftBounds.getX() + (logX * fftBounds.getWidth());

            float level = juce::Decibels::gainToDecibels(processor.fftData[i]) - juce::Decibels::gainToDecibels((float)processor.fftSize);
            float yPos = juce::jmap(level, -80.0f, 0.0f, fftBounds.getBottom(), fftBounds.getY());
            yPos = juce::jlimit(fftBounds.getY(), fftBounds.getBottom(), yPos);

            if (firstFft) {
                newFftPath.startNewSubPath(xPos, yPos);
                firstFft = false;
            }
            else {
                newFftPath.lineTo(xPos, yPos);
            }
        }
        fftPath = newFftPath;
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(5);

        // Hardware Chassis 
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);
        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0, juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        // Draw the Glass Screen
        juce::Rectangle<float> screenBounds(20.0f, 20.0f, (float)area.getWidth() - 40.0f, (float)area.getHeight() - 110.0f);
        g.setColour(juce::Colours::black);
        g.fillRoundedRectangle(screenBounds, 5.0f);
        g.setColour(juce::Colours::cyan.withAlpha(0.3f));
        g.drawRoundedRectangle(screenBounds, 5.0f, 2.0f);

        // Draw UI Grid Lines inside the screen
        float splitY = screenBounds.getY() + screenBounds.getHeight() * 0.5f;
        g.setColour(juce::Colours::cyan.withAlpha(0.4f));
        g.drawLine(screenBounds.getX(), splitY, screenBounds.getRight(), splitY, 1.0f); // Divider

        g.setColour(juce::Colours::limegreen.withAlpha(0.8f));
        float centerWaveY = splitY + (screenBounds.getBottom() - splitY) * 0.5f;
        g.drawLine(screenBounds.getX(), centerWaveY, screenBounds.getRight(), centerWaveY, 1.0f); // Zero-crossing

        // --- DRAW THE LIVE GRAPHS ---
        g.setColour(juce::Colours::cyan);
        g.strokePath(fftPath, juce::PathStrokeType(2.0f));

        g.setColour(juce::Colours::limegreen); // Contrast color for the time-domain wave
        g.strokePath(wavePath, juce::PathStrokeType(1.5f));

        // Draw Parameter Labels
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        int itemWidth = getWidth() / 3;
        juce::StringArray labels = { "Low", "Mid", "High" };
        for (int i = 0; i < 3; ++i) {
            g.drawText(labels[i], i * itemWidth, getHeight() - 85, itemWidth, 20, juce::Justification::centred);
        }
    }

    void resized() override
    {
        int itemWidth = getWidth() / 3;
        int knobSize = juce::jmin(itemWidth - 20, 60);
        int yOffset = getHeight() - 65;

        for (int i = 0; i < 3; ++i) {
            // Wider than the knob itself, so the MIDI badge sits beside it
            const int width = juce::jmin(itemWidth - 20, knobSize + 110);
            sliders[i]->setBounds(i * itemWidth + (itemWidth - width) / 2, yOffset, width, knobSize);
        }
    }

private:
    MyAmpSimAudioProcessor& processor;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachments;
    juce::Path fftPath;
    juce::Path wavePath; 
};
