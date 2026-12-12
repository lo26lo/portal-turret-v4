#pragma once

#include <Arduino.h>
#include <stddef.h>

// Gunshot sample (audio/GunShotAudio.cpp): 16-bit signed little-endian mono at
// 44.1 kHz, GUNSHOT_SAMPLE_COUNT samples, in flash. Only the data file holds
// the 32 kB array; the rest of the firmware sees this declaration.
extern const uint8_t GUNSHOT_SAMPLES[];
extern const size_t GUNSHOT_SAMPLE_COUNT;
