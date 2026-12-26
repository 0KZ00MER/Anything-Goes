// door.h - the size the game gets for a marked truck, so that Moses' door opens. Shared by the mod and the probe.
#pragma once

// Sizes, metres: the game's Stanier G2, a car Moses' door lets in, rounded down.
inline constexpr float kDoorSize[3] = {2.2f, 5.4f, 1.5f};

// Shrinks a model's bounds to kDoorSize: around the centre for width and length, from the ground for height.
inline void shrink(float lo[3], float hi[3])
{
    for (int i = 0; i < 3; i++) {
        if (!(hi[i] - lo[i] > kDoorSize[i])) continue;
        if (i < 2) lo[i] = (lo[i] + hi[i] - kDoorSize[i]) / 2;
        hi[i] = lo[i] + kDoorSize[i];
    }
}

// Each detour notes the arguments first (the result may be written over them), then runs the game's own function.
