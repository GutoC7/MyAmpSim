#pragma once
#include <JuceHeader.h>
#include <array>
#include <map>
#include <vector>
#include "RemoteServer.h"

class MyAmpSimAudioProcessor;

// REMOTE CONTROL FROM A PHONE OR TABLET
// Off until you turn it on. A new device has to give the pairing code shown on the computer. After that it is remembered.
// All of this runs on the UI thread and changes things the same way the window does, so undo works for it too.
//
// The phone sends short lines of text: a command and its values, separated by line breaks.
// The program answers in JSON, and sends what changed about 30 times a second.
class RemoteControl : private juce::Timer, private juce::AsyncUpdater
{
public:
    explicit RemoteControl(MyAmpSimAudioProcessor& p);
    ~RemoteControl() override;

    // Returns false if it could not be turned on
    bool setOn(bool shouldBeOn);
    bool isOn() const { return server.getPort() != 0; }

    int getPort() const { return server.getPort(); }
    juce::String getCode() const { return code; }
    juce::StringArray getConnectedDevices() const;

    // Every device has to pair again
    void forgetDevices();

    // What the server passes on. Called with a client that is not connected, it does nothing.
    void handleMessage(int client, const juce::String& text);

private:
    struct Client
    {
        bool isPaired = false;
        juce::String name;
    };

    struct Event
    {
        int client;
        juce::String text;
        bool hasLeft;
    };

    void timerCallback() override;
    void handleAsyncUpdate() override;

    void pair(int client, const juce::String& givenCode, const juce::String& name);
    void recogniseDevice(int client, const juce::String& token);
    void welcome(int client, const juce::String& name);
    void clientLeft(int client);
    void makeNewCode();

    void setParameter(int client, const juce::StringArray& fields);
    void release(juce::RangedAudioParameter& param);
    void savePreset(int client, const juce::String& name, bool overwrite);

    juce::Array<juce::File> findPresets() const;
    void sendPresets(int client);
    void sendDescription(int client);
    void sendChanges(bool everything, int onlyClient);
    void send(int client, const juce::DynamicObject::Ptr& message); // Client 0 is everyone who has paired
    void sendNotice(int client, const juce::String& text);

    // The devices that have paired before. Only a hash of each one's secret is stored.
    std::unique_ptr<juce::XmlElement> readDevices() const;
    juce::File devicesFile() const;

    MyAmpSimAudioProcessor& processor;
    std::vector<juce::RangedAudioParameter*> params;
    std::map<int, Client> clients;
    std::map<juce::RangedAudioParameter*, int> held; // Knobs being turned, and by which client

    juce::String code;
    int wrongCodes = 0;
    juce::uint32 lockedAt = 0;
    bool isLocked = false;

    // What the phones know already
    std::vector<float> sentValues;
    std::array<int, 20> sentOrder{};
    int sentCabinet = -1, ticks = 0;
    juce::String sentPreset, sentUndo, sentRedo;

    juce::CriticalSection inboxLock;
    std::vector<Event> inbox;

    RemoteServer server; // Last, so it stops before anything it uses is gone

    JUCE_DECLARE_NON_COPYABLE(RemoteControl)
};
