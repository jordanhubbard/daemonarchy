// SPDX-License-Identifier: BSD-2-Clause
// A small S3 client: path-style requests signed with AWS Signature V4. It speaks to any S3-compatible server (self-hosted or cloud) and knows nothing else about either: the endpoint, region and credentials decide which one it is.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace farmd {

struct S3Options {
  std::string endpoint;            // http://host:port or https://host[:port]
  std::string bucket, prefix;      // objects live under bucket/prefix
  std::string region = "us-east-1";   // self-hosted servers usually accept any; a cloud needs the bucket's
  std::string access_key, secret_key;
  std::string session_token;       // temporary credentials (an instance role): sent as x-amz-security-token and signed
  int timeout = 10;                // seconds per request
};

// Reads S3 credentials: the two files when given, else FARMD_S3_ACCESS_KEY / FARMD_S3_SECRET_KEY, else AWS_ACCESS_KEY_ID /
// AWS_SECRET_ACCESS_KEY. They are never taken from the config file itself.
bool s3_load_credentials(const std::string& access_file, const std::string& secret_file, S3Options* o, std::string* err);

// Temporary credentials of the EC2 instance role, from IMDSv2 (token, role name, credentials; no key is read from or written to a file). Fills the three
// credential fields of *o and sets *expires (unix seconds). `imds` is the metadata endpoint, "http://169.254.169.254" on EC2.
bool s3_load_instance_role(S3Options* o, long long* expires, std::string* err, const std::string& imds = "http://169.254.169.254");

// The Authorization header value for one request. headers are the headers to sign (names any case, values as sent: at least host,
// x-amz-content-sha256 and x-amz-date). Exposed for the known-answer test.
std::string sigv4_authorization(const std::string& method, const std::string& canonical_uri, const std::string& canonical_query,
                                const std::map<std::string, std::string>& headers, const std::string& payload_hash,
                                const std::string& amz_date, const std::string& region, const std::string& access_key,
                                const std::string& secret_key);

// The query string (with X-Amz-Signature last) of a presigned GET: `host` as the client will send it, `canonical_uri` already percent-encoded.
// Exposed for the known-answer test (the example of the AWS documentation).
std::string s3_presign_query(const std::string& host, const std::string& canonical_uri, const std::string& access_key, const std::string& secret_key,
                             const std::string& region, const std::string& amz_date, long long ttl);
// A presigned GET URL for the object, valid ttl seconds: whoever holds it needs no credential. amz_date "" is now.
std::string s3_presign_get(const S3Options& o, const std::string& key, long long ttl, const std::string& amz_date = "");

class S3Store {
 public:
  explicit S3Store(S3Options o) : o_(std::move(o)) {}
  bool put(const std::string& key, const std::string& body, std::string* err);
  bool get(const std::string& key, std::string* body, bool* found, std::string* err);
  bool head(const std::string& key, bool* exists, std::string* err);       // HEAD: whether the object exists
  bool del(const std::string& key, std::string* err);                         // a missing object is success
  bool list(const std::string& prefix, std::vector<std::string>* keys, std::string* err);   // keys relative to the store prefix
  const S3Options& options() const { return o_; }

 private:
  bool call(const std::string& method, const std::string& key, const std::map<std::string, std::string>& query, const std::string& body,
            int* status, std::string* resp, std::string* err);
  S3Options o_;
};

}  // namespace farmd
