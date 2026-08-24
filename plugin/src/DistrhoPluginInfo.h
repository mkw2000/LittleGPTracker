#ifndef PIGGY_DISTRHO_PLUGIN_INFO_H
#define PIGGY_DISTRHO_PLUGIN_INFO_H

#define DISTRHO_PLUGIN_BRAND "LittleGPTracker"
#define DISTRHO_PLUGIN_NAME "Piggy"
#define DISTRHO_PLUGIN_URI "https://github.com/mkw2000/LittleGPTracker#piggy"
#define DISTRHO_PLUGIN_CLAP_ID "io.github.mkw2000.piggy"

#define DISTRHO_PLUGIN_BRAND_ID MkW2
#define DISTRHO_PLUGIN_UNIQUE_ID Pggy

#define DISTRHO_PLUGIN_HAS_UI 1
#define DISTRHO_PLUGIN_IS_RT_SAFE 1
#define DISTRHO_PLUGIN_IS_SYNTH 1
#define DISTRHO_PLUGIN_NUM_INPUTS 0
#define DISTRHO_PLUGIN_NUM_OUTPUTS 18
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS 1
#define DISTRHO_PLUGIN_WANT_STATE 1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1

#define DISTRHO_UI_USE_NANOVG 1
#define DISTRHO_UI_USER_RESIZABLE 1
#define DISTRHO_UI_DEFAULT_WIDTH 960
#define DISTRHO_UI_DEFAULT_HEIGHT 720
#define DISTRHO_UI_FILE_BROWSER 1

enum PiggyParameterId {
    kPiggyParameterOutputMode = 0,
    kPiggyParameterTranspose,
    kPiggyParameterLevel,
    kPiggyParameterPlayhead,
    kPiggyParameterTableLane1,
    kPiggyParameterTableLane2,
    kPiggyParameterTableLane3,
    kPiggyParameterSelectedPhrase,
    kPiggyParameterSelectedChain,
    kPiggyParameterSelectedTable,
    kPiggyParameterLauncherMode,
    kPiggyParameterGateMode,
    kPiggyParameterLaunchQuantize,
    kPiggyParameterTriggerBaseNote,
    kPiggyParameterMacro1,
    kPiggyParameterMacro2,
    kPiggyParameterMacro3,
    kPiggyParameterMacro4,
    kPiggyParameterMacro5,
    kPiggyParameterMacro6,
    kPiggyParameterMacro7,
    kPiggyParameterMacro8,
    kPiggyParameterActivePhrase,
    kPiggyParameterActiveChainRow,
    kPiggyParameterMidiChannel,
    kPiggyParameterMidiVelocity,
    kPiggyParameterMidiLength,
    kPiggyParameterCount
};

enum PiggyOutputMode {
    kPiggyOutputAudio = 0,
    kPiggyOutputMidi,
    kPiggyOutputHybrid
};

#define PIGGY_STATE_PHRASE "phrase"
#define PIGGY_STATE_SAMPLE_PATH "sample_path"
#define PIGGY_STATE_SAMPLE_BLOB "sample_blob"
#define PIGGY_STATE_TABLE "table"
#define PIGGY_STATE_PROJECT_PATH "project_path"
#define PIGGY_STATE_PROJECT_BLOB "project_blob"
#define PIGGY_STATE_PROJECT_ASSETS "project_assets"
#define PIGGY_STATE_MODE "mode"
#define PIGGY_STATE_PROGRAM "part_program"
#define PIGGY_STATE_SAMPLE_EDITOR "sample_editor"
#define PIGGY_STATE_PART_PROJECT_PATH "part_project_path"

enum PiggyStateId {
    kPiggyStatePhrase = 0,
    kPiggyStateSamplePath,
    kPiggyStateSampleBlob,
    kPiggyStateTable,
    kPiggyStateProjectPath,
    kPiggyStateProjectBlob,
    kPiggyStateProjectAssets,
    kPiggyStateMode,
    kPiggyStateProgram,
    kPiggyStateSampleEditor,
    kPiggyStatePartProjectPath,
    kPiggyStateCount
};

#endif
