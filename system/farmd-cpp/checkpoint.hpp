// SPDX-License-Identifier: BSD-2-Clause
// Where the mesh keeps a copy of its job ledger outside the node, so the view survives losing nodes.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "s3.hpp"

namespace farmd {

class CheckpointSink {
 public:
  virtual ~CheckpointSink() = default;
  // Stores the record body of job key at the given epoch. A record at a lower epoch must never replace one at a higher epoch.
  virtual bool put(const std::string& key, long long epoch, const std::string& body, std::string* err) = 0;
  // Every stored record body (the newest epoch of each job).
  virtual bool load(std::vector<std::string>* bodies, std::string* err) = 0;
};

// Objects jobs/KEY/EPOCH.json in an S3-compatible store. One object per epoch means a partitioned old owner that is still writing epoch
// N cannot overwrite the record a takeover wrote at epoch N+1; load() reads the highest epoch of each job, and put() removes the
// epochs it supersedes.
class S3Sink : public CheckpointSink {
 public:
  explicit S3Sink(S3Options o) : store_(std::move(o)) {}
  bool put(const std::string& key, long long epoch, const std::string& body, std::string* err) override;
  bool load(std::vector<std::string>* bodies, std::string* err) override;
  S3Store& store() { return store_; }

 private:
  S3Store store_;
  std::map<std::string, long long> last_;   // epoch last written per key, to delete the one it replaces
};

}  // namespace farmd
