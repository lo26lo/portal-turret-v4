#pragma once

#include "logic/AudioLogic.h"

// Keep one temporary file per request. Never use the open/closed state of
// the handle as a substitute for the result of the transfer.
namespace VoiceUpload {

template <typename File> bool HasSupportedHeader(File &file) {
  uint8_t bytes[10];
  if (file.read(bytes, sizeof(bytes)) != sizeof(bytes)) {
    return false;
  }
  uint32_t offset = logic::Id3v2Size(bytes, sizeof(bytes));
  if (offset && (!file.seek(offset) || file.read(bytes, sizeof(bytes)) != sizeof(bytes))) {
    return false;
  }
  return logic::VoiceFrameSupported(bytes);
}

// Validate the closed file before publishing it. The rename is the only
// operation that can replace an existing recording.
template <typename FS, typename Path>
const char *Commit(FS &fs, const Path &temporary, const Path &target, size_t expected) {
  auto file = fs.open(temporary, "r");
  if (!file || !expected || file.size() != expected) {
    return "incomplete voice upload";
  }
  if (!HasSupportedHeader(file)) {
    return "expected an MP3 at 11025, 22050 or 44100 Hz";
  }
  file.close();
  return fs.rename(temporary, target) ? nullptr : "cannot save the voice file";
}

} // namespace VoiceUpload
