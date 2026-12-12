#pragma once

#include <array>

namespace kaboko
{
struct Preset
{
    const char* name;
    float inGain, outGain, amount;   // dB, dB, %
    int mode;                        // 0 clean, 1 balanced, 2 bold
    float low, mid, high;            // dB
    float character;                 // dB
    float limDrive;                  // dB
};

inline const std::array<Preset, 6>& getPresets()
{
    static const std::array<Preset, 6> presets { {
        { "MIXBUS GLUE // DEFAULT",    0.f, 0.f, 100.f, 1,  0.f,  0.f, 0.f, 0.0f, 2.5f },
        { "DRUM BUS // PUNCH",         0.f, 0.f, 120.f, 2,  1.0f, 0.5f, 0.0f, 1.5f, 3.0f },
        { "VOCAL BUS // AIR",          0.f, 0.f,  80.f, 0, -1.0f, 0.5f, 0.5f, 0.0f, 1.0f },
        { "808 // WEIGHT",             0.f, 0.f, 110.f, 1,  2.5f, -1.0f, -1.0f, 1.5f, 2.0f },
        { "MASTER // TRANSPARENT",     0.f, 0.f,  50.f, 0,  0.f,  0.f, 0.f, 0.0f, 1.5f },
        { "TRAP // LOUD",              0.f, 0.f, 160.f, 2,  1.5f, 0.f, 0.f, 2.0f, 6.0f }
    } };
    return presets;
}
} // namespace kaboko
