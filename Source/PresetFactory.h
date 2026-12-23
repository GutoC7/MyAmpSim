#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <map>
#include <vector>

class PresetFactory
{
public:
    static constexpr int factoryVersion = 4; // Raise this when adding presets (and pass it as their addedIn) or when changing them

    // Presets saved from the plugin list every knob, while the original ones leave out the master volume
    static bool isUntouched(const juce::File& file)
    {
        const auto xml = juce::parseXML(file);
        return xml != nullptr && xml->hasTagName("Parameters") && xml->getChildByAttribute("id", "master_vol") == nullptr;
    }

    static void installDefaultPresets(const juce::File& presetDirectory)
    {
        // The folder remembers which set of presets it already has. After an update the new ones are added and the
        // original ones are brought up to date. Presets you saved over or deleted stay that way.
        const auto versionFile = presetDirectory.getChildFile("factory-version.txt");
        const bool hasPresets = presetDirectory.getNumberOfChildFiles(juce::File::findFiles, "*.xml") > 0;
        const int installedVersion = !hasPresets ? 0 : versionFile.existsAsFile() ? versionFile.loadFileAsString().getIntValue() : 1;
        if (installedVersion >= factoryVersion) return;

        bool allWritten = true;
        const auto oldPresets = presetDirectory.getSiblingFile("Previous Factory Presets"); // Backup of the ones replaced by an update

        // addedIn: the factory version that introduced the preset
        // inListedOrder: puts the active pedals first in the chain, in the order given. Otherwise the chain is 0 to 19.
        auto createPreset = [&](const juce::String& name, std::map<juce::String, float> params, std::vector<int> activePedals,
            int addedIn = 1, bool inListedOrder = false)
            {
                const auto file = presetDirectory.getChildFile(juce::File::createLegalFileName(name + ".xml"));
                const bool isInstalled = file.existsAsFile();
                if (isInstalled ? !isUntouched(file) : addedIn <= installedVersion) return;

                juce::XmlElement xmlState("Parameters");
                for (auto const& [paramID, value] : params) {
                    auto* param = new juce::XmlElement("PARAM");
                    param->setAttribute("id", paramID);
                    param->setAttribute("value", value);
                    xmlState.addChildElement(param);
                }
                for (int pedalID : activePedals) {
                    auto* param = new juce::XmlElement("PARAM");
                    param->setAttribute("id", "byp_" + juce::String(pedalID));
                    param->setAttribute("value", 0.0f);
                    xmlState.addChildElement(param);
                }
                auto* routingXml = new juce::XmlElement("ROUTING");
                std::vector<int> order;
                if (inListedOrder) order = activePedals;
                for (int i = 0; i < 20; ++i)
                    if (std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
                for (int i = 0; i < 20; ++i) routingXml->setAttribute("slot" + juce::String(i), order[(size_t)i]);
                xmlState.addChildElement(routingXml);

                if (isInstalled) {
                    const auto current = juce::parseXML(file);
                    if (current != nullptr && current->isEquivalentTo(&xmlState, true)) return; // Nothing new
                    if (!oldPresets.createDirectory() || !file.copyFileTo(oldPresets.getChildFile(file.getFileName()))) {
                        allWritten = false;
                        return;
                    }
                }
                if (!xmlState.writeTo(file)) allWritten = false;
            };

        // ==========================================================
        // 0:Gate, 1:Comp, 2:Boost, 3:Dist, 4:EQ, 5:Pitch, 6:Oct, 7:Cab, 
        // 8:Wah, 9:Phas, 10:Flng, 11:Trem, 12:Cho, 13:Dly, 14:Rvb, 
        // 15:Acoust, 16:Synth, 17:Loop, 18:Crush, 19:Ring
        // ==========================================================

        // --- STEVE VAI ---
        createPreset("Steve Vai - For the Love of God", { {"ng_thresh", -45.f}, {"drive", 72.f}, {"dist_type", 4.f}, {"eq_mid", 4.f}, {"eq_high", 2.f}, {"delay_time", 0.35f}, {"delay_feed", 0.4f}, {"delay_mix", 0.25f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.2f}, {"preset_level", -9.5f} }, { 0, 3, 4, 7, 13, 14 });
        createPreset("Steve Vai - Bad Horsie", { {"drive", 75.f}, {"dist_type", 4.f}, {"wah_mode", 1.f}, {"wah_sens", 0.5f}, {"wah_depth", 0.9f}, {"wah_q", 8.f}, {"eq_low", 4.f}, {"eq_high", 3.f}, {"delay_time", 0.4f}, {"delay_mix", 0.2f}, {"preset_level", -2.5f} }, { 8, 3, 4, 7, 13 }, 3, true);
        createPreset("Steve Vai - Tender Surrender (Clean)", { {"bst_gain", 24.f}, {"cmp_thresh", -30.f}, {"cmp_ratio", 4.f}, {"cho_rate", 1.5f}, {"cho_depth", 0.4f}, {"cho_mix", 0.5f}, {"delay_time", 0.3f}, {"delay_mix", 0.2f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.3f}, {"preset_level", -2.5f} }, { 2, 1, 7, 12, 13, 14 }, 3);
        createPreset("Steve Vai - Tender Surrender (Dist)", { {"drive", 65.f}, {"dist_type", 3.f}, {"eq_mid", 5.f}, {"eq_high", 1.f}, {"delay_time", 0.4f}, {"delay_mix", 0.2f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.2f}, {"preset_level", -7.f} }, { 3, 4, 7, 13, 14 }, 2);
        createPreset("Steve Vai - Fire Garden", { {"drive", 78.f}, {"dist_type", 4.f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", 2.f}, {"phs_rate", 0.5f}, {"phs_depth", 0.5f}, {"delay_time", 0.5f}, {"delay_mix", 0.25f}, {"preset_level", -4.f} }, { 9, 3, 4, 7, 13 }, 1, true);

        // --- EVH ---
        // Every amp knob on 10. The Phase 90 (Speed 3) and the flanger go in front of the amp.
        createPreset("EVH - Eruption", { {"drive", 88.f}, {"dist_type", 3.f}, {"phs_rate", 0.4f}, {"phs_depth", 0.6f}, {"phs_feed", 0.3f}, {"eq_low", 1.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"delay_time", 0.2f}, {"delay_feed", 0.2f}, {"delay_mix", 0.12f}, {"rvb_room", 0.8f}, {"rvb_mix", 0.25f}, {"preset_level", -7.5f} }, { 9, 3, 4, 7, 13, 14 }, 1, true);
        createPreset("EVH - Panama", { {"drive", 85.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.15f}, {"preset_level", -8.f} }, { 3, 4, 7, 14 });
        createPreset("EVH - Unchained", { {"drive", 85.f}, {"dist_type", 3.f}, {"flg_rate", 0.3f}, {"flg_depth", 0.4f}, {"flg_feed", 0.8f}, {"eq_low", 2.f}, {"eq_mid", 2.f}, {"eq_high", 4.f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.1f}, {"preset_level", -8.f} }, { 10, 3, 4, 7, 14 }, 1, true);
        createPreset("EVH - Spanish Fly", { {"ac_body", 6.f}, {"ac_air", 8.f}, {"ac_reso", 0.5f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.3f}, {"preset_level", -5.f} }, { 14, 15 }, 2);
        createPreset("EVH - Mean Street", { {"drive", 88.f}, {"dist_type", 3.f}, {"flg_rate", 0.2f}, {"flg_depth", 0.4f}, {"flg_feed", 0.5f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.1f}, {"preset_level", -8.f} }, { 10, 3, 4, 7, 14 }, 1, true);
        createPreset("EVH - Cathedral", { {"drive", 30.f}, {"dist_type", 3.f}, {"cho_rate", 2.f}, {"cho_mix", 0.4f}, {"delay_time", 0.4f}, {"delay_feed", 0.4f}, {"delay_mix", 0.5f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.2f}, {"preset_level", 2.5f} }, { 3, 7, 12, 13, 14 }, 3);

        // --- YNGWIE MALMSTEEN ---
        // The DOD 250 as a boost into a Marshall with Bass 4-5, Middle 4-6, Treble 6-7, and a hall of about 2 seconds
        createPreset("Malmsteen - Far Beyond the Sun", { {"ng_thresh", -45.f}, {"bst_gain", 8.f}, {"drive", 70.f}, {"dist_type", 3.f}, {"eq_low", -1.f}, {"eq_mid", 2.f}, {"eq_high", 3.f}, {"delay_time", 0.4f}, {"delay_mix", 0.15f}, {"rvb_room", 0.75f}, {"rvb_mix", 0.18f}, {"preset_level", -7.5f} }, { 0, 2, 3, 4, 7, 13, 14 });
        createPreset("Malmsteen - Trilogy Suite Op. 5", { {"ng_thresh", -45.f}, {"bst_gain", 8.f}, {"drive", 68.f}, {"dist_type", 3.f}, {"eq_low", -1.f}, {"eq_mid", 3.f}, {"eq_high", 3.f}, {"delay_time", 0.35f}, {"delay_mix", 0.12f}, {"rvb_room", 0.75f}, {"rvb_mix", 0.18f}, {"preset_level", -8.f} }, { 0, 2, 3, 4, 7, 13, 14 });
        createPreset("Malmsteen - Black Star", { {"bst_gain", 6.f}, {"drive", 65.f}, {"dist_type", 3.f}, {"eq_low", -1.f}, {"eq_mid", 3.f}, {"eq_high", 2.f}, {"delay_time", 0.45f}, {"delay_mix", 0.2f}, {"rvb_room", 0.8f}, {"rvb_mix", 0.25f}, {"preset_level", -7.5f} }, { 2, 3, 4, 7, 13, 14 });
        createPreset("Malmsteen - Odyssey", { {"bst_gain", 8.f}, {"drive", 72.f}, {"dist_type", 3.f}, {"eq_low", -1.f}, {"eq_mid", 2.f}, {"eq_high", 3.f}, {"cho_rate", 1.f}, {"cho_mix", 0.2f}, {"delay_time", 0.4f}, {"delay_mix", 0.15f}, {"rvb_room", 0.75f}, {"rvb_mix", 0.18f}, {"preset_level", -7.f} }, { 2, 3, 4, 7, 12, 13, 14 });

        // --- MEGADETH ---
        // JCM800 settings: Bass 4, Middle 6, Treble 7, with an overdrive in front
        createPreset("Megadeth - Rust in Peace", { {"ng_thresh", -42.f}, {"drive", 78.f}, {"dist_type", 4.f}, {"eq_mid", 2.f}, {"eq_high", 5.f}, {"preset_level", -3.5f} }, { 0, 3, 4, 7 });
        createPreset("Megadeth - Youthanasia", { {"ng_thresh", -42.f}, {"drive", 72.f}, {"dist_type", 4.f}, {"eq_low", 3.f}, {"eq_mid", 3.f}, {"eq_high", 2.f}, {"preset_level", -3.5f} }, { 0, 3, 4, 7 });
        createPreset("Megadeth - Peace Sells", { {"ng_thresh", -42.f}, {"bst_gain", 6.f}, {"drive", 80.f}, {"dist_type", 3.f}, {"eq_mid", 2.f}, {"eq_high", 6.f}, {"preset_level", -3.f} }, { 0, 2, 3, 4, 7 });
        createPreset("Megadeth - Dystopia", { {"ng_thresh", -38.f}, {"drive", 82.f}, {"dist_type", 4.f}, {"eq_low", 4.f}, {"eq_high", 4.f}, {"preset_level", -2.5f} }, { 0, 3, 4, 7 });

        // --- METALLICA ---
        // Mesa Mark IIC+ from Puppets on, with the famous V on its graphic EQ. Lightning is a hot-rodded Marshall.
        createPreset("Metallica - Master of Puppets", { {"ng_thresh", -40.f}, {"ng_rel", 60.f}, {"drive", 80.f}, {"dist_type", 4.f}, {"eq_low", 4.f}, {"eq_mid", -7.f}, {"eq_high", 5.f}, {"rvb_room", 0.3f}, {"rvb_mix", 0.08f}, {"preset_level", -6.f} }, { 0, 3, 4, 7, 14 });
        createPreset("Metallica - Ride the Lightning", { {"ng_thresh", -42.f}, {"bst_gain", 6.f}, {"drive", 85.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", -4.f}, {"eq_high", 6.f}, {"preset_level", -1.f} }, { 0, 2, 3, 4, 7 });
        createPreset("Metallica - And Justice For All", { {"ng_thresh", -38.f}, {"drive", 80.f}, {"dist_type", 4.f}, {"eq_low", 6.f}, {"eq_mid", -11.f}, {"eq_high", 7.f}, {"preset_level", 0.5f} }, { 0, 3, 4, 7 });
        createPreset("Metallica - Black Album", { {"ng_thresh", -40.f}, {"drive", 78.f}, {"dist_type", 4.f}, {"eq_low", 5.f}, {"eq_mid", -3.f}, {"eq_high", 4.f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.1f}, {"preset_level", -7.f} }, { 0, 3, 4, 7, 14 });
        createPreset("Metallica - Kill 'Em All", { {"bst_gain", 6.f}, {"drive", 82.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 1.f}, {"eq_high", 6.f}, {"preset_level", -2.5f} }, { 2, 3, 4, 7 });

        // --- IRON MAIDEN ---
        createPreset("Iron Maiden - The Number of the Beast", { {"drive", 72.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 4.f}, {"eq_high", 5.f}, {"preset_level", -2.5f} }, { 3, 4, 7 });
        createPreset("Iron Maiden - Powerslave", { {"bst_gain", 4.f}, {"drive", 75.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 4.f}, {"eq_high", 5.f}, {"delay_time", 0.3f}, {"delay_mix", 0.12f}, {"preset_level", -3.5f} }, { 2, 3, 4, 7, 13 });
        createPreset("Iron Maiden - Somewhere in Time", { {"drive", 75.f}, {"dist_type", 3.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"cho_rate", 1.f}, {"cho_depth", 0.4f}, {"cho_mix", 0.5f}, {"delay_time", 0.4f}, {"delay_mix", 0.18f} }, { 3, 4, 7, 12, 13 });
        createPreset("Iron Maiden - Fear of the Dark", { {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 4.f}, {"eq_high", 4.f}, {"preset_level", -3.f} }, { 3, 4, 7 });
        createPreset("Iron Maiden - Piece of Mind", { {"drive", 74.f}, {"dist_type", 3.f}, {"eq_mid", 5.f}, {"eq_high", 5.f}, {"preset_level", -3.f} }, { 3, 4, 7 });

        // --- OZZY / ZAKK / RANDY ---
        // Crazy Train: Bass 2, Middle 6, Treble 7, plus a graphic EQ with +10 dB at 500 Hz, and doubled guitars
        createPreset("Ozzy - Blizzard of Ozz", { {"bst_gain", 8.f}, {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", -2.f}, {"eq_mid", 7.f}, {"eq_high", 3.f}, {"cho_rate", 0.3f}, {"cho_depth", 0.3f}, {"cho_mix", 0.3f}, {"preset_level", -4.5f} }, { 2, 3, 4, 7, 12 });
        createPreset("Ozzy - Bark at the Moon", { {"bst_gain", 10.f}, {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 4.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"cho_rate", 0.5f}, {"cho_depth", 0.3f}, {"cho_mix", 0.25f}, {"delay_time", 0.2f}, {"delay_mix", 0.12f}, {"preset_level", -2.5f} }, { 2, 3, 4, 7, 12, 13 });
        // No More Tears: Bass 10, Middle 5, Treble 9, Presence 3, chorus always on
        createPreset("Ozzy - No More Tears", { {"ng_thresh", -42.f}, {"drive", 80.f}, {"dist_type", 4.f}, {"eq_low", 7.f}, {"eq_mid", 1.f}, {"eq_high", 4.f}, {"cho_rate", 1.5f}, {"cho_depth", 0.5f}, {"cho_mix", 0.6f}, {"preset_level", -0.5f} }, { 0, 3, 4, 7, 12 });
        createPreset("Ozzy - Shot in the Dark", { {"bst_gain", 8.f}, {"drive", 78.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"cho_rate", 1.f}, {"cho_depth", 0.4f}, {"cho_mix", 0.5f}, {"delay_time", 0.35f}, {"delay_mix", 0.12f}, {"preset_level", -1.5f} }, { 2, 3, 4, 7, 12, 13 });

        // --- BLACK SABBATH ---
        // The EQ comes before the amp here, as Iommi's treble booster
        createPreset("Black Sabbath - Black Sabbath", { {"drive", 78.f}, {"dist_type", 3.f}, {"eq_low", -6.f}, {"eq_mid", 6.f}, {"eq_high", 3.f}, {"preset_level", -0.5f} }, { 4, 3, 7 }, 1, true);
        createPreset("Black Sabbath - Heaven & Hell", { {"drive", 82.f}, {"dist_type", 3.f}, {"eq_low", -5.f}, {"eq_mid", 7.f}, {"eq_high", 5.f}, {"cho_rate", 0.8f}, {"cho_mix", 0.2f} }, { 4, 3, 7, 12 }, 1, true);
        createPreset("Black Sabbath - Mob Rules", { {"drive", 88.f}, {"dist_type", 3.f}, {"eq_low", -4.f}, {"eq_mid", 7.f}, {"eq_high", 5.f}, {"preset_level", -1.f} }, { 4, 3, 7 }, 1, true);

        // --- GNR & SLASH ---
        // Bass 5, Middle 8.5, Treble 7, Presence 8. The delay is off, but set to the Welcome to the Jungle intro: just switch it on.
        createPreset("GNR - Appetite For Destruction", { {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 6.f}, {"eq_high", 4.f}, {"delay_time", 0.318f}, {"delay_feed", 0.3f}, {"delay_mix", 0.5f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.1f}, {"preset_level", -9.5f} }, { 3, 4, 7, 14 });
        createPreset("GNR - Use Your Illusion", { {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 3.f}, {"eq_mid", 5.f}, {"eq_high", 3.f}, {"cho_rate", 1.2f}, {"cho_mix", 0.15f}, {"delay_time", 0.35f}, {"delay_mix", 0.15f}, {"preset_level", -3.f} }, { 3, 4, 7, 12, 13 });

        // --- PINK FLOYD ---
        // Echo: 300 ms on the Binson, 370 ms digital from 1977, 5 or 6 repeats at 30%
        createPreset("Pink Floyd - The Dark Side of the Moon", { {"drive", 35.f}, {"dist_type", 1.f}, {"phs_rate", 1.5f}, {"phs_depth", 0.6f}, {"eq_low", 2.f}, {"eq_mid", 2.f}, {"delay_time", 0.3f}, {"delay_feed", 0.5f}, {"delay_mix", 0.3f} }, { 9, 3, 4, 7, 13 }, 1, true);
        createPreset("Pink Floyd - The Wall (Lead)", { {"ng_thresh", -45.f}, {"cmp_thresh", -25.f}, {"drive", 20.f}, {"dist_type", 2.f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", -3.f}, {"cho_rate", 0.6f}, {"cho_depth", 0.5f}, {"cho_mix", 0.4f}, {"delay_time", 0.37f}, {"delay_feed", 0.5f}, {"delay_mix", 0.3f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.2f}, {"preset_level", -9.f} }, { 0, 1, 3, 4, 7, 12, 13, 14 });
        createPreset("Pink Floyd - Meddle", { {"drive", 18.f}, {"dist_type", 2.f}, {"eq_low", 2.f}, {"eq_high", 1.f}, {"delay_time", 0.3f}, {"delay_feed", 0.6f}, {"delay_mix", 0.4f}, {"preset_level", -4.5f} }, { 3, 4, 7, 13 });
        createPreset("Pink Floyd - Animals", { {"bst_gain", 24.f}, {"cmp_thresh", -30.f}, {"phs_rate", 0.8f}, {"delay_time", 0.37f}, {"delay_feed", 0.5f}, {"delay_mix", 0.3f}, {"preset_level", 1.f} }, { 2, 1, 7, 9, 13 }, 2);
        createPreset("Pink Floyd - The Division Bell", { {"cmp_thresh", -25.f}, {"drive", 18.f}, {"dist_type", 2.f}, {"eq_mid", 3.f}, {"eq_high", -2.f}, {"cho_rate", 0.8f}, {"cho_depth", 0.5f}, {"cho_mix", 0.4f}, {"delay_time", 0.41f}, {"delay_feed", 0.5f}, {"delay_mix", 0.3f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.2f}, {"preset_level", -9.f} }, { 1, 3, 4, 7, 12, 13, 14 });

        // --- HARD ROCK & METAL LEGENDS ---
        createPreset("Rainbow - Rising", { {"drive", 80.f}, {"dist_type", 3.f}, {"eq_mid", 3.f}, {"eq_high", 5.f}, {"delay_time", 0.2f}, {"delay_mix", 0.1f}, {"preset_level", -2.5f} }, { 3, 4, 7, 13 });
        createPreset("Dio - Holy Diver", { {"bst_gain", 6.f}, {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 3.f}, {"eq_mid", 4.f}, {"eq_high", 4.f}, {"preset_level", -3.5f} }, { 2, 3, 4, 7 });
        createPreset("Whitesnake - 1987", { {"ng_thresh", -42.f}, {"drive", 78.f}, {"dist_type", 4.f}, {"eq_low", 4.f}, {"eq_mid", 1.f}, {"eq_high", 4.f}, {"cho_rate", 1.f}, {"cho_mix", 0.2f}, {"delay_time", 0.45f}, {"delay_mix", 0.2f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.2f}, {"preset_level", -7.5f} }, { 0, 3, 4, 7, 12, 13, 14 });
        // EQ before the amp again, as the treble booster into an AC30. Switch the delay on for the 800 ms live solo echoes.
        createPreset("Brian May", { {"bst_gain", 8.f}, {"drive", 68.f}, {"dist_type", 3.f}, {"eq_low", -7.f}, {"eq_mid", 5.f}, {"eq_high", 5.f}, {"cho_rate", 0.5f}, {"cho_mix", 0.2f}, {"delay_time", 0.8f}, {"delay_feed", 0.3f}, {"delay_mix", 0.45f} }, { 2, 4, 3, 7, 12 }, 1, true);
        createPreset("Skid Row - Skid Row", { {"ng_thresh", -42.f}, {"bst_gain", 6.f}, {"drive", 82.f}, {"dist_type", 3.f}, {"eq_low", 3.f}, {"eq_mid", 3.f}, {"eq_high", 5.f}, {"preset_level", -3.5f} }, { 0, 2, 3, 4, 7 });
        createPreset("Skid Row - Slave to the Grind", { {"ng_thresh", -40.f}, {"drive", 80.f}, {"dist_type", 4.f}, {"eq_low", 4.f}, {"eq_mid", 1.f}, {"eq_high", 5.f}, {"preset_level", -3.f} }, { 0, 3, 4, 7 });
        // Randall: Gain 10, Bass 6, Middle 3, Treble 8, and about -8 dB around 700 Hz on the parametric EQ
        createPreset("Dimebag Darrell", { {"ng_thresh", -35.f}, {"ng_rel", 30.f}, {"drive", 92.f}, {"dist_type", 4.f}, {"eq_low", 4.f}, {"eq_mid", -9.f}, {"eq_high", 8.f}, {"preset_level", -0.5f} }, { 0, 3, 4, 7 });
        createPreset("Scorpions - Rock You Like A Hurricane", { {"drive", 80.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 3.f}, {"eq_high", 6.f}, {"preset_level", -2.5f} }, { 3, 4, 7 });
        // Hells Bells: Preamp 6, Bass 5, Middle 6, Treble 5, Presence 0
        createPreset("AC-DC", { {"drive", 58.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 3.f}, {"eq_high", 2.f} }, { 3, 4, 7 }, 2);
        // Walk This Way: Volume 6, Bass 3, Middle 8, Treble 6
        createPreset("Aerosmith", { {"drive", 55.f}, {"dist_type", 3.f}, {"eq_low", -2.f}, {"eq_mid", 6.f}, {"eq_high", 3.f}, {"preset_level", -1.f} }, { 3, 4, 7 });
        createPreset("Bon Jovi", { {"drive", 76.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 2.f}, {"eq_high", 4.f}, {"cho_rate", 1.f}, {"cho_mix", 0.3f}, {"delay_time", 0.4f}, {"delay_mix", 0.18f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.12f}, {"preset_level", -6.f} }, { 3, 4, 7, 12, 13, 14 });
        createPreset("Led Zeppelin", { {"drive", 60.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 5.f}, {"eq_high", 4.f}, {"delay_time", 0.15f}, {"delay_mix", 0.1f}, {"preset_level", -1.5f} }, { 3, 4, 7, 13 });
        createPreset("Lynyrd Skynyrd - Free Bird", { {"drive", 58.f}, {"dist_type", 3.f}, {"eq_mid", 5.f}, {"eq_high", 3.f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.1f}, {"preset_level", -6.5f} }, { 3, 4, 7, 14 });
        // Fuzz, then a Uni-Vibe. The wah is off, but ready to follow your picking.
        createPreset("Jimi Hendrix", { {"drive", 15.f}, {"dist_type", 2.f}, {"wah_mode", 1.f}, {"wah_depth", 0.8f}, {"eq_low", 3.f}, {"eq_mid", 2.f}, {"phs_rate", 1.2f}, {"phs_depth", 0.5f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.1f}, {"preset_level", -7.f} }, { 3, 9, 4, 7, 14 }, 1, true);

        // --- SHREDDERS & VIRTUOSOS ---
        // Becker's leads have a lot of top end and generous delay
        createPreset("Jason Becker - Perpetual Burn", { {"ng_thresh", -42.f}, {"drive", 80.f}, {"dist_type", 4.f}, {"eq_low", 1.f}, {"eq_mid", 4.f}, {"eq_high", 6.f}, {"delay_time", 0.35f}, {"delay_mix", 0.22f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.12f}, {"preset_level", -10.5f} }, { 0, 3, 4, 7, 13, 14 });
        createPreset("Jason Becker - Perspective", { {"ng_thresh", -45.f}, {"drive", 75.f}, {"dist_type", 4.f}, {"eq_low", 1.f}, {"eq_mid", 4.f}, {"eq_high", 5.f}, {"cho_rate", 1.f}, {"cho_mix", 0.25f}, {"delay_time", 0.4f}, {"delay_feed", 0.35f}, {"delay_mix", 0.28f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.25f}, {"preset_level", -9.f} }, { 0, 3, 4, 7, 12, 13, 14 }, 3);
        createPreset("Buckethead - Live (Clean)", { {"bst_gain", 20.f}, {"cmp_thresh", -20.f}, {"phs_rate", 0.8f}, {"phs_depth", 0.4f}, {"delay_time", 0.4f}, {"delay_mix", 0.2f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.2f}, {"preset_level", -2.5f} }, { 2, 1, 7, 9, 13, 14 });
        // Mesa Rectifier: Gain 9, Bass 5, Middle 5, Treble 7
        createPreset("Buckethead - Live (Distorted)", { {"ng_thresh", -40.f}, {"drive", 86.f}, {"dist_type", 4.f}, {"eq_low", 3.f}, {"eq_high", 4.f}, {"preset_level", -2.5f} }, { 0, 3, 4, 7 });
        createPreset("Buckethead - Soothsayer", { {"ng_thresh", -45.f}, {"drive", 82.f}, {"dist_type", 4.f}, {"eq_low", 1.f}, {"eq_mid", 3.f}, {"eq_high", 4.f}, {"wah_mode", 1.f}, {"wah_depth", 0.8f}, {"delay_time", 0.45f}, {"delay_feed", 0.35f}, {"delay_mix", 0.25f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.18f}, {"preset_level", -9.5f} }, { 0, 3, 4, 7, 13, 14 });
        createPreset("Guthrie Govan - Erotic Cakes", { {"cmp_thresh", -25.f}, {"cmp_ratio", 3.f}, {"cmp_att", 20.f}, {"drive", 66.f}, {"dist_type", 4.f}, {"eq_mid", 3.f}, {"eq_high", 1.f}, {"delay_time", 0.425f}, {"delay_mix", 0.18f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.15f}, {"preset_level", -8.5f} }, { 1, 3, 4, 7, 13, 14 });
        createPreset("Paul Gilbert - Technical Difficulties", { {"ng_thresh", -42.f}, {"bst_gain", 6.f}, {"drive", 82.f}, {"dist_type", 3.f}, {"eq_low", 2.f}, {"eq_mid", 4.f}, {"eq_high", 5.f}, {"preset_level", -4.f} }, { 0, 2, 3, 4, 7 });
        // Mesa Mark IIC+ lead: more middle than the rhythm sound, and softer highs
        createPreset("John Petrucci", { {"ng_thresh", -42.f}, {"drive", 82.f}, {"dist_type", 4.f}, {"eq_low", 3.f}, {"eq_mid", 2.f}, {"eq_high", 2.f}, {"delay_time", 0.5f}, {"delay_feed", 0.3f}, {"delay_mix", 0.2f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.1f}, {"preset_level", -9.f} }, { 0, 3, 4, 7, 13, 14 });
        // Bass 4, Middle 2.5, Treble 0, Presence 0, with a Tube Driver and an Echoplex in front
        createPreset("Eric Johnson - Cliffs of Dover", { {"bst_gain", 8.f}, {"drive", 75.f}, {"dist_type", 3.f}, {"eq_low", 1.f}, {"eq_mid", 3.f}, {"eq_high", -5.f}, {"delay_time", 0.35f}, {"delay_feed", 0.3f}, {"delay_mix", 0.18f}, {"preset_level", -2.5f} }, { 2, 3, 4, 7, 13 });

        // --- STUDIO & SYNTH EFFECTS ---
        createPreset("Tone - Pipe Organ", { {"syn_type", 1.f}, {"syn_mix", 0.7f}, {"syn_tone", 0.6f}, {"oct_semi", -12.f}, {"oct_mix", 0.6f}, {"cho_rate", 2.f}, {"cho_depth", 0.8f}, {"cho_mix", 0.5f}, {"rvb_room", 1.f}, {"rvb_damp", 0.2f}, {"rvb_mix", 0.7f}, {"preset_level", 1.5f} }, { 16, 6, 12, 14 }, 3, true);
        createPreset("Tone - Clean + Rev + Delay", { {"bst_gain", 24.f}, {"cmp_thresh", -20.f}, {"delay_time", 0.4f}, {"delay_mix", 0.3f}, {"rvb_room", 0.6f}, {"rvb_mix", 0.3f}, {"preset_level", -9.f} }, { 2, 1, 7, 13, 14 });
        createPreset("Tone - Clean + Rev", { {"bst_gain", 24.f}, {"cmp_thresh", -25.f}, {"rvb_room", 0.7f}, {"rvb_mix", 0.4f}, {"preset_level", -8.f} }, { 2, 1, 7, 14 });
        createPreset("Tone - Glitter Clean", { {"bst_gain", 24.f}, {"cmp_thresh", -30.f}, {"cho_rate", 2.5f}, {"cho_depth", 0.7f}, {"cho_mix", 0.25f}, {"delay_time", 0.35f}, {"delay_mix", 0.4f}, {"preset_level", 0.5f} }, { 2, 1, 7, 12, 13 });
        createPreset("Tone - Sitar Simulator", { {"bst_gain", 6.f}, {"ac_body", 0.f}, {"ac_air", 8.f}, {"ac_reso", 0.7f}, {"phs_rate", 6.f}, {"phs_depth", 0.4f}, {"rm_freq", 800.f}, {"rm_mix", 0.15f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.2f}, {"preset_level", -11.f} }, { 2, 9, 14, 15, 19 }, 2);
        createPreset("Tone - Acoustic + Rev", { {"bst_gain", 20.f}, {"ac_body", 6.f}, {"ac_air", 7.f}, {"ac_reso", 0.6f}, {"rvb_room", 0.5f}, {"rvb_mix", 0.2f}, {"preset_level", -24.f} }, { 2, 14, 15 });
        createPreset("Tone - Harmonizer (+3rd)", { {"ps_semi", 4.f}, {"ps_mix", 0.5f}, {"drive", 60.f}, {"dist_type", 0.f}, {"preset_level", 2.5f} }, { 3, 5, 7 });
        createPreset("Tone - Lead Sub Octave", { {"oct_semi", -12.f}, {"oct_mix", 0.5f}, {"drive", 75.f}, {"dist_type", 2.f} }, { 3, 6, 7 });
        createPreset("Tone - Tremolo Surf", { {"bst_gain", 24.f}, {"trem_rate", 6.f}, {"trem_depth", 0.8f}, {"rvb_room", 0.4f}, {"rvb_mix", 0.5f}, {"preset_level", -8.5f} }, { 2, 7, 11, 14 });
        createPreset("Tone - Pad Guitar", { {"bst_gain", 20.f}, {"cmp_thresh", -40.f}, {"cho_rate", 1.f}, {"cho_mix", 0.8f}, {"delay_time", 0.8f}, {"delay_feed", 0.7f}, {"delay_mix", 0.6f}, {"rvb_room", 1.f}, {"rvb_mix", 0.8f}, {"preset_level", -9.f} }, { 2, 1, 12, 13, 14 });
        createPreset("Tone - Lead + Reverse Delay", { {"drive", 60.f}, {"dist_type", 2.f}, {"delay_time", 0.6f}, {"delay_feed", 0.6f}, {"delay_mix", 0.7f}, {"rvb_room", 0.8f}, {"rvb_mix", 0.6f}, {"preset_level", -12.f} }, { 3, 7, 13, 14 });
        createPreset("Tone - Grunge Muff", { {"drive", 85.f}, {"dist_type", 2.f}, {"eq_low", 6.f}, {"eq_mid", -4.f}, {"eq_high", 3.f}, {"cho_rate", 1.5f}, {"cho_mix", 0.2f}, {"preset_level", -2.5f} }, { 3, 4, 7, 12 });
        createPreset("Tone - Modern DJent", { {"ng_thresh", -35.f}, {"ng_att", 1.f}, {"ng_rel", 20.f}, {"bst_gain", 6.f}, {"drive", 82.f}, {"dist_type", 4.f}, {"eq_low", 3.f}, {"eq_mid", 3.f}, {"eq_high", 6.f}, {"preset_level", -4.5f} }, { 0, 2, 3, 4, 7 });
        createPreset("Tone - High Gain Lead", { {"ng_thresh", -42.f}, {"drive", 82.f}, {"dist_type", 4.f}, {"eq_low", 1.f}, {"eq_mid", 3.f}, {"eq_high", 3.f}, {"delay_time", 0.45f}, {"delay_feed", 0.3f}, {"delay_mix", 0.25f}, {"preset_level", -4.f} }, { 0, 3, 4, 7, 13 });
        createPreset("Tone - Bass Synth", { {"oct_semi", -12.f}, {"oct_mix", 1.f}, {"cmp_thresh", -20.f}, {"preset_level", 8.5f} }, { 1, 6 });

        if (allWritten) versionFile.replaceWithText(juce::String(factoryVersion));
    }
};