#pragma once

// Small JSON writer without Arduino: commas and quoting are handled here, so
// that the status, meta, settings and screen JSON of the firmware are built
// the same way everywhere, and the escaping is tested natively. Out is any
// string type with `+= char`, `+= const char *` (Arduino String, std::string).
//
//   logic::JsonWriter<String> json(out);
//   json.BeginObject();
//   json.Key("state").String("Idle");
//   json.Key("faults").BeginArray(); json.Int(1); json.EndArray();
//   json.EndObject();

#include <math.h>
#include <stdint.h>
#include <stdio.h>

namespace logic {

// Appends `text` as a JSON string with its quotes: " and \ escaped, control
// characters as \n, \r, \t or \u00XX. UTF-8 goes through untouched.
template <typename Out> inline void AppendJsonString(Out &out, const char *text) {
  out += '"';
  for (const char *c = text; *c != '\0'; c++) {
    unsigned char ch = (unsigned char)*c;
    if (ch == '"' || ch == '\\') {
      out += '\\';
      out += *c;
    } else if (ch == '\n') {
      out += "\\n";
    } else if (ch == '\r') {
      out += "\\r";
    } else if (ch == '\t') {
      out += "\\t";
    } else if (ch < 0x20) {
      char buffer[8];
      snprintf(buffer, sizeof(buffer), "\\u%04X", ch);
      out += buffer;
    } else {
      out += *c;
    }
  }
  out += '"';
}

template <typename Out> class JsonWriter {
public:
  explicit JsonWriter(Out &out) : out(out) {}

  JsonWriter &BeginObject() {
    Separate();
    out += '{';
    Push(true);
    return *this;
  }
  JsonWriter &EndObject() {
    out += '}';
    Pop();
    return *this;
  }
  JsonWriter &BeginArray() {
    Separate();
    out += '[';
    Push(false);
    return *this;
  }
  JsonWriter &EndArray() {
    out += ']';
    Pop();
    return *this;
  }
  // Key of the next value, inside an object.
  JsonWriter &Key(const char *key) {
    Separate();
    AppendJsonString(out, key);
    out += ':';
    afterKey = true;
    return *this;
  }
  JsonWriter &String(const char *text) {
    Separate();
    AppendJsonString(out, text);
    return *this;
  }
  JsonWriter &Int(long value) {
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%ld", value);
    return Raw(buffer);
  }
  JsonWriter &Uint(unsigned long value) {
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%lu", value);
    return Raw(buffer);
  }
  JsonWriter &Bool(bool value) { return Raw(value ? "true" : "false"); }
  JsonWriter &Null() { return Raw("null"); }
  // `decimals` digits after the point.
  JsonWriter &Float(float value, int decimals) {
    char buffer[24];
    if (!isfinite(value)) {
      return Null();
    }
    int n = snprintf(buffer, sizeof(buffer), "%.*f", decimals, (double)value);
    return n > 0 && (size_t)n < sizeof(buffer) ? Raw(buffer) : Null();
  }
  // Already valid JSON (a nested document built elsewhere).
  JsonWriter &Raw(const char *json) {
    Separate();
    out += json;
    return *this;
  }

private:
  static const uint8_t MAX_DEPTH = 8;

  void Separate() {
    if (afterKey) {
      afterKey = false;
      return;
    }
    if (depth > 0 && !first[depth - 1]) {
      out += ',';
    }
    if (depth > 0) {
      first[depth - 1] = false;
    }
  }
  // Deeper than MAX_DEPTH the commas are no longer tracked (never reached here).
  void Push(bool) {
    if (depth < MAX_DEPTH) {
      first[depth] = true;
      depth++;
    }
  }
  void Pop() {
    if (depth > 0) {
      depth--;
    }
    afterKey = false;
  }

  Out &out;
  bool first[MAX_DEPTH] = {};
  uint8_t depth = 0;
  bool afterKey = false;
};

} // namespace logic
