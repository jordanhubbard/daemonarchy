// SPDX-License-Identifier: BSD-2-Clause
// Input (keys to actions) and audio cues.
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>

#include "davisual.hpp"

namespace davisual {

const std::vector<std::string> ACTIONS = {"up", "down", "left", "right", "fire", "pause", "select", "back", "quit", "mute", "help"};

static const std::vector<std::pair<std::string, std::string>>& key_table() {
  static const std::vector<std::pair<std::string, std::string>> t = {
      {"\x1b[A", "up"}, {"\x1b[B", "down"}, {"\x1b[C", "right"}, {"\x1b[D", "left"}, {"\x1bOA", "up"}, {"\x1bOB", "down"},
      {"\x1bOC", "right"}, {"\x1bOD", "left"}, {"\x1b[5~", "pgup"}, {"\x1b[6~", "pgdn"}, {"\x1b[H", "home"}, {"\x1b[F", "end"},
      {"\x1b[1~", "home"}, {"\x1b[4~", "end"}, {"\x1b[Z", "backtab"}};
  return t;
}

// Length of an unknown escape sequence at the start of `b` (CSI ... final, or ESC O x), or 0.
static size_t escape_length(const std::string& b) {
  if (b.size() >= 2 && b[1] == '[') {
    size_t i = 2;
    while (i < b.size() && ((b[i] >= '0' && b[i] <= '9') || b[i] == ';' || b[i] == '?')) ++i;
    while (i < b.size() && b[i] >= 0x20 && b[i] <= 0x2f) ++i;
    if (i < b.size() && b[i] >= 0x40 && b[i] <= 0x7e) return i + 1;
    return 0;
  }
  if (b.size() >= 3 && b[1] == 'O' && b[2] != '\n') return 3;
  return 0;
}

std::pair<std::vector<std::string>, std::string> decode_keys(std::string buffer, bool final_) {
  std::vector<std::string> keys;
  while (!buffer.empty()) {
    if (buffer[0] == '\x1b') {
      bool matched = false;
      for (auto& kv : key_table())
        if (buffer.compare(0, kv.first.size(), kv.first) == 0) {
          keys.push_back(kv.second);
          buffer.erase(0, kv.first.size());
          matched = true;
          break;
        }
      if (matched) continue;
      if (size_t n = escape_length(buffer)) buffer.erase(0, n);  // unknown sequence: ignore
      else if (buffer.size() == 1 && !final_) break;           // maybe the start of a sequence; wait briefly
      else { keys.push_back("esc"); buffer.erase(0, 1); }
      continue;
    }
    unsigned char byte = buffer[0];
    buffer.erase(0, 1);
    if (byte == 9) keys.push_back("tab");
    else if (byte == 10 || byte == 13) keys.push_back("enter");
    else if (byte == 3) keys.push_back("ctrl-c");
    else if (byte >= 32 && byte < 127) keys.push_back(std::string(1, static_cast<char>(byte)));
  }
  return {keys, buffer};
}

KeyMap::KeyMap() {
  mapping = {{"up", "up"}, {"w", "up"}, {"k", "up"}, {"down", "down"}, {"s", "down"}, {"j", "down"}, {"left", "left"}, {"a", "left"},
             {"h", "left"}, {"right", "right"}, {"d", "right"}, {"l", "right"}, {" ", "fire"}, {"f", "fire"}, {"enter", "select"},
             {"p", "pause"}, {"esc", "back"}, {"q", "quit"}, {"ctrl-c", "quit"}, {"m", "mute"}, {"?", "help"}};
}
std::vector<std::string> KeyMap::actions(const std::vector<std::string>& keys) const {
  std::vector<std::string> out;
  for (auto& k : keys) {
    auto it = mapping.find(k);
    if (it != mapping.end()) out.push_back(it->second);
  }
  return out;
}

std::vector<std::string> FdSource::poll(double timeout) {
  struct pollfd p = {fd_, POLLIN, 0};
  int r = ::poll(&p, 1, static_cast<int>(timeout * 1000));
  if (r < 0 && errno != EINTR) eof = true;
  else if (r > 0) {
    char data[4096];
    ssize_t n = read(fd_, data, sizeof data);
    if (n == 0) eof = true;
    else if (n < 0) { if (errno != EINTR && errno != EAGAIN) eof = true; }
    else buffer_.append(data, static_cast<size_t>(n));
  }
  auto decoded = decode_keys(buffer_, eof || buffer_.empty());
  buffer_ = decoded.second;
  return keymap_.actions(decoded.first);
}
std::vector<std::string> ListSource::poll(double) {
  if (script_.empty()) { eof = true; return {}; }
  auto step = script_.front();
  script_.pop_front();
  return step;
}

struct Raw::Saved { struct termios t; };
Raw::Raw(int fd) : fd_(fd) {
  struct termios t;
  if (tcgetattr(fd, &t) == 0) {
    saved_ = std::make_unique<Saved>();
    saved_->t = t;
    t.c_lflag &= ~(ECHO | ICANON);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSAFLUSH, &t) == 0) active_ = true;
  }
}
Raw::~Raw() {
  if (active_ && saved_) tcsetattr(fd_, TCSADRAIN, &saved_->t);
}

// ---- audio ----
const std::vector<std::string> CUES = {"click", "select", "blip", "laser", "hit", "explode", "bounce", "pickup", "levelup", "gameover", "win"};

bool Audio::cue(const std::string& name) {
  if (muted || std::find(CUES.begin(), CUES.end(), name) == CUES.end()) return false;
  try { return play(name); } catch (...) { return false; }  // sound is never allowed to fail a caller
}
bool Audio::blip(double freq, double ms, const std::string& wave, double volume) {
  if (muted || (wave != "sq" && wave != "tri" && wave != "noise")) return false;
  for (double v : {freq, ms, volume}) if (!std::isfinite(v)) return false;
  try { return tone(freq, ms, wave, volume); } catch (...) { return false; }
}

ThreadedAudio::ThreadedAudio(PlayFn play, size_t limit, ToneFn tone) : play_(std::move(play)), tone_(std::move(tone)), limit_(limit) {
  worker_ = std::thread([this] { run(); });
}
ThreadedAudio::~ThreadedAudio() {
  close();
  if (worker_.joinable()) worker_.join();
}
bool ThreadedAudio::push(Item item) {
  std::lock_guard<std::mutex> lock(mu_);
  if (closing_ || queue_.size() >= limit_) { ++dropped_; return false; }
  queue_.push_back(std::move(item));
  cv_.notify_one();
  return true;
}
bool ThreadedAudio::play(const std::string& name) { return push({0, name, 0, 0, 0, ""}); }
bool ThreadedAudio::tone(double f, double ms, const std::string& w, double v) {
  if (!tone_) return false;
  return push({1, "", f, ms, v, w});
}
void ThreadedAudio::run() {
  for (;;) {
    Item item;
    {
      std::unique_lock<std::mutex> lock(mu_);
      cv_.wait(lock, [this] { return closing_ || !queue_.empty(); });
      if (queue_.empty()) return;
      item = std::move(queue_.front());
      queue_.pop_front();
    }
    try {
      if (item.kind == 1) tone_(item.f, item.ms, item.wave, item.v);
      else play_(item.name);
    } catch (...) {}
  }
}
void ThreadedAudio::close() {
  std::lock_guard<std::mutex> lock(mu_);
  closing_ = true;
  cv_.notify_all();
}

}  // namespace davisual
