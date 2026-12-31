#pragma once

enum class StateId {
  Booting,
  Idle,
  Activate,
  FiringState,
  Searching,
  Disengage,
  Manual,
  Fault,
  Gesture, // a mood gesture (GestureState)
};
