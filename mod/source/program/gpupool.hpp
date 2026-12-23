#pragma once

#include <common.hpp>

/* The renderer's texture descriptor slots (see gpupool.cpp). */
namespace mk8p::gpupool {
    /* each race frame: a 5-8 player race is being drawn; false when its scene closes. Counts how fast the slots are used up. */
    void SetRace(bool on);
    /* in this race no slot was given out again while the GPU could still draw with it */
    bool SlotsSafe();
    void Describe(char* out, size_t size);
    void Install();
}
