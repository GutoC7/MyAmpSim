#include "RemoteControl.h"
#include "BinaryData.h"
#include "../PluginProcessor.h"
#include <cmath>
#include <random>

using Object = juce::DynamicObject;

static juce::String makeSecret(int numWords)
{
    std::random_device random; // From the operating system, so it can't be predicted
    juce::String text;
    for (int i = 0; i < numWords; ++i) text << juce::String::toHexString((int)random()).paddedLeft('0', 8);
    return text;
}

static juce::String hashOf(const juce::String& token) { return juce::SHA256(token.toRawUTF8(), token.getNumBytesAsUTF8()).toHexString(); }

// Names come from the network, so keep them short and on one line
static juce::String tidyName(const juce::String& name)
{
    const auto tidy = name.removeCharacters("\r\n\t").trim().substring(0, 40);
    return tidy.isEmpty() ? juce::String("Phone") : tidy;
}

// Five decimals are finer than any screen, and keep the messages short
static double rounded(float value) { return std::round((double)value * 100000.0) / 100000.0; }

RemoteControl::RemoteControl(MyAmpSimAudioProcessor& p) : processor(p)
{
    for (auto* param : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param)) params.push_back(ranged);
    sentValues.resize(params.size(), -1.0f);

    server.onMessage = [this](int client, const juce::String& text) {
        {
            const juce::ScopedLock lock(inboxLock);
            if (inbox.size() > 2000) return; // The program is busy, and nobody turns knobs this fast
            inbox.push_back({ client, text, false });
        }
        triggerAsyncUpdate();
        };
    server.onDisconnect = [this](int client) {
        {
            const juce::ScopedLock lock(inboxLock);
            inbox.push_back({ client, {}, true });
        }
        triggerAsyncUpdate();
        };
}

RemoteControl::~RemoteControl() { setOn(false); }

bool RemoteControl::setOn(bool shouldBeOn)
{
    if (shouldBeOn == isOn()) return true;

    if (shouldBeOn) {
        makeNewCode();
        isLocked = false;
        if (!server.start()) return false;
        startTimerHz(30);
        return true;
    }

    server.stop();
    stopTimer();
    cancelPendingUpdate();
    inbox.clear();
    while (!clients.empty()) clientLeft(clients.begin()->first);
    return true;
}

juce::StringArray RemoteControl::getConnectedDevices() const
{
    juce::StringArray names;
    for (auto& [id, client] : clients)
        if (client.isPaired) names.add(client.name);
    return names;
}

void RemoteControl::handleAsyncUpdate()
{
    std::vector<Event> events;
    {
        const juce::ScopedLock lock(inboxLock);
        events.swap(inbox);
    }
    for (auto& event : events) {
        if (event.hasLeft) clientLeft(event.client);
        else handleMessage(event.client, event.text);
    }
}

void RemoteControl::clientLeft(int client)
{
    clients.erase(client);
    for (auto it = held.begin(); it != held.end();) { // Let go of the knobs it was turning
        if (it->second != client) { ++it; continue; }
        it->first->endChangeGesture();
        it = held.erase(it);
    }
}

// --- PAIRING ---

void RemoteControl::makeNewCode()
{
    std::random_device random;
    code = juce::String(std::uniform_int_distribution<int>(0, 999999)(random)).paddedLeft('0', 6);
    wrongCodes = 0;
}

juce::File RemoteControl::devicesFile() const { return processor.presetDirectory.getSiblingFile("remote-devices.xml"); }

std::unique_ptr<juce::XmlElement> RemoteControl::readDevices() const
{
    auto xml = juce::parseXML(devicesFile());
    if (xml == nullptr || !xml->hasTagName("DEVICES")) xml = std::make_unique<juce::XmlElement>("DEVICES");
    return xml;
}

void RemoteControl::forgetDevices()
{
    devicesFile().deleteFile();
    for (auto& [id, client] : clients) {
        client.isPaired = false;
        server.disconnect(id);
    }
    makeNewCode();
}

