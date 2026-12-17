#pragma once

namespace sanctum
{

struct Preset
{
    const char* name;
    int   space;
    float preDelay, size, decay, diffusion, modulation;
    float lowFreq, lowRatio, highFreq, highRatio;
    float loCut, hiCut;
    float early, reverb, width, mix, output;
};

//                name                       space pre   size decay diff  mod   lowF  lowR  highF  highR  loCut hiCut   early  rev   width mix  out
static const Preset kPresets[] =
{
    { "Gothic Cathedral",                     2,  35.f, 70.f, 5.2f, 82.f, 25.f, 300.f, 1.30f, 3800.f, 0.48f,  50.f, 9500.f, -4.f,  0.f, 110.f, 30.f, 0.f },
    { "Village Chapel",                       0,  12.f, 45.f, 1.8f, 75.f, 20.f, 320.f, 1.15f, 5200.f, 0.55f,  80.f,11500.f, -2.f, -1.f, 100.f, 28.f, 0.f },
    { "Stone Parish Church",                  1,  20.f, 55.f, 2.9f, 78.f, 22.f, 300.f, 1.25f, 4500.f, 0.50f,  60.f,10500.f, -3.f,  0.f, 105.f, 30.f, 0.f },
    { "Grand Basilica",                       3,  50.f, 85.f, 7.5f, 85.f, 30.f, 260.f, 1.35f, 3200.f, 0.42f,  40.f, 9000.f, -5.f,  0.f, 120.f, 32.f, 0.f },
    { "Choir Loft - Vocals",                  2,  60.f, 62.f, 3.8f, 88.f, 28.f, 320.f, 1.10f, 4200.f, 0.55f, 180.f, 9000.f, -6.f,  0.f, 110.f, 25.f, 0.f },
    { "Pipe Organ Nave",                      3,  25.f, 80.f, 6.5f, 80.f, 18.f, 220.f, 1.55f, 3500.f, 0.45f,  25.f,10000.f, -4.f,  0.f, 115.f, 35.f, 0.f },
    { "Gregorian Chant",                      2,  40.f, 75.f, 6.0f, 86.f, 25.f, 280.f, 1.35f, 3600.f, 0.45f,  70.f, 9000.f, -4.f,  0.f, 115.f, 40.f, 0.f },
    { "Romanesque Crypt",                     0,  8.f,  35.f, 2.4f, 70.f, 15.f, 350.f, 1.40f, 2500.f, 0.35f,  60.f, 7000.f, -1.f, -1.f,  90.f, 30.f, 0.f },
    { "Snare in the Nave",                    1,  25.f, 50.f, 2.2f, 60.f, 10.f, 300.f, 1.00f, 5000.f, 0.55f, 200.f, 9000.f, -2.f, -2.f, 120.f, 25.f, 0.f },
    { "Piano in St. Mary's",                  1,  18.f, 60.f, 3.2f, 84.f, 20.f, 280.f, 1.20f, 4800.f, 0.55f,  60.f,11000.f, -4.f,  0.f, 105.f, 25.f, 0.f },
    { "Strings - Cathedral Hall",             2,  30.f, 72.f, 4.6f, 88.f, 35.f, 260.f, 1.25f, 4200.f, 0.50f,  40.f,10500.f, -5.f,  0.f, 125.f, 35.f, 0.f },
    { "Eternal Nave (Ambient)",               3,  80.f,100.f,12.0f, 92.f, 60.f, 250.f, 1.30f, 3000.f, 0.40f,  60.f, 8000.f, -8.f,  0.f, 135.f, 50.f, 0.f },
    { "Return Track - 100% Wet",              2,  30.f, 70.f, 4.8f, 84.f, 25.f, 300.f, 1.30f, 3800.f, 0.48f,  90.f, 9000.f, -4.f,  0.f, 110.f,100.f, 0.f },
};

static constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));

} // namespace sanctum
