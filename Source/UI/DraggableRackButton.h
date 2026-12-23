#pragma once
#include <JuceHeader.h>
#include <functional>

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