void RemoteControl::pair(int client, const juce::String& givenCode, const juce::String& name)
{
    const auto refuse = [&](const char* reason) {
        Object::Ptr reply = new Object();
        reply->setProperty("t", "refused");
        reply->setProperty("why", reason);
        send(client, reply);
        };

    // Five guesses, then a new code and a pause. Trying them all would take months.
    if (isLocked && juce::Time::getMillisecondCounter() - lockedAt < 30000) return refuse("wait");
    isLocked = false;

    if (givenCode != code) {
        if (++wrongCodes >= 5) {
            makeNewCode();
            isLocked = true;
            lockedAt = juce::Time::getMillisecondCounter();
        }
        return refuse(isLocked ? "wait" : "code");
    }

    const auto token = makeSecret(8);
    auto devices = readDevices();
    auto* device = devices->createNewChildElement("DEVICE");
    device->setAttribute("name", tidyName(name));
    device->setAttribute("hash", hashOf(token));
    while (devices->getNumChildElements() > 20) devices->removeChildElement(devices->getFirstChildElement(), true);
    devices->writeTo(devicesFile());
    makeNewCode(); // Each code works once

    Object::Ptr reply = new Object();
    reply->setProperty("t", "paired");
    reply->setProperty("token", token);
    send(client, reply);
    welcome(client, tidyName(name));
}

void RemoteControl::recogniseDevice(int client, const juce::String& token)
{
    const auto devices = readDevices();
    if (const auto* device = devices->getChildByAttribute("hash", hashOf(token)))
        return welcome(client, device->getStringAttribute("name"));

    Object::Ptr reply = new Object();
    reply->setProperty("t", "refused");
    reply->setProperty("why", "new");
    send(client, reply);
}

void RemoteControl::welcome(int client, const juce::String& name)
{
    clients[client] = { true, name };
    sendDescription(client);
    sendChanges(true, client);
    sendPresets(client);
}

// --- WHAT THE PHONE CAN ASK FOR ---

void RemoteControl::handleMessage(int client, const juce::String& text)
{
    const auto fields = juce::StringArray::fromTokens(text, "\n", {});
    const auto& command = fields[0];
    if (command == "ping") return; // Only says that it is still there

    if (!clients[client].isPaired) {
        if (command == "hello") recogniseDevice(client, fields[1]);
        else if (command == "pair") pair(client, fields[1], fields[2]);
        return;
    }

    if (command == "begin" || command == "set" || command == "end" || command == "choose") setParameter(client, fields);
    else if (command == "move") {
        const int pedalID = fields[1].getIntValue(), slot = fields[2].getIntValue();
        if (juce::isPositiveAndBelow(pedalID, MyAmpSimAudioProcessor::numSlots) && juce::isPositiveAndBelow(slot, MyAmpSimAudioProcessor::numSlots))
            processor.movePedal(pedalID, slot);
    }
    else if (command == "preset") {
        // Looked up in the folder instead of making a path from it, so no other file can be opened
        for (auto& file : findPresets())
            if (file.getFileNameWithoutExtension() == fields[1]) {
                if (!processor.loadPreset(file)) sendNotice(client, "That file is not a My Amp Sim preset.");
                return;
            }
        sendNotice(client, "That preset is gone.");
        sendPresets(client);
    }
    else if (command == "save") savePreset(client, fields[1], fields[2] == "1");
    else if (command == "presets") sendPresets(client);
    else if (command == "cabinet") {
        const int index = MyAmpSimAudioProcessor::findFactoryCabinet(fields[1]);
        if (index >= 0) processor.undoHistory.perform("Cabinet", [&] { processor.loadBuiltInIR(index); });
    }
    else if (command == "undo") processor.undoHistory.undo();
    else if (command == "redo") processor.undoHistory.redo();
    else if (command == "reset") processor.resetAllSettings();
}

