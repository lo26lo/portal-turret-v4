#include "light/EyeLink.h"

#include "board/Power.h"
#include "logic/EyeLinkLogic.h"

void EyeLink::ApplySettings(const Settings &settings) {
  enabled = settings.GetBool(SettingId::EyeLink);
}

void EyeLink::Update(Radar &radar, ulong now, bool showTargets, bool noisy) {
  // Eye disabled: the line stays as the radar set it, idle high.
  radar.ConnectTx(!enabled || Power::IsOn(Rail::Led));
  if (!enabled) {
    return;
  }
  uint32_t radarFrame = radar.GetFrameCount();
  if (!logic::EyeFrameDue(radarFrame != lastRadarFrame, noisy != lastNoisy, now, lastSentAt)) {
    return;
  }
  // The target of the firing cycle, so that the eye looks at the one the
  // turret reacts to; nobody outside the detection zone or if the radar is silent.
  int8_t index = showTargets ? radar.FirstTargetInZone() : -1;
  logic::RadarFrameTarget target = {};
  if (index >= 0) {
    const RadarTarget &source = radar.GetTarget(index);
    target = {true, source.x, source.y, source.speed, source.resolution};
  }
  uint8_t frame[logic::EYE_FRAME_LENGTH];
  logic::BuildEyeFrame(index >= 0 ? &target : nullptr, noisy, frame);
  lastRadarFrame = radarFrame;
  lastNoisy = noisy;
  lastSentAt = now;
  if (radar.Send(frame, sizeof(frame))) {
    frames++;
  }
}
