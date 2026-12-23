#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "CustomUI.h"

// THE MAIN EDITOR
class MyAmpSimEditor : public juce::AudioProcessorEditor, public juce::Timer
{
public:
    MyAmpSimEditor(MyAmpSimAudioProcessor& p) : AudioProcessorEditor(&p), audioProcessor(p)
    {
        setSize(1000, 380);

        setResizable(true, true);
        setResizeLimits(1000, 380, 3000, 1600);

        setLookAndFeel(&customLaf);

        // SETUP BACKGROUND LOADER
        addAndMakeVisible(btnBg);
        btnBg.setColour(juce::TextButton::buttonColourId, juce::Colours::darkslateblue);
        btnBg.setTooltip("Load Custom Background");

        // SETUP BACKGROUND CLEAR BUTTON
        addChildComponent(btnClearBg); // addChildComponent keeps it hidden by default
        btnClearBg.setColour(juce::TextButton::buttonColourId, juce::Colours::darkred);
        btnClearBg.setTooltip("Clear Background");

        btnClearBg.onClick = [this] {
            backgroundImage = juce::Image(); // Nullify the image
            btnClearBg.setVisible(false);    // Hide the button again
            repaint();
            };

        btnBg.onClick = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Select Background", juce::File::getSpecialLocation(juce::File::userPicturesDirectory), "*.jpg;*.jpeg;*.png");
            fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    if (fc.getResult().existsAsFile()) {
                        backgroundImage = juce::ImageCache::getFromFile(fc.getResult());
                        btnClearBg.setVisible(true); // Reveal the clear button
                        repaint();
                    }
                });
            };

        // 1. SETUP TOP RACK BUTTONS
        juce::StringArray pedalNames = {
            "Gate", "Comp", "Boost", "Dist", "EQ", "Pitch", "Oct", "Cab",
            "Wah", "Phas", "Flng", "Trem", "Cho", "Dly", "Rvb", "Acoust", "Synth", "Loop", "Crush", "Ring"
        };

        for (int i = 0; i < 20; ++i) {
            auto* btn = new DraggableRackButton(pedalNames[i], i);
            btn->currentSlotIndex = i; // Initially the slot matches ID

            // Show its parameters when clicked
            btn->onClick = [this, btn] {
                currentSelectedPedalID = btn->fixedPedalID;
                updateVisibilities();
                repaint();
                };

            // Make room for the pedal while it is dragged, and move it when it is dropped
            btn->onDragMove = [this, btn](juce::Point<int> mouse) { dragPedal(*btn, mouse); };
            btn->onDragEnd = [this] { dropPedal(); };

            addAndMakeVisible(btn);
            rackButtons.add(btn);
        }

        // 2. SETUP GLOBAL UI CONTROLS
        bypassToggle.setButtonText("PEDAL OFF");
        addAndMakeVisible(bypassToggle);

        tunerToggle.setButtonText("SHOW TUNER");
        tunerToggle.onClick = [this] { tunerDisplay.setVisible(tunerToggle.getToggleState()); };
        addAndMakeVisible(tunerToggle);
        addChildComponent(tunerDisplay);

        btnMidiLearn.setButtonText("MIDI LEARN");
        btnMidiLearn.onClick = [this] {
            audioProcessor.isMidiLearnActive.store(btnMidiLearn.getToggleState());
            };
        addAndMakeVisible(btnMidiLearn);

        stereoToggle.setButtonText("STEREO IN");
        stereoToggle.setTooltip("Off: input 1 feeds both sides. On: keep inputs 1 and 2 as left and right.");
        addAndMakeVisible(stereoToggle);
        stereoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "input_mode", stereoToggle);

        killAllButton.setButtonText("RESET ALL SETTINGS");
        killAllButton.setColour(juce::TextButton::buttonColourId, juce::Colours::darkred);
        killAllButton.onClick = [this] {
            for (auto* param : audioProcessor.getParameters()) {
                if (auto* rangedParam = dynamic_cast<juce::RangedAudioParameter*>(param))
                    rangedParam->setValueNotifyingHost(rangedParam->getDefaultValue());
            }
            };
        addAndMakeVisible(killAllButton);

        // --- PRESET DRAWER SETUP ---
        addAndMakeVisible(btnTogglePresets);
        btnTogglePresets.setColour(juce::TextButton::buttonColourId, juce::Colours::dodgerblue.withAlpha(0.5f));
        btnTogglePresets.onClick = [this] {
            // Toggle the target position on or off screen
            targetDrawerX = (targetDrawerX < 0.0f) ? 0.0f : -250.0f;
            if (targetDrawerX == 0.0f){
                presetDrawer->refreshPresets(); // Scan for new files when opened
                presetDrawer->toFront(false);
            }
        };

        presetDrawer = std::make_unique<PresetDrawer>(audioProcessor.presetDirectory,
            [this](const juce::File& f) {
                loadPreset(f);

                // Close the drawer
                targetDrawerX = -250.0f;
            });

        // Add the drawer last so it always draws ON TOP of the pedals
        addChildComponent(presetDrawer.get());
        presetDrawer->setVisible(true);

        // --- SAVE PRESET ---
        addAndMakeVisible(btnSave);
        btnSave.setColour(juce::TextButton::buttonColourId, juce::Colours::darkorange);
        btnSave.onClick = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Save Preset", juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.xml");

            fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    juce::File file = fc.getResult();
                    if (file != juce::File{}) {
                        audioProcessor.savePreset(file);
                    }
                });
            };

        // --- LOAD PRESET ---
        addAndMakeVisible(btnLoad);
        btnLoad.setColour(juce::TextButton::buttonColourId, juce::Colours::darkorange);
        btnLoad.onClick = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Load Preset", juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.xml");

            fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    juce::File file = fc.getResult();
                    if (file.existsAsFile()) loadPreset(file);
                });
            };

        // Setup Master Vol
        masterVol.setSliderStyle(juce::Slider::Rotary);
        masterVol.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 20);
        addAndMakeVisible(masterVol);
        volAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "master_vol", masterVol);

        // 3. GENERATE PEDAL BLOCKS USING THE FACTORY
        pedalBlocks.add(new PedalUIBlock(p, { "ng_thresh", "ng_ratio", "ng_att", "ng_rel" }));
        pedalBlocks.add(new PedalUIBlock(p, { "cmp_thresh", "cmp_ratio", "cmp_att", "cmp_rel" }));
        pedalBlocks.add(new PedalUIBlock(p, { "bst_gain" }));
        pedalBlocks.add(new PedalUIBlock(p, { "drive" }, "dist_type", { "Tube", "Overdrive", "Fuzz" }));
        pedalBlocks.add(new EqUIBlock(p)); // Passes the DSP Audio Engine reference for FFT processing
        pedalBlocks.add(new PedalUIBlock(p, { "ps_semi", "ps_mix" }));
        pedalBlocks.add(new PedalUIBlock(p, { "oct_semi", "oct_mix" }));
        cabinetBlock = new CabinetUIBlock(p);
        pedalBlocks.add(cabinetBlock);
        pedalBlocks.add(new PedalUIBlock(p, { "wah_rate", "wah_depth", "wah_q" }));
        pedalBlocks.add(new PedalUIBlock(p, { "phs_rate", "phs_depth", "phs_freq", "phs_feed" }));
        pedalBlocks.add(new PedalUIBlock(p, { "flg_rate", "flg_depth", "flg_feed" }));
        pedalBlocks.add(new PedalUIBlock(p, { "trem_depth", "trem_rate" }));
        pedalBlocks.add(new PedalUIBlock(p, { "cho_rate", "cho_depth", "cho_mix" }));
        pedalBlocks.add(new PedalUIBlock(p, { "delay_time", "delay_feed", "delay_mix" }));
        pedalBlocks.add(new PedalUIBlock(p, { "rvb_room", "rvb_damp", "rvb_mix" }));
        pedalBlocks.add(new PedalUIBlock(p, { "ac_body", "ac_air", "ac_reso" }));
        pedalBlocks.add(new PedalUIBlock(p, { "syn_mix" }, "syn_type", { "Sine", "Square", "Saw" }));
        pedalBlocks.add(new LooperUIBlock(p.apvts)); 
        pedalBlocks.add(new PedalUIBlock(p, { "bc_bits", "bc_down" }));
        pedalBlocks.add(new PedalUIBlock(p, { "rm_freq", "rm_mix" }));

        // Add them to the UI but keep them hidden initially
        for (auto* block : pedalBlocks) addChildComponent(block);

        syncRackButtonsToRoutingMap(); // The pedals may have been reordered before this window opened
        updateVisibilities();
        startTimerHz(30);
    }

    ~MyAmpSimEditor() override
    {
        setLookAndFeel(nullptr);
    }

    void loadPreset(const juce::File& file)
    {
        if (!audioProcessor.loadPresetSilently(file)) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Load Preset",
                file.getFileName() + " is not a My Amp Sim preset.");
            return;
        }

        syncRackButtonsToRoutingMap();
        updateVisibilities();
        repaint();
    }

    // Moves every rack button to the slot where the audio engine has its pedal. Returns true if any moved.
    bool syncRackButtonsToRoutingMap()
    {
        if (draggedButton != nullptr) return false; // The rack is showing a preview

        bool anyMoved = false;

        for (auto* btn : rackButtons) {
            for (int slot = 0; slot < MyAmpSimAudioProcessor::numSlots; ++slot) {
                if (audioProcessor.routingMap[slot].load() == btn->fixedPedalID) {
                    if (btn->currentSlotIndex != slot) {
                        btn->currentSlotIndex = slot;
                        anyMoved = true;
                    }
                    break;
                }
            }
        }

        if (anyMoved) layoutRack(true);
        return anyMoved;
    }

    // Takes a pedal out of the chain and puts it back in at another slot. The pedals in between shift along.
    void movePedal(int pedalID, int toSlot)
    {
        const auto order = orderWithPedalAt(pedalID, toSlot);
        for (int slot = 0; slot < MyAmpSimAudioProcessor::numSlots; ++slot)
            audioProcessor.routingMap[slot].store(order[(size_t)slot]);

        syncRackButtonsToRoutingMap();
    }

    // --- DRAGGING A PEDAL ---
    void dragPedal(DraggableRackButton& btn, juce::Point<int> mouse)
    {
        if (draggedButton == nullptr) {
            draggedButton = &btn;
            dragStartSlot = btn.currentSlotIndex;
            landingSlot = -1;
            rackAnimator.cancelAnimation(&btn, false);
            btn.toFront(false);
        }

        // Away from the rack, the pedal goes back to where it came from
        const int slot = slotAt(mouse);
        const int newLandingSlot = slot >= 0 ? slot : dragStartSlot;

        if (newLandingSlot != landingSlot) {
            landingSlot = newLandingSlot;
            const auto order = orderWithPedalAt(btn.fixedPedalID, landingSlot);
            for (auto* other : rackButtons)
                for (int s = 0; s < MyAmpSimAudioProcessor::numSlots; ++s)
                    if (order[(size_t)s] == other->fixedPedalID) other->currentSlotIndex = s;
            layoutRack(true);
        }
        repaint();
    }

    void dropPedal()
    {
        if (draggedButton == nullptr) return;

        auto* btn = draggedButton;
        const bool moved = landingSlot != dragStartSlot;
        draggedButton = nullptr;

        if (moved) movePedal(btn->fixedPedalID, landingSlot);
        else syncRackButtonsToRoutingMap();

        layoutRack(true); // Glide into the outline
        repaint();
    }

    void timerCallback() override
    {
        // Catches pedal orders restored by the DAW while this window is open
        bool needsRepaint = syncRackButtonsToRoutingMap();

        for (int i = 0; i < 20; ++i) {
            auto* paramPtr = audioProcessor.apvts.getRawParameterValue("byp_" + juce::String(i));
            if (paramPtr != nullptr) {
                bool isOff = paramPtr->load() > 0.5f;
                if (pedalStates[i] != isOff) {
                    pedalStates[i] = isOff;
                    needsRepaint = true;
                }
            }
        }

        if (tunerDisplay.isVisible())
            tunerDisplay.update(audioProcessor.currentPitchHz.load(), audioProcessor.inputPeak.load());

        cabinetBlock->refreshIfChanged();

        float peak = audioProcessor.outputPeak.load();
        // Smooth logarithmic decay for the volume meter
        meterLevel = meterLevel * 0.85f + peak * 0.15f;
        if (meterLevel > 0.005f || peak > 0.005f) needsRepaint = true;

        // Smooth slide animation for the Preset Drawer
        if (std::abs(currentDrawerX - targetDrawerX) > 0.5f) {
            currentDrawerX = currentDrawerX * 0.7f + targetDrawerX * 0.3f;
            presetDrawer->setBounds((int)currentDrawerX, 85, 250, getHeight() - 85);
            needsRepaint = true;
        }

        if (needsRepaint) repaint();
    }

    void updateVisibilities()
    {
        // Only show the block matching the currently clicked pedal ID
        for (int i = 0; i < pedalBlocks.size(); ++i) {
            pedalBlocks[i]->setVisible(i == currentSelectedPedalID);
        }

        // Dynamically re-bind the Bypass switch to the current pedal
        juce::String bypassID = "byp_" + juce::String(currentSelectedPedalID);
        bypassAttachment.reset();
        bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.apvts, bypassID, bypassToggle);

        resized();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRect(getLocalBounds().removeFromTop(80));
        g.setColour(juce::Colours::darkred);
        g.drawLine(0, 40, 1000, 40, 2.0f);

        // Draw Custom Image OR Dark Studio Gradient
        if (backgroundImage.isValid()) {
            g.drawImage(backgroundImage, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);
        }
        else {
            juce::ColourGradient bgGrad(juce::Colour(35, 40, 45), 0, 0,
                juce::Colour(10, 12, 15), 0, (float)getHeight(), false);
            g.setGradientFill(bgGrad);
            g.fillAll();
        }

        // Draw Top Rack Shadow/Background
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRect(0, 0, getWidth(), 85);
        g.setColour(juce::Colours::darkred);
        g.drawLine(0, 40, getWidth(), 40, 2.0f);
        g.drawLine(0, 85, getWidth(), 85, 3.0f);

        // Give the rack buttons a uniform, dark hardware look. Highlight blue if selected.
        for (auto* btn : rackButtons) {
            if (btn == draggedButton) {
                btn->setColour(juce::TextButton::buttonColourId, juce::Colour(45, 70, 95)); // Solid, so it reads over its neighbours
            }
            else if (currentSelectedPedalID == btn->fixedPedalID) {
                btn->setColour(juce::TextButton::buttonColourId, juce::Colours::dodgerblue.withAlpha(0.5f));
            }
            else {
                btn->setColour(juce::TextButton::buttonColourId, juce::Colours::black.withAlpha(0.3f));
            }
        }

        // Outline where the dragged pedal will land
        if (draggedButton != nullptr) {
            const auto outline = slotBounds(landingSlot).toFloat().reduced(1.0f);
            g.setColour(juce::Colours::cyan.withAlpha(0.15f));
            g.fillRoundedRectangle(outline, 5.0f);
            g.setColour(juce::Colours::cyan);
            g.drawRoundedRectangle(outline, 5.0f, 2.0f);
        }

        g.setColour(juce::Colours::white);
        g.setFont(20.0f);
        g.drawText("Master Vol", getWidth() - 150, 140, 100, 20, juce::Justification::centred);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        // glowing LEDs for active pedals in the rack
        for (auto* btn : rackButtons) {
            bool isBypassed = pedalStates[btn->fixedPedalID];
            juce::Colour ledColor = isBypassed ? juce::Colours::darkred.withAlpha(0.3f) : juce::Colours::limegreen;

            // Get the button's exact coordinates and place the LED in the top-left corner
            auto bounds = btn->getBounds();
            float ledX = (float)bounds.getX() + 6.0f;
            float ledY = (float)bounds.getY() + 6.0f;

            // Don't shine through the pedal being dragged on top
            if (draggedButton != nullptr && btn != draggedButton && draggedButton->getBounds().contains((int)ledX, (int)ledY)) continue;

            // Draw Bloom/Glow if Active
            if (!isBypassed) {
                g.setColour(ledColor.withAlpha(0.4f));
                g.fillEllipse(ledX - 3.0f, ledY - 3.0f, 14.0f, 14.0f);
            }
            // Draw Solid Core
            g.setColour(ledColor);
            g.fillEllipse(ledX, ledY, 8.0f, 8.0f);
        }

        // master volume meter (simple vertical bar on the right)
        juce::Rectangle<float> meterBounds((float)getWidth() - 40.0f, 170.0f, 15.0f, 100.0f);

        // Background track
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.fillRoundedRectangle(meterBounds, 3.0f);

        // Calculate height based on volume (Capped at 1.2 for headroom visual)
        float levelHeight = juce::jmin(meterLevel, 1.2f) / 1.2f * meterBounds.getHeight();
        juce::Rectangle<float> fillBounds = meterBounds.withTrimmedTop(meterBounds.getHeight() - levelHeight);

        // Gradient: Green -> Yellow -> Red (Clipping)
        juce::ColourGradient meterGrad(juce::Colours::red, meterBounds.getX(), meterBounds.getY(),
            juce::Colours::limegreen, meterBounds.getX(), meterBounds.getBottom(), false);
        meterGrad.addColour(0.3, juce::Colours::yellow);

        g.setGradientFill(meterGrad);
        g.fillRoundedRectangle(fillBounds, 3.0f);

        // Draw Chrome bezel around meter
        g.setColour(juce::Colours::grey.withAlpha(0.4f));
        g.drawRoundedRectangle(meterBounds, 3.0f, 1.0f);
    }

    void resized() override
    {
        // 1. Dynamic Rack Buttons
        layoutRack(false);

        // 2. Global Controls (Anchored to the left)
        bypassToggle.setBounds(20, 100, 100, 30);
        tunerToggle.setBounds(130, 100, 100, 30);
		btnMidiLearn.setBounds(240, 100, 100, 30);
        stereoToggle.setBounds(350, 100, 100, 30);

        btnMidiLearn.setButtonText("MIDI LEARN");
        btnMidiLearn.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
        btnMidiLearn.onClick = [this] {
            audioProcessor.isMidiLearnActive.store(btnMidiLearn.getToggleState());
            };
        addAndMakeVisible(btnMidiLearn);

        // Menu Controls (Anchored to the Right Edge!)
        btnTogglePresets.setBounds(getWidth() - 500, 100, 100, 30);
        btnSave.setBounds(getWidth() - 390, 100, 100, 30);
        btnLoad.setBounds(getWidth() - 280, 100, 100, 30);
        killAllButton.setBounds(getWidth() - 170, 100, 150, 30);

        // Place the active PedalUIBlock dynamically
        for (auto* block : pedalBlocks) {
            // Width: stretches to 250px away from the right edge
            // Height: stretches to 170px away from the bottom edge
            block->setBounds(50, 140, getWidth() - 250, getHeight() - 170);
        }

        // 3. Output Controls (Anchored to the Right and Bottom Edges)
        masterVol.setBounds(getWidth() - 150, 170, 100, 100);
        tunerDisplay.setBounds(getWidth() - 196, 275, 152, 95); // Under the master volume, clear of every control
        btnClearBg.setBounds(getWidth() - 40, getHeight() - 75, 30, 30);
        btnBg.setBounds(getWidth() - 40, getHeight() - 40, 30, 30);
    }

    juce::TextButton btnSave{ "SAVE PRESET" }, btnLoad{ "LOAD PRESET" };
    std::unique_ptr<juce::FileChooser> fileChooser; // JUCE's native file explorer window

    CustomLookAndFeel customLaf;
    juce::Image backgroundImage;
    juce::TextButton btnBg{ "BG" }, btnClearBg{ "X" };