void RemoteControl::setParameter(int client, const juce::StringArray& fields)
{
    auto* param = processor.apvts.getParameter(fields[1]);
    if (param == nullptr) return;

    const auto holder = held.find(param);
    const bool isHeldByOther = holder != held.end() && holder->second != client;
    const float value = juce::jlimit(0.0f, 1.0f, fields[2].getFloatValue()); // jlimit lets NaN through
    const bool isValid = std::isfinite(value) && fields[2].isNotEmpty();
    if (isHeldByOther) return;

    if (fields[0] == "begin") {
        if (holder != held.end()) return;
        held[param] = client;
        param->beginChangeGesture(); // Makes the whole turn one step in the undo history
    }
    else if (fields[0] == "set") {
        if (holder != held.end() && isValid) param->setValueNotifyingHost(value);
    }
    else if (fields[0] == "end") {
        if (holder != held.end()) release(*param);
    }
    else if (isValid && holder == held.end()) { // "choose": a switch or menu, all in one go
        const bool isLooperButton = param->paramID == "loop_state"; // Not part of the undo history
        if (!isLooperButton) param->beginChangeGesture();
        param->setValueNotifyingHost(value);
        if (!isLooperButton) param->endChangeGesture();
    }
}

void RemoteControl::release(juce::RangedAudioParameter& param)
{
    param.endChangeGesture();
    held.erase(&param);
}

void RemoteControl::savePreset(int client, const juce::String& name, bool overwrite)
{
    const auto fileName = juce::File::createLegalFileName(name.trim()).trimCharactersAtStart(". ").trimCharactersAtEnd(". ").substring(0, 60);
    if (fileName.isEmpty()) return sendNotice(client, "Give the preset a name first.");

    const auto file = processor.presetDirectory.getChildFile(fileName + ".xml");
    if (file.existsAsFile() && !overwrite) {
        Object::Ptr question = new Object();
        question->setProperty("t", "exists");
        question->setProperty("name", fileName);
        return send(client, question);
    }

    if (!processor.savePreset(file)) return sendNotice(client, "The preset could not be saved.");
    processor.currentPreset = fileName;
    for (auto& [id, other] : clients)
        if (other.isPaired) sendPresets(id);
    sendNotice(client, "Saved " + fileName + ".");
}

// --- WHAT THE PHONE GETS TO SEE ---

void RemoteControl::send(int client, const juce::DynamicObject::Ptr& message)
{
    const auto text = juce::JSON::toString(juce::var(message.get()), true);
    if (client != 0) return server.send(client, text);
    for (auto& [id, other] : clients)
        if (other.isPaired) server.send(id, text);
}

void RemoteControl::sendNotice(int client, const juce::String& text)
{
    Object::Ptr message = new Object();
    message->setProperty("t", "notice");
    message->setProperty("text", text);
    send(client, message);
}

juce::Array<juce::File> RemoteControl::findPresets() const
{
    auto files = processor.presetDirectory.findChildFiles(juce::File::findFiles, false, "*.xml");
    files.sort();
    return files;
}

void RemoteControl::sendPresets(int client)
{
    juce::Array<juce::var> names;
    for (auto& file : findPresets()) names.add(file.getFileNameWithoutExtension());
    Object::Ptr message = new Object();
    message->setProperty("t", "presets");
    message->setProperty("names", names);
    send(client, message);
}

