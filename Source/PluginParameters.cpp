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

juce::AudioProcessorValueTreeState::ParameterLayout MyAmpSimAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Add every parameter here. (ID, Name, Min, Max, Default)
    // Distortion
    layout.add(std::make_unique<juce::AudioParameterFloat>("drive", "Drive", 1.0f, 100.0f, 50.0f));
    // Tremolo
    layout.add(std::make_unique<juce::AudioParameterFloat>("trem_depth", "Tremolo Depth", 0.0f, 1.0f, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("trem_rate", "Tremolo Rate", 0.1f, 20.0f, 5.0f));
    // Delay
    layout.add(std::make_unique<juce::AudioParameterFloat>("delay_time", "Delay Time", 0.01f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("delay_feed", "Delay Feedback", 0.0f, 0.9f, 0.3f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("delay_mix", "Delay Mix", 0.0f, 1.0f, 0.0f));
    // Reverb
    layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_room", "Room Size", 0.0f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_damp", "Damping", 0.0f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("rvb_mix", "Reverb Mix", 0.0f, 1.0f, 0.2f));
    // Chorus
    layout.add(std::make_unique<juce::AudioParameterFloat>("cho_rate", "Chorus Rate", 0.1f, 10.0f, 1.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("cho_depth", "Chorus Depth", 0.0f, 1.0f, 0.3f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("cho_mix", "Chorus Mix", 0.0f, 1.0f, 0.0f));
    // Flanger
    layout.add(std::make_unique<juce::AudioParameterFloat>("flg_rate", "Flanger Rate", 0.1f, 10.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("flg_depth", "Flanger Depth", 0.0f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("flg_feed", "Flanger Feedback", -0.9f, 0.9f, 0.5f));
    // Phaser
    layout.add(std::make_unique<juce::AudioParameterFloat>("phs_rate", "Phaser Rate", 0.1f, 10.0f, 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("phs_depth", "Phaser Depth", 0.0f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("phs_freq", "Phaser Center Freq", 100.0f, 2000.0f, 500.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("phs_feed", "Phaser Feedback", -0.9f, 0.9f, 0.3f));
    // Auto-Wah
    layout.add(std::make_unique<juce::AudioParameterFloat>("wah_rate", "Wah LFO Rate", 0.1f, 10.0f, 2.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("wah_depth", "Wah Depth", 0.0f, 1.0f, 0.8f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("wah_q", "Wah Resonance", 1.0f, 10.0f, 5.0f));
    // LFO sweeps by itself at the LFO rate. Envelope follows how hard you pick, and uses the sensitivity instead.
    layout.add(std::make_unique<juce::AudioParameterChoice>("wah_mode", "Wah Mode", juce::StringArray{ "LFO", "Envelope" }, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>("wah_sens", "Env Sensitivity", 0.0f, 1.0f, 0.5f));
    // Compressor
    layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_thresh", "Comp Threshold", -60.0f, 0.0f, -20.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_ratio", "Comp Ratio", 1.0f, 20.0f, 4.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_att", "Comp Attack", 1.0f, 100.0f, 10.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("cmp_rel", "Comp Release", 10.0f, 1000.0f, 100.0f));
    // Boost
    layout.add(std::make_unique<juce::AudioParameterFloat>("bst_gain", "Boost (dB)", 0.0f, 24.0f, 0.0f));
    // EQ
    layout.add(std::make_unique<juce::AudioParameterFloat>("eq_low", "Low (dB)", -15.0f, 15.0f, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("eq_mid", "Mid (dB)", -15.0f, 15.0f, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("eq_high", "High (dB)", -15.0f, 15.0f, 0.0f));
    // Noise Gate
    layout.add(std::make_unique<juce::AudioParameterFloat>("ng_thresh", "Gate Threshold", -60.0f, 0.0f, -20.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("ng_ratio", "Gate Ratio", 1.0f, 20.0f, 4.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("ng_att", "Gate Attack", 1.0f, 100.0f, 10.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("ng_rel", "Gate Release", 10.0f, 1000.0f, 100.0f));
    // Pitch Shifter (Snaps strictly to 1-semitone steps)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "ps_semi", "Semitones",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>("ps_mix", "Pitch Mix", 0.0f, 1.0f, 0.0f));
    // Octaver (Snaps strictly to 12-semitone octave steps)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "oct_semi", "Octave Semitones",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 12.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>("oct_mix", "Octave Mix", 0.0f, 1.0f, 0.0f));
    // Acoustic
    layout.add(std::make_unique<juce::AudioParameterFloat>("ac_body", "Body Resonance", 0.0f, 15.0f, 5.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("ac_air", "String Air", 0.0f, 15.0f, 5.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("ac_reso", "Wood Mix", 0.0f, 1.0f, 0.3f));
    // Synth
    layout.add(std::make_unique<juce::AudioParameterChoice>("syn_type", "Waveform", juce::StringArray{ "Sine", "Square", "Saw" }, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>("syn_mix", "Synth Mix", 0.0f, 1.0f, 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("syn_tone", "Synth Tone", 0.0f, 1.0f, 1.0f));

    // Looper 
    layout.add(std::make_unique<juce::AudioParameterChoice>("loop_state", "State", juce::StringArray{ "Stop", "Record", "Play", "Dub" }, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>("loop_level", "Loop Vol", 0.0f, 1.0f, 0.8f));

    // Bitcrusher
    layout.add(std::make_unique<juce::AudioParameterFloat>("bc_bits", "Bit Depth", 2.0f, 24.0f, 8.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("bc_down", "Downsample", 1.0f, 50.0f, 10.0f));

    // Ring Modulator
    layout.add(std::make_unique<juce::AudioParameterFloat>("rm_freq", "Ring Freq", 20.0f, 2000.0f, 500.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("rm_mix", "Ring Mix", 0.0f, 1.0f, 0.5f));

    // Master Volume
    layout.add(std::make_unique<juce::AudioParameterFloat>("master_vol", "Master Volume", 0.0f, 3.0f, 1.0f));

    // Evens out the volume between presets, so that switching never needs the master volume
    layout.add(std::make_unique<juce::AudioParameterFloat>("preset_level", "Preset Level (dB)", -24.0f, 24.0f, 0.0f));

    // Input: Mono sends input 1 to both sides, Stereo keeps both inputs
    layout.add(std::make_unique<juce::AudioParameterChoice>("input_mode", "Input Mode", juce::StringArray{ "Mono", "Stereo" }, 0));

    // Distortion Type. Add new ones at the end: saved presets keep the number.
    layout.add(std::make_unique<juce::AudioParameterChoice>("dist_type", "Type", juce::StringArray{ "Tube", "Overdrive", "Fuzz", "British Amp", "High Gain" }, 0));

    // Bypass Switches (True = Off/Bypassed)
    for (int i = 0; i < numSlots; ++i)
        layout.add(std::make_unique<juce::AudioParameterBool>("byp_" + juce::String(i), getPedalNames()[i] + " Bypass", true));

    return layout;
}
