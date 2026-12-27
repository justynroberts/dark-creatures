// Dark Creatures core: the single source of truth for every parameter.
// The plugin, the editor layout, the MIDI map and the tests are all generated from this table.
#pragma once

namespace darkcreatures {

enum Param {
    // voice
    pOscMix, pFmRatio, pFmIndex, pFmFeedback, pDrift,
    pCutoff, pReso, pKeyTrack, pEnvCutoff, pEnvIndex,
    pBody, pTIndex, pTFeedback, pTCutoff, pTReso, pTBlend,
    pAmpA, pAmpD, pAmpS, pAmpR,
    pModA, pModD, pModS, pModR,
    pLfoRate, pLfoCutoff, pLfoTangent,
    pRoamAmt, pRoamRate,
    pVolume, pWidth,
    // effects
    pDriveOn, pDriveAmt, pDriveTone, pDriveTan,
    pCrushOn, pCrushBits, pCrushRate,
    pToneOn, pToneLow, pToneHigh,
    pWobbleOn, pWobbleDepth, pWobbleRate, pWobbleFlutter, pWobbleTan,
    pChorusOn, pChorusDepth, pChorusRate, pChorusMix,
    pPhaserOn, pPhaserRate, pPhaserDepth, pPhaserMix,
    pDelayOn, pDelayTime, pDelayFeedback, pDelayMix,
    pReverbOn, pReverbSize, pReverbDamp, pReverbShimmer, pReverbMix, pReverbTan, pReverbFreeze,
    pNoiseOn, pNoiseHiss, pNoiseCrackle,
    pPumpOn, pPumpDepth, pPumpDiv,
    // operators 3 and 4, added in 0.8: new parameters go at the end so hosts keep the order they know
    pOpsOn, pOpsRoute, pOpsDetune,
    pOp3Ratio, pOp3Level, pOp3Decay, pOp3Sustain,
    pOp4Ratio, pOp4Level, pOp4Decay, pOp4Sustain,
    P_COUNT
};

enum Kind { kKnob, kToggle, kChoice, kSwitch }; // kToggle = section power, kSwitch = latch inside a section

struct ParamDef {
    const char* id;      // stable identifier saved in sessions: never rename
    const char* label;   // short panel legend
    const char* name;    // full name shown to the host
    const char* group;   // panel section
    float min, max, def;
    float mid;           // value at knob centre (0 = linear)
    const char* unit;
    Kind kind;
    int cc;              // factory MIDI CC (-1 = none)
    float step = 0.0f;   // smallest move (0 = continuous)
};

// clang-format off
inline const ParamDef kParams[P_COUNT] = {
    {"oscMix",      "BLEND",   "Osc Blend",          "OSC",     0.0f,    1.0f,     0.35f,  0, "",   kKnob,  -1},
    {"fmRatio",     "RATIO",   "FM Ratio",           "OSC",     0.5f,    8.0f,     1.0f,   2.0f, "x", kKnob, -1},
    {"fmIndex",     "INDEX",   "FM Index",           "OSC",     0.0f,    8.0f,     1.6f,   0, "",   kKnob,  -1},
    {"fmFeedback",  "FEEDBK",  "FM Feedback",        "OSC",     0.0f,    1.1f,     0.25f,  0, "",   kKnob,  -1},
    {"drift",       "DRIFT",   "Pitch Drift",        "OSC",     0.0f,    1.0f,     0.25f,  0, "",   kKnob,  -1},

    {"cutoff",      "CUTOFF",  "Filter Cutoff",      "FILTER",  40.0f,   16000.0f, 1800.0f, 1000.0f, "Hz", kKnob, 74},
    {"reso",        "RESO",    "Filter Resonance",   "FILTER",  0.0f,    1.0f,     0.35f,  0, "",   kKnob,  71},
    {"keyTrack",    "KEY",     "Filter Key Track",   "FILTER",  0.0f,    1.0f,     0.4f,   0, "",   kKnob,  -1},
    {"envCutoff",   "ENV",     "Env to Cutoff",      "FILTER",  -1.0f,   1.0f,     0.3f,   0, "",   kKnob,  -1},
    {"envIndex",    "ENV IDX", "Env to FM Index",    "FILTER",  0.0f,    8.0f,     1.0f,   0, "",   kKnob,  -1},

    {"body",        "BODY",    "Body Level",         "TANGENT", 0.0f,    1.0f,     1.0f,   0, "",   kKnob,  -1},
    {"tIndex",      "T INDEX", "Tangent: Index",     "TANGENT", -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},
    {"tFeedback",   "T FEEDBK","Tangent: Feedback",  "TANGENT", -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},
    {"tCutoff",     "T CUTOFF","Tangent: Cutoff",    "TANGENT", -2.0f,   2.0f,     0.6f,   0, "",   kKnob,  -1},
    {"tReso",       "T RESO",  "Tangent: Resonance", "TANGENT", -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},
    {"tBlend",      "T BLEND", "Tangent: Osc Blend", "TANGENT", -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},

    {"ampA",        "ATTACK",  "Amp Attack",         "AMP",     0.001f,  20.0f,     0.006f, 0.3f, "s", kKnob, 73},
    {"ampD",        "DECAY",   "Amp Decay",          "AMP",     0.01f,   30.0f,     0.9f,   0.8f, "s", kKnob, -1},
    {"ampS",        "SUSTAIN", "Amp Sustain",        "AMP",     0.0f,    1.0f,     0.55f,  0, "",   kKnob,  -1},
    {"ampR",        "RELEASE", "Amp Release",        "AMP",     0.01f,   30.0f,     0.6f,   0.8f, "s", kKnob, 72},

    {"modA",        "ATTACK",  "Mod Attack",         "MOD",     0.001f,  20.0f,     0.004f, 0.3f, "s", kKnob, -1},
    {"modD",        "DECAY",   "Mod Decay",          "MOD",     0.01f,   30.0f,     0.7f,   0.8f, "s", kKnob, -1},
    {"modS",        "SUSTAIN", "Mod Sustain",        "MOD",     0.0f,    1.0f,     0.15f,  0, "",   kKnob,  -1},
    {"modR",        "RELEASE", "Mod Release",        "MOD",     0.01f,   30.0f,     0.5f,   0.8f, "s", kKnob, -1},

    {"lfoRate",     "RATE",    "LFO Rate",           "LFO",     0.01f,   20.0f,    0.6f,   2.0f, "Hz", kKnob, -1},
    {"lfoCutoff",   "TO CUT",  "LFO to Cutoff",      "LFO",     0.0f,    1.0f,     0.0f,   0, "",   kKnob,  -1},
    {"lfoTangent",  "TO TAN",  "LFO to Tangents",    "LFO",     0.0f,    1.0f,     0.0f,   0, "",   kKnob,  1},

    {"roamAmt",     "AMOUNT",  "Tangent Roam Amount","ROAM",    0.0f,    1.0f,     0.0f,   0, "",   kKnob,  -1},
    {"roamRate",    "RATE",    "Tangent Roam Rate",  "ROAM",    0.01f,   1.0f,     0.07f,  0.1f, "Hz", kKnob, -1},

    {"volume",      "VOLUME",  "Volume",             "OUT",     -36.0f,  6.0f,     -6.0f,  0, "dB", kKnob, 7},
    {"width",       "WIDTH",   "Stereo Width",       "OUT",     0.0f,    2.0f,     1.0f,   0, "",   kKnob,  -1},

    {"driveOn",     "DRIVE",   "Drive On",           "DRIVE",   0, 1, 1, 0, "", kToggle, -1},
    {"driveAmt",    "AMOUNT",  "Drive Amount",       "DRIVE",   0.0f,    1.0f,     0.22f,  0, "",   kKnob,  -1},
    {"driveTone",   "TONE",    "Drive Tone",         "DRIVE",   0.0f,    1.0f,     0.6f,   0, "",   kKnob,  -1},
    {"driveTan",    "T DRIVE", "Tangent: Drive",     "DRIVE",   -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},

    {"crushOn",     "CRUSH",   "Crush On",           "CRUSH",   0, 1, 0, 0, "", kToggle, -1},
    {"crushBits",   "BITS",    "Crush Bits",         "CRUSH",   4.0f,    16.0f,    10.0f,  0, "bit", kKnob, -1},
    {"crushRate",   "RATE",    "Crush Sample Rate",  "CRUSH",   1000.0f, 44100.0f, 12000.0f, 8000.0f, "Hz", kKnob, -1},

    {"toneOn",      "RADIO",   "Radio On",           "RADIO",   0, 1, 1, 0, "", kToggle, -1},
    {"toneLow",     "LOW CUT", "Radio Low Cut",      "RADIO",   20.0f,   1000.0f,  110.0f, 150.0f, "Hz", kKnob, -1},
    {"toneHigh",    "HI CUT",  "Radio High Cut",     "RADIO",   800.0f,  18000.0f, 6500.0f, 4000.0f, "Hz", kKnob, -1},

    {"wobbleOn",    "WOBBLE",  "Wobble On",          "WOBBLE",  0, 1, 1, 0, "", kToggle, -1},
    {"wobbleDepth", "DEPTH",   "Wobble Depth",       "WOBBLE",  0.0f,    1.0f,     0.3f,   0, "",   kKnob,  -1},
    {"wobbleRate",  "RATE",    "Wobble Rate",        "WOBBLE",  0.1f,    4.0f,     0.7f,   1.0f, "Hz", kKnob, -1},
    {"wobbleFlutter","FLUTTER","Wobble Flutter",     "WOBBLE",  0.0f,    1.0f,     0.2f,   0, "",   kKnob,  -1},
    {"wobbleTan",   "T WOBBLE","Tangent: Wobble",    "WOBBLE",  -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},

    {"chorusOn",    "CHORUS",  "Chorus On",          "CHORUS",  0, 1, 0, 0, "", kToggle, -1},
    {"chorusDepth", "DEPTH",   "Chorus Depth",       "CHORUS",  0.0f,    1.0f,     0.4f,   0, "",   kKnob,  -1},
    {"chorusRate",  "RATE",    "Chorus Rate",        "CHORUS",  0.05f,   5.0f,     0.5f,   1.0f, "Hz", kKnob, -1},
    {"chorusMix",   "MIX",     "Chorus Mix",         "CHORUS",  0.0f,    1.0f,     0.4f,   0, "",   kKnob,  93},

    {"phaserOn",    "PHASER",  "Phaser On",          "PHASER",  0, 1, 0, 0, "", kToggle, -1},
    {"phaserRate",  "RATE",    "Phaser Rate",        "PHASER",  0.02f,   5.0f,     0.25f,  0.6f, "Hz", kKnob, -1},
    {"phaserDepth", "DEPTH",   "Phaser Depth",       "PHASER",  0.0f,    1.0f,     0.6f,   0, "",   kKnob,  -1},
    {"phaserMix",   "MIX",     "Phaser Mix",         "PHASER",  0.0f,    1.0f,     0.4f,   0, "",   kKnob,  -1},

    {"delayOn",     "DELAY",   "Delay On",           "DELAY",   0, 1, 0, 0, "", kToggle, -1},
    {"delayTime",   "TIME",    "Delay Time",         "DELAY",   20.0f,   1500.0f,  380.0f, 300.0f, "ms", kKnob, -1},
    {"delayFeedback","FEEDBK", "Delay Feedback",     "DELAY",   0.0f,    0.95f,    0.35f,  0, "",   kKnob,  -1},
    {"delayMix",    "MIX",     "Delay Mix",          "DELAY",   0.0f,    1.0f,     0.25f,  0, "",   kKnob,  -1},

    {"reverbOn",    "REVERB",  "Reverb On",          "REVERB",  0, 1, 1, 0, "", kToggle, -1},
    {"reverbSize",  "SIZE",    "Reverb Size",        "REVERB",  0.0f,    1.0f,     0.55f,  0, "",   kKnob,  -1},
    {"reverbDamp",  "DAMP",    "Reverb Damping",     "REVERB",  0.0f,    1.0f,     0.6f,   0, "",   kKnob,  -1},
    {"reverbShimmer","SHIMMER","Reverb Shimmer",     "REVERB",  0.0f,    1.0f,     0.0f,   0, "",   kKnob,  -1},
    {"reverbMix",   "MIX",     "Reverb Mix",         "REVERB",  0.0f,    1.0f,     0.2f,   0, "",   kKnob,  91},
    {"reverbTan",   "T SIZE",  "Tangent: Reverb Size","REVERB", -2.0f,   2.0f,     0.0f,   0, "",   kKnob,  -1},
    {"reverbFreeze","FREEZE",  "Reverb Freeze",      "REVERB",  0, 1, 0, 0, "", kSwitch, 66},

    {"noiseOn",     "NOISE",   "Noise On",           "NOISE",   0, 1, 0, 0, "", kToggle, -1},
    {"noiseHiss",   "HISS",    "Noise Hiss",         "NOISE",   0.0f,    1.0f,     0.25f,  0, "",   kKnob,  -1},
    {"noiseCrackle","CRACKLE", "Noise Crackle",      "NOISE",   0.0f,    1.0f,     0.35f,  0, "",   kKnob,  -1},

    {"pumpOn",      "PUMP",    "Pump On",            "PUMP",    0, 1, 0, 0, "", kToggle, -1},
    {"pumpDepth",   "DEPTH",   "Pump Depth",         "PUMP",    0.0f,    1.0f,     0.5f,   0, "",   kKnob,  -1},
    {"pumpDiv",     "EVERY",   "Pump Division",      "PUMP",    0.0f,    2.0f,     1.0f,   0, "",   kChoice, -1},

    {"opsOn",       "OPS 3+4", "Operators 3 and 4 On","OPS",    0, 1, 0, 0, "", kToggle, -1},
    {"opsRoute",    "ROUTE",   "Operator Route",     "OPS",     0.0f,    3.0f,     0.0f,   0, "",   kChoice, -1},
    {"opsDetune",   "DETUNE",  "Operators 3 and 4 Detune","OPS",0.0f,    30.0f,    3.0f,   0, "ct", kKnob,  -1},
    {"op3Ratio",    "RATIO",   "Op 3 Ratio",         "OP 3",    0.25f,   16.0f,    1.0f,   2.0f, "x", kKnob, -1, 0.25f},
    {"op3Level",    "LEVEL",   "Op 3 Level",         "OP 3",    0.0f,    1.0f,     0.7f,   0, "",   kKnob,  -1},
    {"op3Decay",    "DECAY",   "Op 3 Decay",         "OP 3",    0.01f,   30.0f,    1.0f,   0.8f, "s", kKnob, -1},
    {"op3Sustain",  "SUSTAIN", "Op 3 Sustain",       "OP 3",    0.0f,    1.0f,     1.0f,   0, "",   kKnob,  -1},
    {"op4Ratio",    "RATIO",   "Op 4 Ratio",         "OP 4",    0.25f,   16.0f,    1.0f,   2.0f, "x", kKnob, -1, 0.25f},
    {"op4Level",    "LEVEL",   "Op 4 Level",         "OP 4",    0.0f,    1.0f,     0.25f,  0, "",   kKnob,  -1},
    {"op4Decay",    "DECAY",   "Op 4 Decay",         "OP 4",    0.01f,   30.0f,    0.3f,   0.8f, "s", kKnob, -1},
    {"op4Sustain",  "SUSTAIN", "Op 4 Sustain",       "OP 4",    0.0f,    1.0f,     0.2f,   0, "",   kKnob,  -1},
};
// clang-format on

inline const char* const kPumpDivNames[3] = {"1/2", "1/4", "1/8"};

// How the four operators feed each other. 1 and 2 are the original pair.
enum OpsRoute { rPairs, rStack, rBranch, rFan };
inline const char* const kRouteNames[4] = {"PAIRS",   // 2>1 beside 4>3
                                           "STACK",   // 4>3>2>1
                                           "BRANCH",  // 2>1 and 4>3>1
                                           "FAN"};    // 2, 3 and 4 all >1
inline const char* const* choiceNames(int param) { return param == pOpsRoute ? kRouteNames : kPumpDivNames; }

} // namespace darkcreatures