// Everything that stays the same: the pedals, their knobs and the cabinets to choose from
void RemoteControl::sendDescription(int client)
{
    Object::Ptr knobs = new Object();
    for (auto* param : params) {
        const auto& range = param->getNormalisableRange();
        Object::Ptr knob = new Object();
        knob->setProperty("name", param->getName(100));
        knob->setProperty("min", range.start);
        knob->setProperty("max", range.end);
        knob->setProperty("step", range.interval);
        knob->setProperty("def", rounded(param->getDefaultValue()));
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(param)) knob->setProperty("choices", choice->choices);
        knobs->setProperty(param->paramID, knob.get());
    }

    juce::Array<juce::var> pedals;
    for (int i = 0; i < MyAmpSimAudioProcessor::numSlots; ++i) {
        const auto& controls = MyAmpSimAudioProcessor::getPedalControls()[(size_t)i];
        Object::Ptr pedal = new Object();
        pedal->setProperty("name", MyAmpSimAudioProcessor::getPedalNames()[i]);
        pedal->setProperty("knobs", controls.knobIDs);
        pedal->setProperty("menu", controls.menuID);
        pedals.add(pedal.get());
    }

    juce::StringArray cabinets;
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i) cabinets.add(BinaryData::originalFilenames[i]);

    Object::Ptr message = new Object();
    message->setProperty("t", "hello");
    message->setProperty("computer", juce::SystemStats::getComputerName());
    message->setProperty("params", knobs.get());
    message->setProperty("pedals", pedals);
    message->setProperty("cabinetPedal", MyAmpSimAudioProcessor::cabPedalIndex);
    message->setProperty("looperPedal", MyAmpSimAudioProcessor::looperPedalIndex);
    message->setProperty("cabinets", cabinets);
    send(client, message);
}

void RemoteControl::sendChanges(bool everything, int onlyClient)
{
    Object::Ptr message = new Object();
    message->setProperty("t", "state");
    bool anything = false;

    // Only an update for everyone may be ticked off as sent
    const auto add = [&](const char* name, const auto& value, auto& sent) {
        if (!everything && value == sent) return;
        message->setProperty(name, value);
        if (onlyClient == 0) sent = value;
        anything = true;
        };

    Object::Ptr values = new Object();
    for (size_t i = 0; i < params.size(); ++i) {
        const float value = params[i]->getValue();
        if (!everything && value == sentValues[i]) continue;
        values->setProperty(params[i]->paramID, rounded(value));
        if (onlyClient == 0) sentValues[i] = value;
    }
    if (values->getProperties().size() > 0) {
        message->setProperty("values", values.get());
        anything = true;
    }

    std::array<int, 20> order;
    static_assert(std::tuple_size_v<decltype(order)> == MyAmpSimAudioProcessor::numSlots);
    for (size_t i = 0; i < order.size(); ++i) order[i] = processor.routingMap[i].load();
    if (everything || order != sentOrder) {
        juce::Array<juce::var> list;
        for (int pedalID : order) list.add(pedalID);
        message->setProperty("order", list);
        if (onlyClient == 0) sentOrder = order;
        anything = true;
    }

    const int cabinetVersion = processor.cabinetVersion.load();
    if (everything || cabinetVersion != sentCabinet) {
        const auto cabinet = processor.getCabinetInfo();
        // Only the file name: the folders on the computer are nobody's business
        message->setProperty("cabinet", cabinet.name.fromLastOccurrenceOf("/", false, false).fromLastOccurrenceOf("\\", false, false));
        message->setProperty("cabinetMissing", cabinet.missing);
        if (onlyClient == 0) sentCabinet = cabinetVersion;
        anything = true;
    }

    add("preset", processor.currentPreset, sentPreset);
    add("undo", processor.undoHistory.getUndoName(), sentUndo);
    add("redo", processor.undoHistory.getRedoName(), sentRedo);

    if (anything) send(onlyClient, message);
}

void RemoteControl::timerCallback()
{
    if (getConnectedDevices().isEmpty()) return;
    sendChanges(false, 0);

    if (++ticks % 2 != 0) return; // The meters and the tuner move 15 times a second
    Object::Ptr message = new Object();
    message->setProperty("t", "live");
    message->setProperty("in", rounded(processor.inputPeak.load()));
    message->setProperty("out", rounded(processor.outputPeak.load()));
    message->setProperty("hz", std::round((double)processor.currentPitchHz.load() * 100.0) / 100.0);
    send(0, message);
}
