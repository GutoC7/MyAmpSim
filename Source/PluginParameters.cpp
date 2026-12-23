// The list of knobs and switches the DAW sees
#include "PluginProcessor.h"

const juce::StringArray& MyAmpSimAudioProcessor::getPedalNames()
{
    static const juce::StringArray names{
        "Gate", "Comp", "Boost", "Dist", "EQ", "Pitch", "Oct", "Cab",
        "Wah", "Phas", "Flng", "Trem", "Cho", "Dly", "Rvb", "Acoust", "Synth", "Loop", "Crush", "Ring"
    };
    return names;
}

const std::array<MyAmpSimAudioProcessor::PedalControls, 20>& MyAmpSimAudioProcessor::getPedalControls()
{
    static const std::array<PedalControls, 20> controls{ {
        { { "ng_thresh", "ng_ratio", "ng_att", "ng_rel" }, {} },
        { { "cmp_thresh", "cmp_ratio", "cmp_att", "cmp_rel" }, {} },
        { { "bst_gain" }, {} },
        { { "drive" }, "dist_type" },
        { { "eq_low", "eq_mid", "eq_high" }, {} },
        { { "ps_semi", "ps_mix" }, {} },
        { { "oct_semi", "oct_mix" }, {} },
        { {}, {} }, // The cabinet has its own menu
        { { "wah_rate", "wah_sens", "wah_depth", "wah_q" }, "wah_mode" },
        { { "phs_rate", "phs_depth", "phs_freq", "phs_feed" }, {} },
        { { "flg_rate", "flg_depth", "flg_feed" }, {} },
        { { "trem_depth", "trem_rate" }, {} },
        { { "cho_rate", "cho_depth", "cho_mix" }, {} },
        { { "delay_time", "delay_feed", "delay_mix" }, {} },
        { { "rvb_room", "rvb_damp", "rvb_mix" }, {} },
        { { "ac_body", "ac_air", "ac_reso" }, {} },
        { { "syn_mix", "syn_tone" }, "syn_type" },
        { { "loop_level" }, "loop_state" },
        { { "bc_bits", "bc_down" }, {} },
        { { "rm_freq", "rm_mix" }, {} }
    } };
    static_assert(std::tuple_size_v<std::decay_t<decltype(controls)>> == numSlots);
    return controls;
}

