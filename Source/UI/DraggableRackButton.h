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
    std::function<void()> onToggle; // Right-click or double-click: switch the pedal on or off

    DraggableRackButton(const juce::String& name, int id) : juce::TextButton(name), fixedPedalID(id)
    {
        setTooltip("Right-click to switch on or off. Drag to move.");
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) {
            if (onToggle) onToggle();
            return;
        }
        grabPoint = e.getPosition();
        juce::TextButton::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;

        // A small wobble while clicking is still a click
        if (!isDragging && (!e.mods.isLeftButtonDown() || e.getDistanceFromDragStart() < 6)) return;

        isDragging = true;
        const auto mouse = e.getEventRelativeTo(getParentComponent()).getPosition();
        setTopLeftPosition(mouse - grabPoint);
        if (onDragMove) onDragMove(mouse);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && !isDragging) return;

        if (!isDragging) {
            juce::TextButton::mouseUp(e);
            return;
        }

        isDragging = false;
        setState(buttonNormal); // The end of a drag is not a click
        if (onDragEnd) onDragEnd();
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu() && onToggle) onToggle();
    }

private:
    juce::Point<int> grabPoint;
    bool isDragging = false;
};
