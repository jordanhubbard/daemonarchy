// SPDX-License-Identifier: BSD-2-Clause
// Source shards (docs/source-shards.md, docs/roadmap/farm-source-distribution.md): a commit is cut into content-addressed shards, a worker
// assembles the identical tree from them. This is the C++ replacement of scripts/fleet/srcsync.py; the shard bytes are the same, so shards
// already in a store stay valid.
//
//   dispatcher  publish():   cut a commit into shards (deterministic `git archive`, gzip level 6 without a name or time), upload what the
//                            store lacks, write manifests/<commit>.json.  with_urls(): the manifest with, per shard, where to take it from.
//   worker      fetch():     read a manifest (with URLs), take the shards the cache lacks (mesh holders first, then the listed peers, then
//                            the store), verify every digest, assemble the tree (hard links to a base tree, tar and gzip in-process).
//               gc():        drop old trees and the shards only they used.
//
// A shard is the `git archive` of one directory, minus the directories that have a shard of their own (manifest version 2: a component larger than
// SplitPlan::max_raw is cut by subdirectory, so a build that reads a few headers of the kernel does not take the whole kernel): one per package
// (pkgs/<category>/<name>) or per piece of a large one (pkgs/kernel/core/dev/mlx5), one per other top-level directory, one for the loose files of the
// root ("."), one for the loose files of pkgs/ ("pkgs/."). A worker verifies every digest, so a peer or a store can be slow or wrong without being
// able to corrupt a tree.
//
// Failures are std::runtime_error with the reason.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "json.hpp"
#include "s3.hpp"

