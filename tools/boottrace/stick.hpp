// SPDX-License-Identifier: BSD-2-Clause
// Manage the DATRACE volume of a Daemonarchy hardware-trace stick (see docs/boottrace.md).
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <tuple>
#include <string>
#include <utility>
#include <vector>

namespace bt {

struct Exit : std::runtime_error {  // a fatal message for the operator (SystemExit)
  using std::runtime_error::runtime_error;
};

constexpr int SLOTS = 200;
constexpr size_t SLOT_SIZE = 16384, STATE_SIZE = 512, MAP_SIZE = 16384;
extern const std::string TAG, LABEL, EMPTY, MAP_NAME;

std::string padded(const std::string& data, size_t size);
uint32_t fnv1a(const std::string& data);

struct Experiment {
  std::string name;
  std::vector<std::string> lines;
};
std::vector<Experiment> parse_experiments(const std::string& text);  // throws std::invalid_argument

struct GptPart {
  int num;
  uint64_t first, count;
};
GptPart gpt_partition(const std::string& image, const std::string& name = "DATRACE");

class Fat32 {
 public:
  Fat32(int fd, uint64_t part_off);
  struct Entry {
    std::string name;
    unsigned attr;
    uint32_t cluster, size;
  };
  std::vector<uint32_t> chain(uint32_t first) const;
  uint64_t offset(uint32_t c) const { return data_off + uint64_t(c - 2) * cluster; }
  std::optional<std::tuple<uint32_t, uint32_t, bool>> lookup(const std::string& path) const;
  std::vector<std::string> listdir(const std::string& path) const;
  std::pair<uint64_t, uint64_t> extent(const std::string& path) const;  // contiguous, preallocated file
  uint32_t next(uint32_t c) const;
  unsigned bps, spc, reserved, nfats;
  uint64_t data_off, cluster, nclusters;
  uint32_t fatsz, root;

 private:
  std::string pread_(uint64_t off, size_t size) const;
  std::vector<Entry> entries(uint32_t first) const;
  int fd_;
  uint64_t part_off_;
  std::string fat_;
};

struct ParsedMap {
  std::map<std::string, std::pair<uint64_t, uint64_t>> files;  // name -> (offset, size)
  uint64_t part_lba = 0, part_sectors = 0, data_off = 0;
  bool operator==(const ParsedMap& o) const {
    return files == o.files && part_lba == o.part_lba && part_sectors == o.part_sectors && data_off == o.data_off;
  }
};
std::string make_map(uint64_t part_lba, uint64_t part_sectors, uint64_t data_off,
                     const std::vector<std::tuple<std::string, uint64_t, uint64_t>>& files);
ParsedMap parse_map(const std::string& text);  // mirrors the loader's bt_map_parse; throws std::invalid_argument
std::string write_map(const std::string& image);
ParsedMap check_map(const std::string& image);

class Volume {
 public:
  explicit Volume(const std::string& target);
  void rewrite(const std::string& path, const std::string& data, size_t size);
  std::optional<std::string> read(const std::string& path);
  void write(const std::string& path, const std::string& data);
  void mkdir(const std::string& path);
  std::vector<std::string> listdir(const std::string& path);
  void remove(const std::string& path);
  std::optional<std::string> dir;
  std::optional<ParsedMap> map;

 private:
  std::string image_, spec_;
  uint64_t part_off_ = 0;
};

std::tuple<std::string, std::string, std::string, std::string> summarize(const std::string& text);
std::vector<std::string> ring(const std::string& text);

// Run one command; returns the exit status (throws Exit when the CLI fails).
int stick_main(const std::vector<std::string>& args, std::ostream& out);

}  // namespace bt
