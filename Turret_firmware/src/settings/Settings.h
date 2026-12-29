#pragma once

#include <Arduino.h>
#include <Preferences.h>

// Every setting gets an id here. SETTING_COUNT sizes the table, so adding an
// id without adding its row in Settings.cpp is a compile error.
enum class SettingId : uint8_t {
  AngleOffsetX,
  AngleOffsetZ,
  ImuUpAxis,
  AmpGain,
  Volume,
  Voices,
  CooldownMs,
  DetectMaxMm,
  DetectAngle,
  HallOpenL,
  HallOpenR,
  HallCloseL,
  HallCloseR,
  WingTrimL,
  WingTrimR,
  ServoStagger,
  ServoIdleMs,
  ServoRamp,
  LedBright,
  LedMaxmA,
  GreenLedMode,
  GreenLedPeriod,
  GreenLedBright,
  RedLedMode,
  ApSsid,
  ApPassword,
  WebUser,
  WebPassword,
  StaSsid,
  StaPassword,
  Timezone,
  LabMarkers,
  Language,
  OledType,
  OledAnim,
  OledFlip,
  OledContrast,
  OledSleepS,
  OledFace,
  OledMood,
  SleepMode,
  RadarSleepMin,
  DeepSleepMin,
  NightSleep,
  NightStart,
  NightEnd,
  SleepWifi,
  PatrolPeriodS,
  PatrolOnS,
  WakeImu,
  WakeImuLevel,
  HallPower,
  LedEffect,
  FireMs,
  SearchMs,
  AimZ,
  MaxSpeedCms,
  LedRingSwap,
  AimZInvert,
  MaxCycles10Min,
  LogTimestamps,
  ServoWarnHours,
  AimLeadMs,
  FastCms,
  TiltNearDeg,
  TiltNearMm,
  FriendMin,
  FriendVoice,
  PatrolNightS,
  GunType,
  GunNeutral,
  GunTopDeg,
  GunBottomDeg,
  GunBothDeg,
  GunFireMs,
  MoodProfile,
  MoodMoves,
  MoodMaxHour,
  MoodHeadDeg,
  EyeTopLed,
  EyeReverse,
  EyeFlipX,
  EyeCentre,
  EyeStyle,
  EyeLink,
  Count
};

constexpr size_t SETTING_COUNT = (size_t)SettingId::Count;

inline SettingId ToSettingId(size_t index) {
  return (SettingId)index;
}

// Scoped, so the enumerators don't collide with Arduino's String class.
enum class SettingType : uint8_t { Int, Bool, Str };

// 63 characters + terminator: the longest WPA2 passphrase.
constexpr size_t SETTING_STRING_MAX = 64;

// Storage of the current value, shared by every type. Only the member
// matching the entry's SettingType is valid; that's what the type tag is for.
union SettingValue {
  int32_t valueInt;
  bool valueBool;
  char valueString[SETTING_STRING_MAX];
};

// One row of the table. The constructor chosen by the default's type sets the
// type tag; the tag written in the row is checked against it at boot.
// The default of a string is kept as a pointer to the literal (no 64-byte copy):
// the whole table takes about 100 bytes per setting.
class SettingsEntry {
public:
  // Int setting: min / max bound the value; options "A|B|C" make it a choice
  // whose values 0..n-1 name the options (min must be 0 and max n-1).
  SettingsEntry(const char *key, const char *label, const char *group, SettingType tag, int32_t defaultValue,
                int32_t min, int32_t max, const char *options = nullptr);
  SettingsEntry(const char *key, const char *label, const char *group, SettingType tag, bool defaultValue);
  SettingsEntry(const char *key, const char *label, const char *group, SettingType tag, const char *defaultValue);

  // The current value back to the default (RAM only).
  void ResetValue();
  bool IsDefault() const;

  const char *key;   // NVS + JSON identity, max 15 chars, never rename
  const char *label; // human readable, for the frontend
  const char *group; // section of the settings page
  SettingType type;
  SettingType tag; // the SettingType written in the row (checked at boot)
  SettingValue value;
  int32_t defaultInt;        // Int: default; Bool: 0 / 1
  const char *defaultString; // Str
  int32_t min;
  int32_t max;
  const char *options; // "A|B|C" for a choice (web page: a drop-down list), else nullptr
};

// Name of option `index` of an options string "A|B|C" into out; false if there is none.
bool OptionName(const char *options, int32_t index, char *out, size_t size);

class Settings {
public:
  Settings();

  SettingsEntry entries[SETTING_COUNT];

  // Opens NVS and overwrites values that have been stored before. NVS only
  // holds the settings that differ from their default (the others are removed).
  void Initialize();

  int32_t GetInt(SettingId id) const;
  bool GetBool(SettingId id) const;
  const char *GetString(SettingId id) const;

  const SettingsEntry *Get(SettingId id) const;
  SettingsEntry *Get(SettingId id);
  // Passwords: never sent by the API nor printed by "get".
  static bool IsSecret(SettingId id);

  // Clamp to range, store, write to NVS. Returns false on a type mismatch.
  bool Set(SettingId id, int32_t value);
  bool Set(SettingId id, bool value);
  bool Set(SettingId id, const char *value);

  // For the web layer, which only ever has text.
  bool SetFromString(SettingId id, const char *text);
  bool FindId(const char *key, SettingId &outId) const;

  // Every setting back to its default: one NVS erase, no write.
  void ResetToDefaults();
  // Only the entries of one group (web page "reset" per group).
  void ResetGroup(const char *group);

private:
  void Persist(const SettingsEntry &entry);
  void Load();

  Preferences prefs;
  bool prefsReady;
};