namespace farmd {
namespace srcsync {

using LogFn = std::function<void(const std::string&)>;

extern const char* const kMtime;   // "2000-01-01T00:00:00Z": fixed, so the same tree is the same archive

// ---- shards ------------------------------------------------------------------------------------------------------------------------------
// Manifest versions this code reads (and writes: 2). Version 1 has one shard per component and no nested shards; version 2 may cut a component into a shard
// for its own files and one per large subdirectory, and says so with "nested": true on the shard whose directory holds the others. A newer version is refused
// with a message that says to update farmd (check_manifest).
constexpr int kManifestVersion = 2;
void check_manifest(const Json& manifest);   // throws for a version this code does not know

// The component of a file in the version 1 layout: pkgs/<category>/<name>, else pkgs/. for a loose file of pkgs/, else the top-level directory, else ".".
std::string shard_of(const std::string& path);
// The version 1 shard that holds the BUILD file of a Bazel package ("" is the root package): pkgs/<category>/<name>/... -> pkgs/<category>/<name>, build/rules -> build.
std::string shard_of_package(const std::string& package);
// The package of a label ("//pkgs/ftp/curl:curl" -> "pkgs/ftp/curl", "//:world" -> ""); false for a label outside the main repository ("@x//y").
bool package_of_label(const std::string& label, std::string* package);

// Where a file or a directory lives, given the shards of a manifest. A shard is a directory (its "path"); a file belongs to the deepest shard directory above it.
// Needs nothing but the shard paths, so it works for a version 1 manifest (the components) as well.
class ShardMap {
 public:
  explicit ShardMap(const std::set<std::string>& shard_paths);
  explicit ShardMap(const Json& manifest);
  // The shard of the files directly in `dir` ("" is the root of the tree), and of the file `path`. The loose shards "." and "pkgs/." take the files of the root and of
  // pkgs/ and pkgs/<category>/. A directory with no shard above it (a tree that is not this manifest's) falls back to its version 1 component.
  std::string shard_of_dir(const std::string& dir) const;
  std::string shard_of(const std::string& path) const;
  // The shards a build that reads these directories needs, plus the two loose ones (the root files and the pkgs/ files every build reads).
  std::set<std::string> working_set(const std::set<std::string>& dirs) const;
  const std::set<std::string>& paths() const { return paths_; }
 private:
  std::set<std::string> paths_;
};

// How a large component is cut: a directory whose files add up to more than max_raw bytes (uncompressed) is a shard of its own files, and each subdirectory of at
// least min_raw bytes is cut the same way. A shard of ~32 MiB raw is 6 to 9 MB gzipped (docs/source-shards.md). enabled=false: version 1, a shard per component.
struct SplitPlan {
  bool enabled = true;
  long long max_raw = 32LL << 20;
  long long min_raw = 1LL << 20;
};
// The directories that are shards, for the files of a tree ({path, size}); pure and deterministic. The loose shards are not in it.
std::set<std::string> plan_shards(const std::vector<std::pair<std::string, long long>>& files, const SplitPlan& plan);

// ---- stores --------------------------------------------------------------------------------------------------------------------------------
// Where shards and manifests are kept: an S3-compatible bucket, or a directory (tests, a shared filesystem).
class Store {
 public:
  virtual ~Store() = default;
  virtual bool exists(const std::string& key) = 0;                       // throws when the store cannot be asked
  virtual void put(const std::string& key, const std::string& body) = 0;
  virtual std::string get(const std::string& key) = 0;
  // A URL a worker can GET the object from, valid ttl seconds (a presigned URL: the worker needs no credential).
  virtual std::string url(const std::string& key, long long ttl) const = 0;
  // The same store as a VM behind NAT sees it (http://10.0.2.2:9100): the signature covers the host. nullptr for a store without endpoints.
  virtual std::unique_ptr<Store> with_endpoint(const std::string& endpoint) const { (void)endpoint; return nullptr; }
};
std::unique_ptr<Store> make_dir_store(const std::string& path);
std::unique_ptr<Store> make_s3_store(const S3Options& o);

// ---- publish (dispatcher) ------------------------------------------------------------------------------------------------------------------
// {shard path: [file paths]} for the whole tree of commit, and for each shard the shards nested in its directory (`nested`, when asked for).
std::map<std::string, std::vector<std::string>> list_shards(const std::string& repo, const std::string& commit, const SplitPlan& plan = SplitPlan(),
                                                            std::map<std::string, std::vector<std::string>>* nested = nullptr);
// The bytes of one shard (a gzipped tar). Cut from tree objects, not from the commit: an archive of a commit carries the commit id in a header.
// `nested`: the directories (relative to the shard's) left out because they are shards of their own.
std::string make_shard(const std::string& repo, const std::string& commit, const std::string& shard, const std::vector<std::string>& files,
                       const std::vector<std::string>& nested = {});
// Cuts commit into shards, uploads what the store lacks, stores and returns the manifest {"version":2,"commit":C,"split":{max_raw,min_raw},"shards":[{path,sha256,size[,nested]}]}
// (version 1, no "split": with plan.enabled false). cache_dir remembers the shard of a directory tree id ("" for ~/.cache/srcsync).
Json publish(const std::string& repo, const std::string& commit, Store& store, const std::string& cache_dir = "", int workers = 8, const LogFn& log = nullptr,
             const SplitPlan& plan = SplitPlan());
// A copy of the manifest with, per shard, "urls": the peers, then the store (as seen from `endpoint`, if given).
// With `only`, just those shards get URLs (the request for an on-demand fetch names the rest only by digest: no presigning, no bytes, for shards nobody will take).
Json with_urls(const Json& manifest, const Store& store, const std::vector<std::string>& peers, long long ttl = 21600, const std::string& endpoint = "",
               const std::set<std::string>* only = nullptr);

// ---- fetch (worker) --------------------------------------------------------------------------------------------------------------------------
using HoldersFn = std::function<std::map<std::string, std::vector<std::string>>(const std::set<std::string>&)>;   // sha -> farmd endpoints

struct FetchOptions {
  std::string dest;                        // the tree to assemble (absolute)
  std::string cache;                       // the shard cache, files named by sha256
  std::string base;                        // a tree assembled by this code whose unchanged shards are carried over by hard link ("" for none)
  int jobs = 8;
  std::vector<std::string> mesh;           // farmd endpoints to ask which mesh members hold the shards (the first that answers is used)
  HoldersFn holders;                       // this node's own holder table, asked before `mesh`
  int peer_timeout = 8, store_timeout = 300;
  LogFn log;
  std::function<bool()> cancelled;         // polled between shards: true stops the fetch (farmd shutting down)
  // On-demand assembly: only these shards (by path) are taken and unpacked. Empty means the whole tree. A tree that does not hold every shard of the manifest is
  // PARTIAL: it carries .synced-partial instead of .synced (so nothing that wants a whole tree takes it for one) and .shards.json lists the shards it has.
  std::set<std::string> only;
  // Add the shards of `only` that dest lacks to the tree already at dest, in place (each shard becomes visible whole, by one rename). Nothing is removed and the
  // base is not used. Calls for the same dest are serialized. When the tree is complete afterwards .synced replaces .synced-partial.
  bool extend = false;
};
// Assembles the tree of the manifest at opt.dest (every shard is streamed: downloaded to a file, hashed on the way, and unpacked from the file; nothing is held whole). Returns {cached, fetched, peer, store, reused, fetched_bytes[, mesh], partial, present, total}. Writes
// dest/.shards.json and dest/.synced (dest/.synced-partial for a partial tree).
Json fetch(const Json& manifest, const FetchOptions& opt);

// ---- gc (worker) -----------------------------------------------------------------------------------------------------------------------------
struct GcOptions {
  std::string farm_dir, cache;
  int keep = 2;
  long long min_age = 1800;                // a shard, and a tree, younger than this (seconds) is kept: a fetch in flight has shards no tree lists yet, a task just
                                           // queued has not started in its tree yet
  std::set<std::string> busy;              // names of trees a running or queued task builds in: never removed
  std::vector<std::string> task_args;      // every argument of every running or queued task: a tree whose name appears in one as a path component is busy
  LogFn log;
  std::function<bool()> cancelled;
};
// Whether `text` names the tree `name` as a path component: "/NAME" followed by the end or a character that cannot continue a name. That covers
// $HOME/bz/farm/NAME, ~/bz/farm/NAME, ${HOME}/bz/farm/NAME and the absolute path, inside a script argument ("cd TREE && bazel ...") or alone.
bool mentions_tree(const std::string& text, const std::string& name);
// Names of the trees under farm_dir that a task in `tasks` ({"tasks":[{"args":[...]}]}, running and queued ones) names in its arguments.
std::set<std::string> busy_trees(const std::string& farm_dir, const Json& tasks);
// Keeps the `keep` newest trees assembled by this code (or by an older sync: they take the same disk), the busy ones and the shards they use.
// Returns {trees_removed, shards_removed}.
Json gc(const GcOptions& opt);

// ---- pieces (exposed for the tests) -----------------------------------------------------------------------------------------------------------
// The gzip a shard is wrapped in: header without flags or time, deflate level 6, and one OS byte that names the writer. 255 (unknown, the default)
// is what Python 3.13+ writes; 3 (Unix) is what `gzip -n` and Python 3.12 write. The byte is part of a shard's digest, so a farm whose store holds shards
// cut by one of them sets it to the same (srcsync.gzip_os in the farm config, --gzip-os of farmctl srcsync publish) to find them again.
void set_gzip_os(int os);
std::string gzip_bytes(const std::string& data);
// Unpacks a gzipped ustar/pax archive under root (paths below root only); the names of the non-directory members, in order. The _file form reads the archive
// from a file in pieces.
std::vector<std::string> extract_tgz(const std::string& gz, const std::string& root);
std::vector<std::string> extract_tgz_file(const std::string& path, const std::string& root);
bool rm_rf(const std::string& path);
bool link_tree(const std::string& from, const std::string& to);   // cp -Rl: directories are new, files are hard links, symlinks are copied
bool mkdir_p(const std::string& path);

}  // namespace srcsync
}  // namespace farmd
