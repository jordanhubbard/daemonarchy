// SPDX-License-Identifier: BSD-2-Clause
// Extension bundles: compressed, content-identified, signed, and verified before anything runs. C++ port of
// daemonarchy_visual/bundle.py (extension API 2.0).
//
// A bundle is one extension as a deterministic ustar tar (sorted, mtime 0, owner 0, normalised modes) compressed with xz. A
// feed is a set of bundles plus a compressed index (schema daemonarchy/extension-index@1) naming each bundle's size and
// SHA-256, its uncompressed size and SHA-256, and the facts the installer shows. Signatures are detached `openssl dgst
// -sha256` signatures over the compressed bytes, checked against the key the image already pins for its package repository.
//
// Verification order, all before anything runs: index signature; index schema and feed name; for each bundle chosen, its
// size, SHA-256 and signature, decompression bounded by the declared uncompressed size, safe extraction (regular files only,
// no links, no absolute or parent paths, bounded counts and sizes), and that the extracted manifest agrees with the index
// entry and the entry file's hash matches the manifest.
#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "system/farmd-cpp/json.hpp"

namespace daeext {

using farmd::Json;

extern const char* const INDEX_SCHEMA;  // daemonarchy/extension-index@1
extern const char* const INDEX_NAME;    // extensions-index.json.xz
constexpr long MAX_INDEX_BYTES = 1 << 20, MAX_INDEX_RAW = 4 << 20, MAX_BUNDLE_BYTES = 8 << 20, MAX_RAW_BYTES = 16 << 20;
constexpr int MAX_FILES = 64;
constexpr long MAX_FILE_BYTES = 4 << 20;

// Something about a feed, index or bundle is not acceptable; what() says what.
struct BundleError : std::runtime_error { using std::runtime_error::runtime_error; };
// The feed could not be reached. Nothing was received to judge.
struct Unreachable : BundleError { using BundleError::BundleError; };

bool feed_name_ok(const std::string& name);  // extensions-<os>-<arch>-X.Y.Z
std::string category_of(const std::string& type);  // Games, Tools, Visuals ("" if unknown)
std::string bundle_name(const std::string& id, const std::string& version);
std::vector<std::string> check_manifest_fields(const Json& manifest);

// ---- making (used by tests and the C++ staging path)
std::string pack(const std::string& ext_dir);  // deterministic tar bytes
std::string compress(const std::string& data);  // xz
Json build_bundle(const std::string& ext_dir, const std::string& out_dir);  // writes ext-<id>-<version>.tar.xz; the index entry
std::string build_index(const std::vector<Json>& entries, const std::string& feed, const std::string& arch, const std::string& generated = "");

// ---- signatures (the openssl CLI)
void sign_file(const std::string& path, const std::string& key);
bool verify_file(const std::string& path, const std::string& pubkey);

// ---- reading and checking
std::string decompress_bounded(const std::string& data, long limit);
Json parse_index(const std::string& compressed, const std::string& expected_feed = "");
void check_entry(const Json& entry);
Json verified_index(const std::string& index_path, const std::string& pubkey, const std::string& expected_feed = "");
std::string verify_bundle(const std::string& path, const Json& entry, const std::string& pubkey);  // the uncompressed tar bytes
std::string extract(const std::string& raw, const Json& entry, const std::string& dest_root);  // the extracted directory
void check_extracted(const std::string& directory, const Json& entry);
struct FeedRow { std::string file; long bytes = 0, raw_bytes = 0; std::string sha256; };
Json verify_feed(const std::string& directory, const std::string& pubkey, const std::string& expected_feed, std::vector<FeedRow>* rows = nullptr);

// ---- fetching
// Appends to the installer's trace (docs/install-trace.md) when one is running; otherwise does nothing.
class Trace {
 public:
  explicit Trace(const std::string& path = "");
  void event(const std::string& name, Json fields = Json::object());
  std::string path;
  long long start_us = 0;
};
bool allowed_url(const std::string& url);  // https, or http on loopback
// Download `url` to `dest`, refusing more than max_bytes. Records name, bytes and time in the trace.
long fetch(const std::string& url, const std::string& dest, long max_bytes, Trace* trace = nullptr, const std::string& name = "", int timeout = 30);

// Run argv (PATH lookup) with no stdin, collecting stdout and stderr; killed after timeout_s. Exit code 127: not found.
std::pair<int, std::string> run_capture(const std::vector<std::string>& argv, int timeout_s = 30);
std::string slurp(const std::string& path, bool* ok = nullptr, long limit = -1);
bool spit_file(const std::string& path, const std::string& data);
void remove_tree(const std::string& path);

}  // namespace daeext
