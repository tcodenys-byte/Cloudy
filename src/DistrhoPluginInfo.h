#pragma once

#define DISTRHO_PLUGIN_BRAND   "byte"
#define DISTRHO_PLUGIN_NAME    "Cloudy"
#define DISTRHO_PLUGIN_URI     "urn:byte:cloudy"
#define DISTRHO_PLUGIN_CLAP_ID "com.byte.cloudy"

#define DISTRHO_PLUGIN_BRAND_ID  Byte
#define DISTRHO_PLUGIN_UNIQUE_ID Cldy

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_IS_SYNTH        1
#define DISTRHO_PLUGIN_NUM_INPUTS      2   // sidechain: L = FM In, R = SYNC In
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2   // OUT1, OUT2
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_PLUGIN_WANT_LATENCY    1
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_FILE_BROWSER        1
#define DISTRHO_UI_USER_RESIZABLE      0
#define DISTRHO_UI_DEFAULT_WIDTH       640
#define DISTRHO_UI_DEFAULT_HEIGHT      820

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "synthesizer", "stereo"
