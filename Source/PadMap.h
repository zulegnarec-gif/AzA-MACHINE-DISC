#pragma once
#include "ScratchPatterns.h"

// Los 20 pads de la imagen, de izquierda a derecha y de arriba abajo.
// Un pad con pattern >= 0 lanza una técnica; con cue >= 0 salta a ese punto del disco.
namespace aza
{
struct PadInfo { const char* number; const char* label; bool red; int pattern; int cue; };

constexpr int numPads = 20;
constexpr int numCues = 12;
constexpr int firstPadNote = 36; // C1 en la mayoría de controladores

inline const PadInfo& padInfo (int index)
{
    static const PadInfo pads[numPads] = {
        { "1",  "1",        true,  -1,        0 },  { "2",  "BABY",     false, Baby,      -1 },
        { "3",  "CRIPMAT",  false, Transform, -1 }, { "4",  "4",        true,  -1,        1 },
        { "4",  "REVERSE",  false, Reverse,   -1 },

        { "5",  "CUE   2",  false, -1,        2 },  { "8",  "CUE   2",  true,  -1,        3 },
        { "5",  "3",        false, -1,        4 },  { "6",  "ORBIT",    false, Orbit,     -1 },
        { "10", "Q",        true,  -1,        5 },

        { "",   "5",        true,  -1,        6 },  { "7",  "CHIRP FX", false, Chirp,     -1 },
        { "8",  "8",        true,  -1,        7 },  { "9",  "FLARE",    false, Flare,     -1 },
        { "10", "REVERSE",  false, Reverse,   -1 },

        { "9",  "6",        false, -1,        8 },  { "10", "CUE   7",  true,  -1,        9 },
        { "11", "TEAR",     false, Tear,      -1 }, { "12", "FREEHAND", false, Freehand,  -1 },
        { "13", "YX",       true,  -1,        10 } };
    return pads[index];
}
}