juce::AudioProcessorValueTreeState::ParameterLayout MyAmpSimAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Add every knob here
    const auto knob = [&layout](const char* id, const char* name, float min, float max, float defaultValue) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(id, name, min, max, defaultValue));
        };

    // Distortion
    knob("drive", "Drive", 1.0f, 100.0f, 50.0f);
    // Tremolo
    knob("trem_depth", "Tremolo Depth", 0.0f, 1.0f, 0.0f);
    knob("trem_rate", "Tremolo Rate", 0.1f, 20.0f, 5.0f);
    // Delay
    knob("delay_time", "Delay Time", 0.01f, 1.0f, 0.5f);
    knob("delay_feed", "Delay Feedback", 0.0f, 0.9f, 0.3f);
    knob("delay_mix", "Delay Mix", 0.0f, 1.0f, 0.0f);
    // Reverb
    knob("rvb_room", "Room Size", 0.0f, 1.0f, 0.5f);
    knob("rvb_damp", "Damping", 0.0f, 1.0f, 0.5f);
    knob("rvb_mix", "Reverb Mix", 0.0f, 1.0f, 0.2f);
    // Chorus
    knob("cho_rate", "Chorus Rate", 0.1f, 10.0f, 1.5f);
    knob("cho_depth", "Chorus Depth", 0.0f, 1.0f, 0.3f);
    knob("cho_mix", "Chorus Mix", 0.0f, 1.0f, 0.0f);
    // Flanger
    knob("flg_rate", "Flanger Rate", 0.1f, 10.0f, 0.5f);
    knob("flg_depth", "Flanger Depth", 0.0f, 1.0f, 0.5f);
    knob("flg_feed", "Flanger Feedback", -0.9f, 0.9f, 0.5f);
    // Phaser
    knob("phs_rate", "Phaser Rate", 0.1f, 10.0f, 1.0f);
    knob("phs_depth", "Phaser Depth", 0.0f, 1.0f, 0.5f);
    knob("phs_freq", "Phaser Center Freq", 100.0f, 2000.0f, 500.0f);
    knob("phs_feed", "Phaser Feedback", -0.9f, 0.9f, 0.3f);
    // Auto-Wah
    knob("wah_rate", "Wah LFO Rate", 0.1f, 10.0f, 2.0f);
    knob("wah_depth", "Wah Depth", 0.0f, 1.0f, 0.8f);
    knob("wah_q", "Wah Resonance", 1.0f, 10.0f, 5.0f);
    // LFO sweeps by itself at the LFO rate. Envelope follows how hard you pick, and uses the sensitivity instead.
    layout.add(std::make_unique<juce::AudioParameterChoice>("wah_mode", "Wah Mode", juce::StringArray{ "LFO", "Envelope" }, 0));
    knob("wah_sens", "Env Sensitivity", 0.0f, 1.0f, 0.5f);
    // Compressor
    knob("cmp_thresh", "Comp Threshold", -60.0f, 0.0f, -20.0f);
    knob("cmp_ratio", "Comp Ratio", 1.0f, 20.0f, 4.0f);
    knob("cmp_att", "Comp Attack", 1.0f, 100.0f, 10.0f);
    knob("cmp_rel", "Comp Release", 10.0f, 1000.0f, 100.0f);
    // Boost
    knob("bst_gain", "Boost (dB)", 0.0f, 24.0f, 0.0f);
    // EQ
    knob("eq_low", "Low (dB)", -15.0f, 15.0f, 0.0f);
    knob("eq_mid", "Mid (dB)", -15.0f, 15.0f, 0.0f);
    knob("eq_high", "High (dB)", -15.0f, 15.0f, 0.0f);
    // Noise Gate
    knob("ng_thresh", "Gate Threshold", -60.0f, 0.0f, -20.0f);
    knob("ng_ratio", "Gate Ratio", 1.0f, 20.0f, 4.0f);
    knob("ng_att", "Gate Attack", 1.0f, 100.0f, 10.0f);
    knob("ng_rel", "Gate Release", 10.0f, 1000.0f, 100.0f);
    // Pitch Shifter (Snaps strictly to 1-semitone steps)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "ps_semi", "Semitones",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 0.0f));

    knob("ps_mix", "Pitch Mix", 0.0f, 1.0f, 0.0f);
    // Octaver (Snaps strictly to 12-semitone octave steps)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "oct_semi", "Octave Semitones",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 12.0f), 0.0f));

    knob("oct_mix", "Octave Mix", 0.0f, 1.0f, 0.0f);
    // Acoustic
    knob("ac_body", "Body Resonance", 0.0f, 15.0f, 5.0f);
    knob("ac_air", "String Air", 0.0f, 15.0f, 5.0f);
    knob("ac_reso", "Wood Mix", 0.0f, 1.0f, 0.3f);
    // Synth
    layout.add(std::make_unique<juce::AudioParameterChoice>("syn_type", "Waveform", juce::StringArray{ "Sine", "Square", "Saw" }, 1));
    knob("syn_mix", "Synth Mix", 0.0f, 1.0f, 0.5f);
    knob("syn_tone", "Synth Tone", 0.0f, 1.0f, 1.0f);

    // Looper 
    layout.add(std::make_unique<juce::AudioParameterChoice>("loop_state", "State", juce::StringArray{ "Stop", "Record", "Play", "Dub" }, 0));
    knob("loop_level", "Loop Vol", 0.0f, 1.0f, 0.8f);

    // Bitcrusher
    knob("bc_bits", "Bit Depth", 2.0f, 24.0f, 8.0f);
    knob("bc_down", "Downsample", 1.0f, 50.0f, 10.0f);

    // Ring Modulator
    knob("rm_freq", "Ring Freq", 20.0f, 2000.0f, 500.0f);
    knob("rm_mix", "Ring Mix", 0.0f, 1.0f, 0.5f);

    // Master Volume
    knob("master_vol", "Master Volume", 0.0f, 3.0f, 1.0f);

    // Evens out the volume between presets, so that switching never needs the master volume
    knob("preset_level", "Preset Level (dB)", -24.0f, 24.0f, 0.0f);

    // Input: Mono sends input 1 to both sides, Stereo keeps both inputs
    layout.add(std::make_unique<juce::AudioParameterChoice>("input_mode", "Input Mode", juce::StringArray{ "Mono", "Stereo" }, 0));

    // Distortion Type. Add new ones at the end: saved presets keep the number.
    layout.add(std::make_unique<juce::AudioParameterChoice>("dist_type", "Type", juce::StringArray{ "Tube", "Overdrive", "Fuzz", "British Amp", "High Gain" }, 0));

    // Bypass Switches (True = Off/Bypassed)
    for (int i = 0; i < numSlots; ++i)
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_" + juce::String(i), getPedalNames()[i] + " Bypass", true));

    return layout;
}
