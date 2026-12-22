#pragma once

#include "Json.h"
#include "Personality.h"
#include <strings.h>

namespace personality {
enum class Operation { Invalid, Status, Start, Configure, Play, Stop };

struct Request {
  Operation op = Operation::Invalid;
  uint8_t profile = 1, flags = Automatic | Nap | Secrets, scene = 0;
};

inline bool Number(const char *s, uint8_t limit, uint8_t &result) {
  if (!s[0] || (s[1] && s[2])) {
    return false;
  }
  unsigned value = 0;
  for (; *s; ++s) {
    if (*s < '0' || *s > '9') {
      return false;
    }
    value = value * 10 + (*s - '0');
  }
  if (value > limit) {
    return false;
  }
  result = value;
  return true;
}

// Tokens have already been trimmed by the console. Validate the entire
// request before allowing the caller to enter the presentation mode.
inline Request Parse(const char *verb, const char *arg, const char *flags) {
  Request r;
  if (!*arg && !*flags) {
    if (!*verb) {
      r.op = Operation::Status;
    } else if (!strcmp(verb, "on")) {
      r.op = Operation::Start;
    } else if (!strcmp(verb, "off")) {
      r.op = Operation::Stop;
    }
  } else if (!strcmp(verb, "play") && !*flags && Number(arg, SCENE_COUNT, r.scene) && r.scene) {
    r.op = Operation::Play;
  } else if ((!strcmp(verb, "on") || !strcmp(verb, "set")) && Number(flags, 15, r.flags)) {
    for (uint8_t i = 0; i < PROFILE_COUNT; ++i) {
      if (!strcasecmp(arg, profiles[i].name)) {
        r.profile = i;
        r.op = !strcmp(verb, "on") ? Operation::Start : Operation::Configure;
        break;
      }
    }
  }
  return r;
}

template <class Out> void WriteStatus(logic::JsonWriter<Out> &json, const Frame &f) {
  json.BeginObject();
  json.Key("version").Int(1);
  json.Key("active").Bool(f.active);
  if (f.active) {
    json.Key("profile").String(profiles[f.profile].name);
    json.Key("flags").Int(f.options);
    json.Key("scene").Int(f.scene);
    char code[] = {emotions[f.emotion].id, '\0'};
    json.Key("emotion").String(code);
    json.Key("asleep").Bool(f.asleep);
    json.Key("brightness").Int(f.brightness);
    json.Key("sides").Int(f.sides);
    json.Key("levels").BeginArray();
    for (uint8_t value : f.levels) {
      json.Int(value);
    }
    json.EndArray();
  }
  json.EndObject();
}
} // namespace personality
