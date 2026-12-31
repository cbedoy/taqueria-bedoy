// The numbers that give each amp and cabinet its character. All of them are
// original voicings, not copies of a particular product.
#pragma once

#include <array>

namespace taqueria::macha
{
struct AmpModel
{
    int stages;                          // preamp stages in series
    float minDriveDb, maxDriveDb;        // total preamp gain over the Gain knob's range
    float inputCutHz;                    // lows removed before the first stage
    float pushHz, pushDb;                // mids pushed into the distortion
    float couplingHz, smoothHz;          // high-pass and low-pass after every stage
    float bias;                          // asymmetry: adds even harmonics
    float bassHz, midHz, trebleHz;       // where the tone controls act
    float voiceHz, voiceDb, voiceQ;      // fixed curve after the distortion
    float warmthDb;                      // lows restored after the distortion
    std::array<float, 5> levelDb;        // makes amps equally loud, at Gain 0, 25, 50, 75 and 100 %
};

// The order matches the "amp" parameter and must not change.
inline constexpr std::array<AmpModel, 6> ampModels { {
    // Clean
    { 2, 0, 22, 30, 1500, 1.0f, 15, 14000, 0.15f, 110, 500, 2800, 420, -3.0f, 0.6f, 0.0f, { 11.8f, 6.2f, 0.8f, -4.2f, -8.2f } },
    // Alternative
    { 2, 12, 42, 60, 1000, 2.0f, 25, 11000, 0.30f, 120, 600, 2600, 700, 1.5f, 0.7f, 2.5f, { -1.3f, -7.6f, -11.8f, -14.4f, -15.7f } },
    // Classic Rock
    { 3, 16, 54, 90, 900, 3.5f, 40, 9500, 0.28f, 120, 700, 2500, 750, 2.5f, 0.7f, 4.5f, { -5.2f, -11.3f, -14.4f, -15.9f, -16.6f } },
    // Punk Rock
    { 3, 26, 62, 120, 1100, 4.0f, 60, 9000, 0.22f, 130, 800, 2600, 1200, 2.0f, 0.7f, 8.5f, { -12.3f, -14.8f, -16.0f, -16.6f, -16.9f } },
    // Hardcore
    { 4, 32, 72, 150, 850, 4.5f, 70, 7500, 0.20f, 110, 650, 2500, 480, -2.0f, 0.8f, 11.0f, { -12.7f, -14.4f, -15.3f, -15.7f, -15.9f } },
    // Metalcore
    { 4, 38, 80, 190, 1000, 5.5f, 90, 7000, 0.16f, 100, 600, 2700, 430, -4.5f, 0.8f, 13.0f, { -13.7f, -14.8f, -15.4f, -15.7f, -15.8f } },
} };

struct CabinetModel
{
    float resonanceHz, resonanceQ;       // a high-pass with a bump, like a speaker in a box
    float bodyHz, bodyDb;                // low-mid dip
    float presenceHz, presenceDb, presenceQ;
    float notchHz, notchDb;              // cone break-up
    float topHz;                         // where the highs fall off
    int topSections;                     // 12 dB per octave each
    float reflectionMs, reflectionGain;  // second path from the box and other speakers
    float levelDb;
};

// "Off" is option 0 of the "cabinet" parameter; these follow it in order.
inline constexpr std::array<CabinetModel, 5> cabinetModels { {
    // 1x12 Open
    { 95, 0.85f, 480, -2.0f, 2600, 3.0f, 1.0f, 6300, -8, 5600, 2, 0.42f, 0.16f, 0.0f },
    // 2x12 Combo
    { 85, 1.05f, 420, -2.5f, 3000, 3.0f, 1.1f, 4300, -4, 5500, 2, 0.61f, 0.20f, 0.3f },
    // 4x12 Vintage
    { 78, 1.30f, 400, -3.5f, 2300, 3.5f, 1.0f, 5200, -7, 4900, 3, 0.52f, 0.22f, 0 },
    // 4x12 Modern
    { 72, 1.40f, 450, -4.5f, 3300, 3.0f, 1.2f, 4500, -5, 5300, 3, 0.70f, 0.20f, 1.1f },
    // 8x10 Bass
    { 42, 1.00f, 550, -2.5f, 1900, 2.0f, 0.9f, 3400, -4, 4300, 2, 0.85f, 0.18f, 0.7f },
} };
} // namespace taqueria::macha
