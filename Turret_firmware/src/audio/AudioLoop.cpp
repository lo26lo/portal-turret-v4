#include "AudioLoop.h"

AudioLoop::AudioLoop(const uint8_t *samplesIn, int sampleCountIn, int loopStartSampleIn, int loopEndSampleIn)
    : samples(samplesIn), loopStartSample(loopStartSampleIn), loopEndSample(loopEndSampleIn),
      totalSampleCount(sampleCountIn) {}

void AudioLoop::Begin() {
  isPlaying = true;
  isLooping = false;
  loopCounter = 0;
  sampleReadIndex = 0;
}

void AudioLoop::Stop() {
  isLooping = false;
}

void AudioLoop::Read(uint8_t *buffer, int len) {
  for (int i = 0; i + 1 < len; i += 2) {
    if (!isPlaying) {
      buffer[i] = 0;
      buffer[i + 1] = 0;
      continue;
    }
    int byteReadIndex = sampleReadIndex * 2;
    buffer[i] = samples[byteReadIndex];
    buffer[i + 1] = samples[byteReadIndex + 1];
    sampleReadIndex++;

    // The loop starts the first time the read reaches loopStart.
    if (!isLooping && loopCounter == 0 && sampleReadIndex >= loopStartSample) {
      isLooping = true;
    }
    if (isLooping && sampleReadIndex >= loopEndSample) {
      sampleReadIndex -= loopEndSample - loopStartSample;
      loopCounter++;
    }
    if (sampleReadIndex >= totalSampleCount) {
      isPlaying = false;
    }
  }
}
