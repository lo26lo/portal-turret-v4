// Independent host checks. No Arduino, network or hardware required.
#include "logic/LogPrivacy.h"
#include "web/VoiceUpload.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

struct File {
  std::string bytes;
  size_t position = 0;
  explicit operator bool() const { return !bytes.empty(); }
  size_t size() const { return bytes.size(); }
  void close() { bytes.clear(); }
  bool seek(size_t p) {
    if (p > size()) {
      return false;
    }
    position = p;
    return true;
  }
  size_t read(uint8_t *out, size_t len) {
    size_t n = bytes.copy((char *)out, len, position);
    position += n;
    return n;
  }
};

struct Storage {
  std::map<std::string, std::string> files;
  bool failRename = false;
  File open(const std::string &path, const char *) { return {files.at(path)}; }
  bool rename(const std::string &from, const std::string &to) {
    if (failRename) {
      return false;
    }
    files[to] = files.at(from);
    files.erase(from);
    return true;
  }
};

int main(int argc, char **argv) {
  for (const char *line : {"set WebPassword dummy value", " SET  NewSecret example", "set\tKey\tvalue"}) {
    std::string prefix(line, logic::LogPrefixLength(line));
    assert(prefix == "set WebPassword" || prefix == " SET  NewSecret" || prefix == "set\tKey");
  }
  assert(logic::LogPrefixLength("get Label") == 9);
  assert(logic::LogPrefixLength("") == 0);

  assert(argc > 1);
  Storage fs;
  const std::string temp = "temp", other = "other", dest = "dest";
  fs.files[dest] = "old";
  for (int i = 1; i < argc; ++i) {
    std::ifstream input(argv[i], std::ios::binary);
    assert(input);
    std::string data{std::istreambuf_iterator<char>(input), {}};
    fs.files[temp] = data;
    assert(!VoiceUpload::Commit(fs, temp, dest, data.size()));
    assert(fs.files.at(dest) == data && !fs.files.count(temp));
  }
  const auto saved = fs.files[dest];
  fs.files[temp] = saved.substr(0, 8);
  assert(VoiceUpload::Commit(fs, temp, dest, saved.size()));
  assert(VoiceUpload::Commit(fs, temp, dest, 8));
  fs.files[temp] = std::string(32, 'x');
  assert(VoiceUpload::Commit(fs, temp, dest, 32));
  fs.files[temp] = saved;
  fs.failRename = true;
  assert(VoiceUpload::Commit(fs, temp, dest, saved.size()));
  assert(fs.files[dest] == saved && fs.files.count(temp));
  fs.failRename = false;
  fs.files[other] = saved;
  fs.files[other].append(2, 'x');
  assert(!VoiceUpload::Commit(fs, other, dest, saved.size() + 2));
  assert(fs.files.count(temp) && fs.files[dest].size() == saved.size() + 2);
  printf("Log privacy and staged storage OK. %d MP3 files accepted.\n", argc - 1);
}
