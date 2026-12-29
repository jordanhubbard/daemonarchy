// SPDX-License-Identifier: BSD-2-Clause
#include "s3.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

#include "http.hpp"
#include "json.hpp"
#include "sha256.hpp"

namespace farmd {
namespace {
std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
bool slurp_secret(const std::string& path, std::string* out) {
  std::ifstream f(path);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = trim(ss.str());
  return !out->empty();
}
std::string amz_now() {
  time_t t = time(nullptr);
  struct tm g;
  gmtime_r(&t, &g);
  char b[32];
  strftime(b, sizeof b, "%Y%m%dT%H%M%SZ", &g);
  return b;
}
// Object paths: every segment percent-encoded, slashes kept. S3 does not encode twice.
std::string encode_path(const std::string& p) {
  std::string o;
  size_t i = 0;
  while (i <= p.size()) {
    size_t j = p.find('/', i);
    if (j == std::string::npos) j = p.size();
    o += url_encode(p.substr(i, j - i));
    if (j < p.size()) o.push_back('/');
    i = j + 1;
  }
  return o;
}
std::string xml_unescape(std::string s) {
  const char* from[] = {"&lt;", "&gt;", "&quot;", "&apos;", "&amp;"};
  const char* to[] = {"<", ">", "\"", "'", "&"};
  for (int k = 0; k < 5; ++k) {
    size_t p = 0;
    while ((p = s.find(from[k], p)) != std::string::npos) { s.replace(p, strlen(from[k]), to[k]); p += strlen(to[k]); }
  }
  return s;
}
// All text between <tag> and </tag>, in order.
std::vector<std::string> xml_all(const std::string& x, const std::string& tag) {
  std::vector<std::string> out;
  std::string open = "<" + tag + ">", close = "</" + tag + ">";
  size_t p = 0;
  while ((p = x.find(open, p)) != std::string::npos) {
    size_t e = x.find(close, p + open.size());
    if (e == std::string::npos) break;
    out.push_back(xml_unescape(x.substr(p + open.size(), e - p - open.size())));
    p = e + close.size();
  }
  return out;
}
}  // namespace

bool s3_load_credentials(const std::string& access_file, const std::string& secret_file, S3Options* o, std::string* err) {
  if (!access_file.empty() || !secret_file.empty()) {
    if (!slurp_secret(access_file, &o->access_key) || !slurp_secret(secret_file, &o->secret_key)) {
      *err = "cannot read S3 credential files " + access_file + " / " + secret_file;
      return false;
    }
    return true;
  }
  const char* a = getenv("FARMD_S3_ACCESS_KEY");
  const char* s = getenv("FARMD_S3_SECRET_KEY");
  if (!a || !s) { a = getenv("AWS_ACCESS_KEY_ID"); s = getenv("AWS_SECRET_ACCESS_KEY"); }
  if (!a || !s || !*a || !*s) { *err = "no S3 credentials: set access_key_file and secret_key_file, or FARMD_S3_ACCESS_KEY and FARMD_S3_SECRET_KEY"; return false; }
  o->access_key = a;
  o->secret_key = s;
  return true;
}

bool s3_load_instance_role(S3Options* o, long long* expires, std::string* err, const std::string& imds) {
  Response r;
  if (!http_request(imds, "PUT", "/latest/api/token", {{"X-aws-ec2-metadata-token-ttl-seconds", "300"}}, "", &r, err, 5) || r.status != 200) {
    if (err->empty()) *err = "IMDS token: status " + std::to_string(r.status);
    return false;
  }
  std::map<std::string, std::string> h{{"X-aws-ec2-metadata-token", trim(r.body)}};
  Response role;
  if (!http_request(imds, "GET", "/latest/meta-data/iam/security-credentials/", h, "", &role, err, 5) || role.status != 200 || trim(role.body).empty()) {
    if (err->empty()) *err = "no instance role attached (IMDS status " + std::to_string(role.status) + ")";
    return false;
  }
  std::string name = trim(role.body.substr(0, role.body.find('\n')));
  Response c;
  if (!http_request(imds, "GET", "/latest/meta-data/iam/security-credentials/" + name, h, "", &c, err, 5) || c.status != 200) {
    if (err->empty()) *err = "IMDS credentials: status " + std::to_string(c.status);
    return false;
  }
  Json j;
  std::string perr;
  if (!Json::parse(c.body, &j, &perr) || j.get("AccessKeyId").str().empty()) { *err = "IMDS credentials: unreadable answer"; return false; }
  o->access_key = j.get("AccessKeyId").str();
  o->secret_key = j.get("SecretAccessKey").str();
  o->session_token = j.get("Token").str();
  struct tm g;
  memset(&g, 0, sizeof g);
  *expires = strptime(j.get("Expiration").str().c_str(), "%Y-%m-%dT%H:%M:%SZ", &g) ? static_cast<long long>(timegm(&g)) : static_cast<long long>(time(nullptr)) + 600;
  return true;
}

std::string sigv4_authorization(const std::string& method, const std::string& canonical_uri, const std::string& canonical_query,
                                const std::map<std::string, std::string>& headers, const std::string& payload_hash,
                                const std::string& amz_date, const std::string& region, const std::string& access_key,
                                const std::string& secret_key) {
  std::map<std::string, std::string> h;
  for (const auto& kv : headers) h[lower(kv.first)] = trim(kv.second);
  std::string canon_headers, signed_headers;
  for (const auto& kv : h) {
    canon_headers += kv.first + ":" + kv.second + "\n";
    signed_headers += (signed_headers.empty() ? "" : ";") + kv.first;
  }
  std::string canonical = method + "\n" + canonical_uri + "\n" + canonical_query + "\n" + canon_headers + "\n" + signed_headers + "\n" + payload_hash;
  std::string day = amz_date.substr(0, 8), scope = day + "/" + region + "/s3/aws4_request";
  std::string to_sign = "AWS4-HMAC-SHA256\n" + amz_date + "\n" + scope + "\n" + sha256_hex(canonical);
  std::string k = hmac_sha256("AWS4" + secret_key, day);
  k = hmac_sha256(k, region);
  k = hmac_sha256(k, "s3");
  k = hmac_sha256(k, "aws4_request");
  return "AWS4-HMAC-SHA256 Credential=" + access_key + "/" + scope + ", SignedHeaders=" + signed_headers + ", Signature=" + hex_of(hmac_sha256(k, to_sign));
}

std::string s3_presign_query(const std::string& host, const std::string& canonical_uri, const std::string& access_key, const std::string& secret_key,
                             const std::string& region, const std::string& amz_date, long long ttl) {
  std::string day = amz_date.substr(0, 8), scope = day + "/" + region + "/s3/aws4_request";
  std::map<std::string, std::string> q{{"X-Amz-Algorithm", "AWS4-HMAC-SHA256"}, {"X-Amz-Credential", access_key + "/" + scope}, {"X-Amz-Date", amz_date},
                                       {"X-Amz-Expires", std::to_string(ttl)}, {"X-Amz-SignedHeaders", "host"}};
  std::vector<std::pair<std::string, std::string>> enc;
  for (const auto& kv : q) enc.push_back({url_encode(kv.first), url_encode(kv.second)});
  std::sort(enc.begin(), enc.end());
  std::string qs;
  for (const auto& kv : enc) qs += (qs.empty() ? "" : "&") + kv.first + "=" + kv.second;
  std::string canonical = "GET\n" + canonical_uri + "\n" + qs + "\nhost:" + host + "\n\nhost\nUNSIGNED-PAYLOAD";
  std::string to_sign = "AWS4-HMAC-SHA256\n" + amz_date + "\n" + scope + "\n" + sha256_hex(canonical);
  std::string k = hmac_sha256("AWS4" + secret_key, day);
  k = hmac_sha256(k, region);
  k = hmac_sha256(k, "s3");
  k = hmac_sha256(k, "aws4_request");
  return qs + "&X-Amz-Signature=" + hex_of(hmac_sha256(k, to_sign));
}

std::string s3_presign_get(const S3Options& o, const std::string& key, long long ttl, const std::string& amz_date) {
  std::string ep = o.endpoint;
  while (!ep.empty() && ep.back() == '/') ep.pop_back();
  std::string authority = ep.substr(ep.find("://") == std::string::npos ? 0 : ep.find("://") + 3);
  std::string uri = "/" + url_encode(o.bucket) + "/" + encode_path(o.prefix + key);
  return ep + uri + "?" + s3_presign_query(authority, uri, o.access_key, o.secret_key, o.region, amz_date.empty() ? amz_now() : amz_date, ttl);
}

bool S3Store::call(const std::string& method, const std::string& key, const std::map<std::string, std::string>& query, const std::string& body,
                   int* status, std::string* resp, std::string* err) {
  std::string ep = o_.endpoint;
  while (!ep.empty() && ep.back() == '/') ep.pop_back();
  std::string authority = ep.substr(ep.find("://") == std::string::npos ? 0 : ep.find("://") + 3);   // what the client sends as Host
  std::string uri = "/" + url_encode(o_.bucket) + (key.empty() ? "" : "/" + encode_path(o_.prefix + key));
  std::vector<std::pair<std::string, std::string>> q;
  for (const auto& kv : query) q.push_back({url_encode(kv.first), url_encode(kv.second)});
  std::sort(q.begin(), q.end());
  std::string qs;
  for (const auto& kv : q) qs += (qs.empty() ? "" : "&") + kv.first + "=" + kv.second;
  std::string date = amz_now(), hash = sha256_hex(body);
  std::map<std::string, std::string> hs{{"host", authority}, {"x-amz-content-sha256", hash}, {"x-amz-date", date}};
  std::map<std::string, std::string> send{{"x-amz-content-sha256", hash}, {"x-amz-date", date}};
  if (!o_.session_token.empty()) { hs["x-amz-security-token"] = o_.session_token; send["x-amz-security-token"] = o_.session_token; }
  send["Authorization"] = sigv4_authorization(method, uri, qs, hs, hash, date, o_.region, o_.access_key, o_.secret_key);
  Response r;
  if (!http_request(ep, method, uri + (qs.empty() ? "" : "?" + qs), send, body, &r, err, o_.timeout)) return false;
  *status = r.status;
  *resp = r.body;
  return true;
}

namespace {
std::string why(int status, const std::string& body) {
  auto c = xml_all(body, "Code"), m = xml_all(body, "Message");
  return "S3 status " + std::to_string(status) + (c.empty() ? "" : " " + c[0]) + (m.empty() ? "" : ": " + m[0]);
}
}  // namespace

bool S3Store::put(const std::string& key, const std::string& body, std::string* err) {
  int st = 0;
  std::string resp;
  if (!call("PUT", key, {}, body, &st, &resp, err)) return false;
  if (st / 100 != 2) { *err = why(st, resp); return false; }
  return true;
}

bool S3Store::get(const std::string& key, std::string* body, bool* found, std::string* err) {
  int st = 0;
  *found = false;
  if (!call("GET", key, {}, "", &st, body, err)) return false;
  if (st == 404) return true;
  if (st / 100 != 2) { *err = why(st, *body); return false; }
  *found = true;
  return true;
}

bool S3Store::head(const std::string& key, bool* exists, std::string* err) {
  int st = 0;
  std::string resp;
  *exists = false;
  if (!call("HEAD", key, {}, "", &st, &resp, err)) return false;
  if (st == 404) return true;
  if (st / 100 != 2) { *err = "S3 status " + std::to_string(st); return false; }
  *exists = true;
  return true;
}

bool S3Store::del(const std::string& key, std::string* err) {
  int st = 0;
  std::string resp;
  if (!call("DELETE", key, {}, "", &st, &resp, err)) return false;
  if (st / 100 != 2 && st != 404) { *err = why(st, resp); return false; }
  return true;
}

bool S3Store::list(const std::string& prefix, std::vector<std::string>* keys, std::string* err) {
  std::string token;
  for (int page = 0; page < 1000; ++page) {
    std::map<std::string, std::string> q{{"list-type", "2"}, {"prefix", o_.prefix + prefix}};
    if (!token.empty()) q["continuation-token"] = token;
    int st = 0;
    std::string resp;
    if (!call("GET", "", q, "", &st, &resp, err)) return false;
    if (st / 100 != 2) { *err = why(st, resp); return false; }
    for (auto& k : xml_all(resp, "Key")) keys->push_back(k.compare(0, o_.prefix.size(), o_.prefix) == 0 ? k.substr(o_.prefix.size()) : k);
    auto t = xml_all(resp, "IsTruncated"), n = xml_all(resp, "NextContinuationToken");
    if (t.empty() || t[0] != "true" || n.empty()) return true;
    token = n[0];
  }
  *err = "S3 listing did not end";
  return false;
}

}  // namespace farmd
