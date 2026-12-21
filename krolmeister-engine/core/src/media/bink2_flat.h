// Part of the Krolmeister Project (2019-2026).

// The numbers of the Bink 2 smoothing of flat blocks: a block coded afresh with no coefficients is filled with a
// smooth surface made from its own level and its eight neighbors' (see bink2.cpp, fillFlatBlocks).
//
// Revision f has two sets of weights: one for game 29, one for games 30 to 32. The two differ by one unit in the
// last place in ten weights; each is kept for its own games. Revision g (games 30 to 32) uses whole-number factors.
// Used only by bink2.cpp.
#pragma once

#include <cstdint>

namespace krol::bink2 {

// A flat block's neighbors, in the order the weights name them.
enum FlatNeighbor : uint8_t { kAboveLeft, kLeft, kBelowLeft, kAbove, kCenter, kBelow, kAboveRight, kRight, kBelowRight };

// One term of a sum: a neighbor's level times the weight at `weight` + the pixel's place in its half row.
struct FlatTerm {
    uint8_t neighbor;
    uint8_t weight;
};

// Revision f: each pixel is the float32 sum of its terms, taken in this order, plus just under a half, cut toward
// zero. For each row of the block, the sums of its left four pixels and of its right four.
inline constexpr int kFlatTermCount[8] = {6, 6, 6, 8, 8, 6, 6, 6};
inline constexpr FlatTerm kFlatTerms[8][2][8] = {
    {{{kAboveLeft, 0}, {kLeft, 8}, {kAbove, 16}, {kCenter, 24}, {kAboveRight, 32}, {kRight, 40}},
     {{kAboveLeft, 4}, {kLeft, 12}, {kAbove, 20}, {kCenter, 28}, {kAboveRight, 36}, {kRight, 44}}},
    {{{kAboveLeft, 48}, {kLeft, 56}, {kAbove, 64}, {kCenter, 72}, {kAboveRight, 80}, {kRight, 88}},
     {{kAboveLeft, 52}, {kLeft, 60}, {kAbove, 68}, {kCenter, 76}, {kAboveRight, 84}, {kRight, 92}}},
    {{{kAboveLeft, 96}, {kLeft, 104}, {kAbove, 112}, {kCenter, 120}, {kAboveRight, 128}, {kRight, 136}},
     {{kAboveLeft, 100}, {kLeft, 108}, {kAbove, 116}, {kCenter, 124}, {kAboveRight, 132}, {kRight, 140}}},
    {{{kAboveLeft, 144}, {kLeft, 152}, {kBelowLeft, 160}, {kAbove, 164}, {kCenter, 172}, {kBelow, 180}, {kAboveRight, 188}, {kRight, 196}},
     {{kAboveLeft, 148}, {kLeft, 156}, {kAbove, 168}, {kCenter, 176}, {kBelow, 184}, {kAboveRight, 192}, {kRight, 200}, {kBelowRight, 204}}},
    {{{kAboveLeft, 160}, {kLeft, 152}, {kBelowLeft, 144}, {kAbove, 180}, {kCenter, 172}, {kBelow, 164}, {kRight, 196}, {kBelowRight, 188}},
     {{kBelowLeft, 148}, {kLeft, 156}, {kAbove, 184}, {kCenter, 176}, {kBelow, 168}, {kAboveRight, 204}, {kRight, 200}, {kBelowRight, 192}}},
    {{{kBelowLeft, 96}, {kLeft, 104}, {kCenter, 120}, {kBelow, 112}, {kRight, 136}, {kBelowRight, 128}},
     {{kBelowLeft, 100}, {kLeft, 108}, {kCenter, 124}, {kBelow, 116}, {kRight, 140}, {kBelowRight, 132}}},
    {{{kBelowLeft, 48}, {kLeft, 56}, {kCenter, 72}, {kBelow, 64}, {kRight, 88}, {kBelowRight, 80}},
     {{kBelowLeft, 52}, {kLeft, 60}, {kCenter, 76}, {kBelow, 68}, {kRight, 92}, {kBelowRight, 84}}},
    {{{kBelowLeft, 0}, {kLeft, 8}, {kCenter, 24}, {kBelow, 16}, {kRight, 40}, {kBelowRight, 32}},
     {{kBelowLeft, 4}, {kLeft, 12}, {kCenter, 28}, {kBelow, 20}, {kRight, 44}, {kBelowRight, 36}}},
};

// Revision f's weights as float bit patterns: game 29.
inline constexpr uint32_t kFlatWeightsRevFOnly[208] = {
    0x3CC5851D, 0x3C8FE84C, 0x3C3D0E0A, 0x3BD0CE8D, 0x3B1E0417, 0x00000000, 0x00000000, 0x00000000,
    0x3CFC8B1C, 0x3CB91ABC, 0x3C757D37, 0x3C09B31C, 0x3B567344, 0x00000000, 0x00000000, 0x00000000,
    0x3CFC8B1C, 0x3D1913F7, 0x3D31C49A, 0x3D3D0E0A, 0x3D3D0E0A, 0x3D31C49A, 0x3D1913F7, 0x3CFC8B1C,
    0x3D20D673, 0x3D428EA3, 0x3D61BCB4, 0x3D6F4806, 0x3D6F4806, 0x3D61BCB4, 0x3D428EA3, 0x3D20D673,
    0x00000000, 0x00000000, 0x00000000, 0x3B1E0417, 0x3BD0CE8D, 0x3C3D0E0A, 0x3C8FE84C, 0x3CC5851D,
    0x00000000, 0x00000000, 0x00000000, 0x3B567344, 0x3C09B31C, 0x3C757D37, 0x3CB91ABC, 0x3CFC8B1C,
    0x3C8FE84C, 0x3C4FAD9B, 0x3C065047, 0x3B9078C5, 0x3ACFAD9B, 0x00000000, 0x00000000, 0x00000000,
    0x3D1913F7, 0x3CE12C3B, 0x3C961D7D, 0x3C29DE00, 0x3B865047, 0x00000000, 0x00000000, 0x00000000,
    0x3CB91ABC, 0x3CE12C3B, 0x3D02ED72, 0x3D0BF4FF, 0x3D0BF4FF, 0x3D02ED72, 0x3CE12C3B, 0x3CB91ABC,
    0x3D428EA3, 0x3D6B0C7C, 0x3D8849EE, 0x3D903089, 0x3D903089, 0x3D8849EE, 0x3D6B0C7C, 0x3D428EA3,
    0x00000000, 0x00000000, 0x00000000, 0x3ACFAD9B, 0x3B9078C5, 0x3C065047, 0x3C4FAD9B, 0x3C8FE84C,
    0x00000000, 0x00000000, 0x00000000, 0x3B865047, 0x3C29DE00, 0x3C961D7D, 0x3CE12C3B, 0x3D1913F7,
    0x3C3D0E0A, 0x3C065047, 0x3BA94D87, 0x3B2DD14D, 0x3A61BCB4, 0x00000000, 0x00000000, 0x00000000,
    0x3D31C49A, 0x3D02ED72, 0x3CAEF23F, 0x3C46A60F, 0x3B9E0417, 0x00000000, 0x00000000, 0x00000000,
    0x3C757D37, 0x3C961D7D, 0x3CAEF23F, 0x3CBC7D91, 0x3CBC7D91, 0x3CAEF23F, 0x3C961D7D, 0x3C757D37,
    0x3D61BCB4, 0x3D8849EE, 0x3D9E0417, 0x3DA70BA4, 0x3DA70BA4, 0x3D9E0417, 0x3D8849EE, 0x3D61BCB4,
    0x00000000, 0x00000000, 0x00000000, 0x3A61BCB4, 0x3B2DD14D, 0x3BA94D87, 0x3C065047, 0x3C3D0E0A,
    0x00000000, 0x00000000, 0x00000000, 0x3B9E0417, 0x3C46A60F, 0x3CAEF23F, 0x3D02ED72, 0x3D31C49A,
    0x3BD0CE8D, 0x3B9078C5, 0x3B2DD14D, 0x3AA287DE, 0x39A287DE, 0x00000000, 0x00000000, 0x00000000,
    0x3D3D0E0A, 0x3D0BF4FF, 0x3CBC7D91, 0x3C58B527, 0x3BB01330, 0x00000000, 0x00000000, 0x00000000,
    0x3B1E0417, 0x3ACFAD9B, 0x3A61BCB4, 0x39A287DE, 0x3C09B31C, 0x3C29DE00, 0x3C46A60F, 0x3C58B527,
    0x3C58B527, 0x3C46A60F, 0x3C29DE00, 0x3C09B31C, 0x3D6F4806, 0x3D903089, 0x3DA70BA4, 0x3DB01330,
    0x3DB01330, 0x3DA70BA4, 0x3D903089, 0x3D6F4806, 0x3B567344, 0x3B865047, 0x3B9E0417, 0x3BB01330,
    0x3BB01330, 0x3B9E0417, 0x3B865047, 0x3B567344, 0x00000000, 0x00000000, 0x00000000, 0x39A287DE,
    0x3AA287DE, 0x3B2DD14D, 0x3B9078C5, 0x3BD0CE8D, 0x00000000, 0x00000000, 0x00000000, 0x3BB01330,
    0x3C58B527, 0x3CBC7D91, 0x3D0BF4FF, 0x3D3D0E0A, 0x39A287DE, 0x3A61BCB4, 0x3ACFAD9B, 0x3B1E0417,
};

// Revision f's weights as float bit patterns: games 30 to 32.
inline constexpr uint32_t kFlatWeightsRevFAndG[208] = {
    0x3CC5851D, 0x3C8FE84C, 0x3C3D0E0A, 0x3BD0CE8D, 0x3B1E0417, 0x00000000, 0x00000000, 0x00000000,
    0x3CFC8B1C, 0x3CB91ABC, 0x3C757D37, 0x3C09B31C, 0x3B567344, 0x00000000, 0x00000000, 0x00000000,
    0x3CFC8B1C, 0x3D1913F7, 0x3D31C49A, 0x3D3D0E0A, 0x3D3D0E0A, 0x3D31C49A, 0x3D1913F7, 0x3CFC8B1C,
    0x3D20D673, 0x3D428EA3, 0x3D61BCB4, 0x3D6F4806, 0x3D6F4806, 0x3D61BCB4, 0x3D428EA3, 0x3D20D673,
    0x00000000, 0x00000000, 0x00000000, 0x3B1E0417, 0x3BD0CE8D, 0x3C3D0E0A, 0x3C8FE84C, 0x3CC5851D,
    0x00000000, 0x00000000, 0x00000000, 0x3B567344, 0x3C09B31C, 0x3C757D37, 0x3CB91ABC, 0x3CFC8B1C,
    0x3C8FE84C, 0x3C4FAD9B, 0x3C065047, 0x3B9078C5, 0x3ACFAD9B, 0x00000000, 0x00000000, 0x00000000,
    0x3D1913F7, 0x3CE12C3B, 0x3C961D7D, 0x3C29DE00, 0x3B865047, 0x00000000, 0x00000000, 0x00000000,
    0x3CB91ABC, 0x3CE12C3B, 0x3D02ED73, 0x3D0BF4FF, 0x3D0BF4FF, 0x3D02ED73, 0x3CE12C3B, 0x3CB91ABC,
    0x3D428EA3, 0x3D6B0C7D, 0x3D8849EE, 0x3D903089, 0x3D903089, 0x3D8849EE, 0x3D6B0C7D, 0x3D428EA3,
    0x00000000, 0x00000000, 0x00000000, 0x3ACFAD9B, 0x3B9078C5, 0x3C065047, 0x3C4FAD9B, 0x3C8FE84C,
    0x00000000, 0x00000000, 0x00000000, 0x3B865047, 0x3C29DE00, 0x3C961D7D, 0x3CE12C3B, 0x3D1913F7,
    0x3C3D0E0A, 0x3C065047, 0x3BA94D87, 0x3B2DD14D, 0x3A61BCB4, 0x00000000, 0x00000000, 0x00000000,
    0x3D31C49A, 0x3D02ED73, 0x3CAEF23F, 0x3C46A60F, 0x3B9E0417, 0x00000000, 0x00000000, 0x00000000,
    0x3C757D37, 0x3C961D7D, 0x3CAEF23F, 0x3CBC7D91, 0x3CBC7D91, 0x3CAEF23F, 0x3C961D7D, 0x3C757D37,
    0x3D61BCB4, 0x3D8849EE, 0x3D9E0417, 0x3DA70BA4, 0x3DA70BA4, 0x3D9E0417, 0x3D8849EE, 0x3D61BCB4,
    0x00000000, 0x00000000, 0x00000000, 0x3A61BCB4, 0x3B2DD14D, 0x3BA94D87, 0x3C065047, 0x3C3D0E0A,
    0x00000000, 0x00000000, 0x00000000, 0x3B9E0417, 0x3C46A60F, 0x3CAEF23F, 0x3D02ED73, 0x3D31C49A,
    0x3BD0CE8D, 0x3B9078C5, 0x3B2DD14D, 0x3AA287DE, 0x39A287DE, 0x00000000, 0x00000000, 0x00000000,
    0x3D3D0E0A, 0x3D0BF4FF, 0x3CBC7D91, 0x3C58B528, 0x3BB01330, 0x00000000, 0x00000000, 0x00000000,
    0x3B1E0417, 0x3ACFAD9B, 0x3A61BCB4, 0x39A287DE, 0x3C09B31C, 0x3C29DE00, 0x3C46A60F, 0x3C58B528,
    0x3C58B528, 0x3C46A60F, 0x3C29DE00, 0x3C09B31C, 0x3D6F4806, 0x3D903089, 0x3DA70BA4, 0x3DB01330,
    0x3DB01330, 0x3DA70BA4, 0x3D903089, 0x3D6F4806, 0x3B567344, 0x3B865047, 0x3B9E0417, 0x3BB01330,
    0x3BB01330, 0x3B9E0417, 0x3B865047, 0x3B567344, 0x00000000, 0x00000000, 0x00000000, 0x39A287DE,
    0x3AA287DE, 0x3B2DD14D, 0x3B9078C5, 0x3BD0CE8D, 0x00000000, 0x00000000, 0x00000000, 0x3BB01330,
    0x3C58B528, 0x3CBC7D91, 0x3D0BF4FF, 0x3D3D0E0A, 0x39A287DE, 0x3A61BCB4, 0x3ACFAD9B, 0x3B1E0417,
};

// Revision g: the place i of 8 (0 by the near side, 3 by the middle) takes the near side's difference times
// kFlatFactors[i] / 65536 (rounded down) and, for i > 0, the far side's difference shifted down by kFlatShifts[i].
inline constexpr int kFlatFactors[4] = {0x6800, 0x4800, 0x3000, 0x1C00};
inline constexpr int kFlatShifts[4] = {0, 7, 5, 4};

}  // namespace krol::bink2
