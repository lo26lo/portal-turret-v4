#pragma once

// Plays a 16-bit mono sample with a loop (the gunshot): the samples are read
// once up to loopStart, then the stretch [loopStart, loopEnd) repeats until
// Stop(), after which the rest of the sample (its tail) plays out to the end.
// No Arduino here: tested natively (test/test_logic).
#include <stddef.h>
#include <stdint.h>

class AudioLoop {
public:
  AudioLoop(const uint8_t *samples, int sampleCount, int loopStartSample, int loopEndSample);
  // Fills `len` bytes (little-endian 16-bit samples, `len` even) with the
  // sound, or with silence once it has ended.
  void Read(uint8_t *buffer, int len);
  void Begin();
  // Leaves the loop: the tail of the sample plays out, then IsPlaying() is false.
  void Stop();
  bool IsPlaying() const { return isPlaying; }

private:
  const uint8_t *samples;
  int sampleReadIndex = 0;
  int loopCounter = 0;
  int loopStartSample = 0;
  int loopEndSample = 0;
  int totalSampleCount = 0;
  bool isPlaying = false;
  bool isLooping = false;
};
