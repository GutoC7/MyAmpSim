// Saving and loading: DAW sessions, presets, cabinet and MIDI mappings
#include "PluginProcessor.h"
#include "BinaryData.h"
#include <cmath>

// Presets get shared, so a preset file is not trusted: a broken or hostile one must not hang, crash or phone home.
static std::unique_ptr<juce::XmlElement> readPresetFile(const juce::File& file)
{
    constexpr juce::int64 maxBytes = 1024 * 1024; // A real preset is a few kB
    if (!file.existsAsFile() || file.getSize() > maxBytes) return nullptr;

    // A DOCTYPE can pull in other files, or unfold into gigabytes of text. Presets never have one.
    const auto text = file.loadFileAsString();
    if (text.containsIgnoreCase("<!DOCTYPE")) return nullptr;
    return juce::parseXML(text);
}

// Windows sends your login details to any server whose files are opened (\\server\file.wav). So a preset may only
// point to this computer. Without the slashes, the cabinet shows up as "File not found" and is never opened.
static void blockNetworkCabinet(juce::XmlElement& preset, const juce::String& currentCabinet)
{
    auto* cabinet = preset.getChildByName("CABINET");
    if (cabinet == nullptr || !cabinet->hasAttribute("file")) return;

    const auto path = cabinet->getStringAttribute("file");
    const bool isDrivePath = path.length() > 1 && path[1] == ':';
    const bool isUnixPath = path.startsWithChar('/') && path[1] != '/' && path[1] != '\\';
    if (!isDrivePath && !isUnixPath && path != currentCabinet)
        cabinet->setAttribute("file", path.trimCharactersAtStart("\\/?."));
}

// "nan" is a valid number in a file. In the delay's feedback, it goes round and round and keeps breaking up the sound.
static void dropInvalidValues(juce::XmlElement& state)
{
    for (int i = state.getNumChildElements(); --i >= 0;) {
        auto* child = state.getChildElement(i);
        if (child->hasAttribute("value") && !std::isfinite((float)child->getDoubleAttribute("value")))
            state.removeChildElement(child, true);
    }
}

void MyAmpSimAudioProcessor::loadCabinetIR(const juce::File& file)
{
    const bool found = file.existsAsFile();
    if (found) getCabinet().loadImpulseResponse(file);
    else getCabinet().clearImpulseResponse();
    rememberCabinet(CabinetSource::file, file.getFullPathName(), !found);
}

void MyAmpSimAudioProcessor::loadBuiltInIR(int index)
{
    if (index < 0 || index >= BinaryData::namedResourceListSize) return;

    int dataSizeInBytes = 0;
    const char* resourceData = BinaryData::getNamedResource(BinaryData::namedResourceList[index], dataSizeInBytes);
    if (resourceData == nullptr) return;

    getCabinet().loadImpulseResponseFromMemory(resourceData, static_cast<size_t>(dataSizeInBytes));
    rememberCabinet(CabinetSource::factory, BinaryData::originalFilenames[index], false);
}

void MyAmpSimAudioProcessor::clearCabinet()
{
    getCabinet().clearImpulseResponse();
    rememberCabinet(CabinetSource::none, {}, false);
}

MyAmpSimAudioProcessor::CabinetInfo MyAmpSimAudioProcessor::getCabinetInfo() const
{
    const juce::ScopedLock lock(cabinetLock);
    return cabinetInfo;
}

int MyAmpSimAudioProcessor::findFactoryCabinet(const juce::String& fileName)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (fileName == BinaryData::originalFilenames[i]) return i;
    return -1;
}

void MyAmpSimAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto xml = createStateXml();
    if (xml->getChildByName("MIDIMAP") == nullptr) xml->createNewChildElement("MIDIMAP"); // Remember "no mappings" too
    copyXmlToBinary(*xml, destData);
}

void MyAmpSimAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        // The recorded loop is never saved in a session, so never come back mid-recording either
        setParameterInXml(*xml, "loop_state", 0.0f);
        applyStateXml(*xml);
        undoHistory.clearLater(); // Undo must not mix two sessions
    }
}

bool MyAmpSimAudioProcessor::savePreset(const juce::File& presetFile)
{
    return createStateXml()->writeTo(presetFile);
}

bool MyAmpSimAudioProcessor::loadPreset(const juce::File& presetFile)
{
    bool loaded = false;
    const auto name = presetFile.getFileNameWithoutExtension();
    undoHistory.perform("Preset " + name, [&] {
        loaded = loadPresetSilently(presetFile);
        if (loaded) currentPreset = name;
        });
    return loaded;
}

bool MyAmpSimAudioProcessor::loadPresetSilently(const juce::File& presetFile)
{
    auto xml = readPresetFile(presetFile);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return false;

    // Factory presets only list the knobs they change, while saved ones list every knob
    const bool isFactoryPreset = xml->getChildByAttribute("id", "master_vol") == nullptr;

    // These belong to the player and not to the tone, so switching presets leaves them alone.
    // Keeping all of the looper's settings lets a loop play on while the tone changes.
    for (auto* id : { "input_mode", "master_vol", "loop_state", "loop_level", "byp_17" })
        setParameterInXml(*xml, id, apvts.getRawParameterValue(id)->load());

    blockNetworkCabinet(*xml, getCabinetInfo().name);
    applyStateXml(*xml);

    // Factory presets are built around a cabinet. If none has been picked yet, load the default one.
    if (isFactoryPreset && getCabinetInfo().source == CabinetSource::none)
        loadBuiltInIR(juce::jmax(0, findFactoryCabinet("AC30BMS SM57 0 (km.202257).wav")));

    return true;
}