private:
    using PedalOrder = std::array<int, MyAmpSimAudioProcessor::numSlots>;

    // The current pedal order, with one pedal moved to another slot
    PedalOrder orderWithPedalAt(int pedalID, int toSlot) const
    {
        juce::Array<int> pedals;
        for (auto& slot : audioProcessor.routingMap)
            if (slot.load() != pedalID) pedals.add(slot.load());
        pedals.insert(toSlot, pedalID);

        PedalOrder order;
        for (int slot = 0; slot < MyAmpSimAudioProcessor::numSlots; ++slot) order[(size_t)slot] = pedals[slot];
        return order;
    }

    // Two rows of ten, scaled to the window
    juce::Rectangle<int> slotBounds(int slot) const
    {
        const int width = getWidth() / 10;
        return juce::Rectangle<int>((slot % 10) * width, (slot / 10) * 40, width, 40).reduced(2);
    }

    // -1 when the mouse is well away from the rack
    int slotAt(juce::Point<int> mouse) const
    {
        if (mouse.y < -30 || mouse.y > 110) return -1;
        const int column = juce::jlimit(0, 9, mouse.x / juce::jmax(1, getWidth() / 10));
        return column + (mouse.y >= 40 ? 10 : 0);
    }

    void layoutRack(bool animate)
    {
        for (auto* btn : rackButtons) {
            if (btn == draggedButton) continue; // It follows the mouse
            const auto bounds = slotBounds(btn->currentSlotIndex);

            if (animate) {
                if (rackAnimator.getComponentDestination(btn) != bounds)
                    rackAnimator.animateComponent(btn, bounds, 1.0f, 150, false, 1.0, 0.0);
            }
            else {
                rackAnimator.cancelAnimation(btn, false);
                btn->setBounds(bounds);
            }
        }
    }

    MyAmpSimAudioProcessor& audioProcessor;
    int currentSelectedPedalID = 0; // Tracks which pedal's knobs are visible
    float meterLevel = 0.0f; // Smooths out the meter animation
    float targetDrawerX = -250.0f; // Hidden off-screen by default
    float currentDrawerX = -250.0f;
    bool pedalStates[20] = {
        true, true, true, true, true,
        true, true, true, true, true,
        true, true, true, true, true,
        true, true, true, true, true
    };

    juce::OwnedArray<DraggableRackButton> rackButtons;
    juce::ComponentAnimator rackAnimator;
    DraggableRackButton* draggedButton = nullptr; // Only set while a pedal is being dragged
    int dragStartSlot = 0, landingSlot = 0;

    juce::OwnedArray<juce::Component> pedalBlocks;
    CabinetUIBlock* cabinetBlock = nullptr; // Owned by pedalBlocks
    TunerDisplay tunerDisplay;

    juce::TextButton killAllButton;
    juce::ToggleButton bypassToggle, tunerToggle, btnMidiLearn, stereoToggle;
    juce::Slider masterVol;
    juce::TextButton btnTogglePresets{ "PRESETS" };
    std::unique_ptr<PresetDrawer> presetDrawer;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment, stereoAttachment;
};
