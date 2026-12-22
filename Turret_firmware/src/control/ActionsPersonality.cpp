#include "Actions.h"

#include "board/Power.h"
#include "control/SelfTest.h"
#include "control/Sleep.h"
#include "logic/PersonalityProtocol.h"
#include "states/StateMachine.h"

bool Actions::AllowedDuringShow(commands::Id id) const {
  using commands::Id;
  switch (id) {
  case Id::Personality:
  case Id::Help:
  case Id::Status:
  case Id::Get:
  case Id::Flt:
  case Id::Faults:
  case Id::ResetReason:
  case Id::Stats:
  case Id::History:
  case Id::Key:
  case Id::Screen:
  case Id::Time:
  case Id::Volume:
  case Id::Mute:
  case Id::Reboot:
  case Id::FactoryReset: return true;
  default: return false;
  }
}

bool Actions::CanDisplayPersonality() {
  return !rebootPending && !otaRequested && !otaReady && !turret->board.IsPowerFault() &&
         !turret->board.IsReducedMode() && !turret->board.IsFactoryResetAccepted() &&
         !(selfTest && selfTest->IsRunning()) && !(sleep && sleep->IsAsleep()) && !scriptRunning && !shotPending &&
         sweepChannel < 0 && loadPhase == LoadPhase::Off && aimTestPhase == AimTestPhase::Off &&
         hallAutoPhase == HallAutoPhase::Off && !turret->gantry.WingsMoving() && !turret->gantry.HasPendingAttach() &&
         turret->light.IsEnabled() && !turret->light.IsTesting() && Power::IsOn(Rail::Led) &&
         Power::IsOn(Rail::Servo); // Left/right lights share this supply. Never switch either rail here.
}

String Actions::CmdPersonality(const String &args) {
  String rest, flags;
  String verb = FirstWord(args, rest);
  String arg = FirstWord(rest, flags);
  auto request = personality::Parse(verb.c_str(), arg.c_str(), flags.c_str());
  using personality::Operation;
  switch (request.op) {
  case Operation::Status: return PersonalityJson();
  case Operation::Stop: StopPersonality(); return "personality off";
  case Operation::Start: {
    if (show.View().active) {
      return "refused: personality already active (use set)";
    }
    StateId state = stateMachine->GetCurrentStateId();
    if ((state != StateId::Idle && state != StateId::Manual) || !CanDisplayPersonality() || turret->audio.IsPlaying()) {
      return "refused: personality needs Idle or Manual, available lights and no other activity";
    }
    String error;
    if (!EnterTestMode(error)) {
      return error;
    }
    show.Start(millis(), request.profile, request.flags);
    break;
  }
  case Operation::Configure:
    if (!show.Configure(request.profile, request.flags)) {
      return "refused: personality inactive";
    }
    break;
  case Operation::Play:
    if (!show.View().active) {
      return "refused: personality inactive";
    }
    if (!show.Play(request.scene)) {
      return "refused: secret scenes disabled";
    }
    break;
  default: return "usage: personality [on [profile flags] | set profile flags | play 1..40 | off]";
  }
  UpdatePersonality(true);
  return show.View().active ? "personality active" : "refused: personality unavailable";
}

void Actions::StopPersonality() {
  if (!show.View().active) {
    return;
  }
  if (cuePlaying) {
    turret->audio.StopTone();
    cuePlaying = false;
  }
  turret->light.ClearExpression();
  show.Stop();
  PublishPersonality();
  // Never resume a previous cycle automatically.
}

void Actions::UpdatePersonality(bool immediate) {
  if (!show.View().active) {
    return;
  }
  if (stateMachine->GetCurrentStateId() != StateId::Manual || !CanDisplayPersonality()) {
    StopPersonality();
    return;
  }
  uint32_t now = millis();
  if (!immediate && now - lastExpressionMs < 30) {
    return;
  }
  lastExpressionMs = now;
  show.Tick(now);
  const auto &f = show.View();
  turret->light.ShowExpression(personality::emotions[f.emotion].rgb, f.brightness, f.sides);
  auto &audio = turret->audio;
  if (cuePlaying && (!(f.options & personality::AudioCues) || audio.amp.IsMuted() || !audio.IsPlaying())) {
    audio.StopTone();
    cuePlaying = false;
  }
  uint8_t note = show.TakeNote();
  if (note && audio.amp.IsRunning() && !audio.amp.IsMuted() && !audio.IsPlaying()) {
    const auto &n = personality::notes[note];
    audio.PlayChirp(n.start, n.end, n.ms);
    cuePlaying = true;
  }
  PublishPersonality();
}

void Actions::PublishPersonality() {
  portENTER_CRITICAL(&frameLock);
  lastFrame = show.View();
  portEXIT_CRITICAL(&frameLock);
}

personality::Frame Actions::PersonalityFrame() {
  portENTER_CRITICAL(&frameLock);
  auto result = lastFrame;
  portEXIT_CRITICAL(&frameLock);
  return result;
}

String Actions::PersonalityJson() {
  String result;
  logic::JsonWriter<String> json(result);
  personality::WriteStatus(json, PersonalityFrame());
  return result;
}