std::unique_ptr<juce::XmlElement> MyAmpSimAudioProcessor::createStateXml()
{
    auto xml = apvts.copyState().createXml();
    xml->deleteAllChildElementsWithTagName("ROUTING"); // Drop any routing tags that sneaked in

    auto* routingXml = xml->createNewChildElement("ROUTING");
    for (int i = 0; i < numSlots; ++i) routingXml->setAttribute("slot" + juce::String(i), routingMap[i].load());

    xml->addChildElement(createCabinetXml().release());

    juce::XmlElement* midiXml = nullptr;
    for (size_t cc = 0; cc < ccBindings.size(); ++cc) {
        if (auto* param = ccBindings[cc].load()) {
            if (midiXml == nullptr) midiXml = xml->createNewChildElement("MIDIMAP");
            auto* binding = midiXml->createNewChildElement("CC");
            binding->setAttribute("number", (int)cc);
            binding->setAttribute("param", param->paramID);
        }
    }
    return xml;
}

std::unique_ptr<juce::XmlElement> MyAmpSimAudioProcessor::createCabinetXml() const
{
    const auto cabinet = getCabinetInfo();
    auto xml = std::make_unique<juce::XmlElement>("CABINET");
    // Saved by name: the index changes whenever a file is added to Assets
    if (cabinet.source == CabinetSource::factory) xml->setAttribute("factory", cabinet.name);
    if (cabinet.source == CabinetSource::file) xml->setAttribute("file", cabinet.name);
    return xml;
}

bool MyAmpSimAudioProcessor::applyStateXml(juce::XmlElement& xml)
{
    if (!xml.hasTagName(apvts.state.getType())) return false;

    // Use the LAST routing tag (ignores the old corrupted parasite tags)
    juce::XmlElement* routing = nullptr;
    for (auto* child : xml.getChildIterator())
        if (child->hasTagName("ROUTING")) routing = child;

    if (routing != nullptr) applyRouting(*routing);
    xml.deleteAllChildElementsWithTagName("ROUTING");

    // Older files have no cabinet or MIDI section. In that case the current ones stay.
    if (auto* cabinetXml = xml.getChildByName("CABINET")) applyCabinet(*cabinetXml);
    if (auto* midiXml = xml.getChildByName("MIDIMAP")) applyMidiMap(*midiXml);
    xml.deleteAllChildElementsWithTagName("CABINET");
    xml.deleteAllChildElementsWithTagName("MIDIMAP");

    dropInvalidValues(xml);
    apvts.replaceState(juce::ValueTree::fromXml(xml));
    return true;
}

void MyAmpSimAudioProcessor::applyCabinet(const juce::XmlElement& xml)
{
    const auto current = getCabinetInfo();

    if (xml.hasAttribute("factory")) {
        const auto name = xml.getStringAttribute("factory");
        if (current.source == CabinetSource::factory && current.name == name) return; // Already loaded

        const int index = findFactoryCabinet(name);
        if (index >= 0) {
            loadBuiltInIR(index);
        }
        else {
            getCabinet().clearImpulseResponse();
            rememberCabinet(CabinetSource::factory, name, true);
        }
    }
    else if (xml.hasAttribute("file")) {
        const auto path = xml.getStringAttribute("file");
        if (current.source == CabinetSource::file && current.name == path && !current.missing) return;

        if (juce::File::isAbsolutePath(path)) {
            loadCabinetIR(juce::File(path));
        }
        else { // A path from another operating system
            getCabinet().clearImpulseResponse();
            rememberCabinet(CabinetSource::file, path, true);
        }
    }
    else if (current.source != CabinetSource::none) {
        clearCabinet();
    }
}

void MyAmpSimAudioProcessor::applyMidiMap(const juce::XmlElement& xml)
{
    std::array<juce::RangedAudioParameter*, 128> loaded{};
    for (auto* binding : xml.getChildWithTagNameIterator("CC")) {
        const int cc = binding->getIntAttribute("number", -1);
        if (cc >= 0 && cc < 128) loaded[(size_t)cc] = apvts.getParameter(binding->getStringAttribute("param"));
    }
    for (size_t cc = 0; cc < loaded.size(); ++cc) ccBindings[cc].store(loaded[cc]);
}

void MyAmpSimAudioProcessor::rememberCabinet(CabinetSource source, const juce::String& name, bool missing)
{
    {
        const juce::ScopedLock lock(cabinetLock);
        cabinetInfo.source = source;
        cabinetInfo.name = name;
        cabinetInfo.missing = missing;
    }
    ++cabinetVersion;
}

void MyAmpSimAudioProcessor::applyRouting(const juce::XmlElement& routing)
{
    int slots[numSlots];
    bool isPedalUsed[numSlots] = { false };

    for (int slot = 0; slot < numSlots; ++slot) {
        int pedalID = routing.getIntAttribute("slot" + juce::String(slot), slot);
        const bool valid = pedalID >= 0 && pedalID < numSlots && !isPedalUsed[pedalID];
        slots[slot] = valid ? pedalID : -1;
        if (valid) isPedalUsed[pedalID] = true;
    }

    // Heal corrupted or missing slots with the pedals that are left over
    int nextPedal = 0;
    for (auto& pedalID : slots) {
        if (pedalID != -1) continue;
        while (isPedalUsed[nextPedal]) ++nextPedal;
        pedalID = nextPedal;
        isPedalUsed[nextPedal] = true;
    }

    for (int slot = 0; slot < numSlots; ++slot) routingMap[slot].store(slots[slot]);
}

void MyAmpSimAudioProcessor::setParameterInXml(juce::XmlElement& xml, const juce::String& paramID, float value)
{
    auto* param = xml.getChildByAttribute("id", paramID);
    if (param == nullptr) {
        param = xml.createNewChildElement("PARAM");
        param->setAttribute("id", paramID);
    }
    param->setAttribute("value", value);
}
