#pragma once
#include <JuceHeader.h>
#include "../Remote/RemoteControl.h"

// REMOTE CONTROL PANEL
// Turns the phone remote on and off, and shows what to type on the phone.
class RemotePanel : public juce::Component, private juce::Timer
{
public:
    explicit RemotePanel(RemoteControl& r) : remote(r)
    {
        toggle.setButtonText("Allow phone and tablet control");
        toggle.onClick = [this] {
            failed = !remote.setOn(toggle.getToggleState());
            addresses = findAddresses();
            refresh();
            };
        addAndMakeVisible(toggle);

        btnForget.setButtonText("Forget all devices");
        btnForget.setTooltip("Every phone and tablet needs a new code to connect again");
        btnForget.setColour(juce::TextButton::buttonColourId, juce::Colours::darkred);
        btnForget.onClick = [this] { remote.forgetDevices(); refresh(); };
        addAndMakeVisible(btnForget);

        addresses = findAddresses();
        setSize(320, 236);
        refresh();
        startTimerHz(4);
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(12, 8);
        area.removeFromTop(30);

        g.setFont(juce::Font(14.0f, juce::Font::plain));
        g.setColour(juce::Colours::lightgrey);
        if (!remote.isOn()) {
            g.drawFittedText(failed ? "Could not start. Another program is using the network ports it needs."
                : "Lets the My Amp Sim app on your phone or tablet control this window. Both need to be on the same Wi-Fi or network. "
                  "If Windows asks, allow access on private networks.",
                area.removeFromTop(90), juce::Justification::topLeft, 5);
            return;
        }

        g.drawText("Pairing code, for a new device", area.removeFromTop(20), juce::Justification::centredLeft);
        g.setColour(juce::Colours::cyan);
        g.setFont(juce::Font(34.0f, juce::Font::bold));
        const auto code = remote.getCode();
        g.drawText(code.substring(0, 3) + " " + code.substring(3), area.removeFromTop(42), juce::Justification::centredLeft);

        g.setFont(juce::Font(14.0f, juce::Font::plain));
        g.setColour(juce::Colours::lightgrey);
        const auto port = ":" + juce::String(remote.getPort());
        g.drawFittedText("Address: " + (addresses.isEmpty() ? juce::String("no network found") : addresses.joinIntoString(port + "  or  ") + port),
            area.removeFromTop(38), juce::Justification::topLeft, 2);

        const auto devices = remote.getConnectedDevices();
        g.setColour(devices.isEmpty() ? juce::Colours::grey : juce::Colours::limegreen);
        g.drawFittedText(devices.isEmpty() ? juce::String("Nothing connected yet") : "Connected: " + devices.joinIntoString(", "),
            area.removeFromTop(36), juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        toggle.setBounds(8, 8, getWidth() - 16, 28);
        btnForget.setBounds(12, getHeight() - 38, 150, 28);
    }

private:
    static juce::StringArray findAddresses()
    {
        juce::StringArray list;
        for (auto& address : juce::IPAddress::getAllAddresses(false)) {
            const auto text = address.toString();
            if (!text.startsWith("127.") && !text.startsWith("169.254.") && text != "0.0.0.0") list.addIfNotAlreadyThere(text);
        }
        list.removeRange(3, list.size()); // A computer with virtual networks can have many
        return list;
    }

    void refresh()
    {
        toggle.setToggleState(remote.isOn(), juce::dontSendNotification);
        repaint();
    }

    void timerCallback() override { refresh(); }

    RemoteControl& remote;
    juce::ToggleButton toggle;
    juce::TextButton btnForget;
    juce::StringArray addresses;
    bool failed = false;
};
