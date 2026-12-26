// SPDX-License-Identifier: BSD-2-Clause
// The S3 client and the checkpoint sink: the signature against the AWS documentation's published example, then put/get/list/delete
// (with paging and awkward key characters) against an in-process S3 server that verifies every signature, a wrong secret, and the
// epoch rule of the sink.
#include <unistd.h>

#include <algorithm>
#include <cstdlib>

#include "checkpoint.hpp"
#include "fake_s3.hpp"
#include "sha256.hpp"
#include "testutil.hpp"

using namespace farmd;

TEST(hmac_sha256_matches_rfc4231) {
  CHECK_EQ(hex_of(hmac_sha256(std::string(20, '\x0b'), "Hi There")), std::string("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));
  CHECK_EQ(hex_of(hmac_sha256("Jefe", "what do ya want for nothing?")), std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
  // a key longer than the block size is hashed first (RFC 4231 test case 6)
  CHECK_EQ(hex_of(hmac_sha256(std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First")),
           std::string("60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"));
}

TEST(sigv4_matches_the_aws_documentation_example) {
  // "Example: GET Object" from the AWS Signature Version 4 documentation for S3.
  std::map<std::string, std::string> h{{"Host", "examplebucket.s3.amazonaws.com"},
                                       {"Range", "bytes=0-9"},
                                       {"x-amz-content-sha256", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
                                       {"x-amz-date", "20130524T000000Z"}};
  std::string a = sigv4_authorization("GET", "/test.txt", "", h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "20130524T000000Z",
                                      "us-east-1", "AKIAIOSFODNN7EXAMPLE", "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY");
  CHECK_EQ(a, std::string("AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/20130524/us-east-1/s3/aws4_request, "
                          "SignedHeaders=host;range;x-amz-content-sha256;x-amz-date, "
                          "Signature=f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41"));
  // "Example: GET Bucket (List Objects)" with a query string
  std::map<std::string, std::string> h2{{"host", "examplebucket.s3.amazonaws.com"},
                                        {"x-amz-content-sha256", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
                                        {"x-amz-date", "20130524T000000Z"}};
  std::string b = sigv4_authorization("GET", "/", "max-keys=2&prefix=J", h2, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                                      "20130524T000000Z", "us-east-1", "AKIAIOSFODNN7EXAMPLE", "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY");
  CHECK(b.find("Signature=34b48302e7b5fa45bde8084f4b7868a86f0a534bc59db6670ed5711ef69dc6f7") != std::string::npos);
}

TEST(a_presigned_url_matches_the_aws_documentation_example_and_carries_no_secret) {
  // "Example: Presigned URL" from the AWS documentation (GET /test.txt, 86400 s).
  std::string q = s3_presign_query("examplebucket.s3.amazonaws.com", "/test.txt", "AKIAIOSFODNN7EXAMPLE", "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY", "us-east-1",
                                   "20130524T000000Z", 86400);
  CHECK_EQ(q, std::string("X-Amz-Algorithm=AWS4-HMAC-SHA256&X-Amz-Credential=AKIAIOSFODNN7EXAMPLE%2F20130524%2Fus-east-1%2Fs3%2Faws4_request&X-Amz-Date=20130524T000000Z"
                          "&X-Amz-Expires=86400&X-Amz-SignedHeaders=host&X-Amz-Signature=aeeed9bbccd4d02ee5c0109b86d86835f995330da4c265957d157751f604d404"));
  S3Options o;
  o.endpoint = "http://127.0.0.1:9"; o.bucket = "b"; o.access_key = "AKIDEXAMPLE"; o.secret_key = "SECRETSECRETSECRET";
  std::string u = s3_presign_get(o, "shards/abc", 60);
  CHECK(u.rfind("http://127.0.0.1:9/b/shards/abc?", 0) == 0);
  CHECK(u.find("X-Amz-Signature=") != std::string::npos);
  CHECK(u.find("SECRETSECRETSECRET") == std::string::npos);
  CHECK(u.find("X-Amz-Expires=60") != std::string::npos);
}

TEST(head_tells_whether_an_object_exists) {
  tu::FakeS3 s3;
  S3Store st(s3.options());
  std::string err;
  bool e = true;
  CHECK(st.head("shards/x", &e, &err));
  CHECK(!e);
  CHECK(st.put("shards/x", "body", &err));
  CHECK(st.head("shards/x", &e, &err));
  CHECK(e);
}

TEST(put_get_list_and_delete_against_a_server_that_verifies_signatures) {
  tu::FakeS3 s3;
  S3Store st(s3.options());
  std::string err, body;
  bool found = true;
  CHECK(st.put("jobs/a/000000000001.json", "{\"x\":1}", &err));
  CHECK(st.put("jobs/b/000000000001.json", "two", &err));
  CHECK(st.put("jobs/c/000000000001.json", "three", &err));
  CHECK(st.put("other/z", "not listed", &err));
  CHECK(st.put("jobs/we ird&key=1/000000000001.json", "odd", &err));   // spaces, '&' and '=' must be encoded in the path
  CHECK(st.get("jobs/a/000000000001.json", &body, &found, &err));
  CHECK(found);
  CHECK_EQ(body, std::string("{\"x\":1}"));
  CHECK(st.get("jobs/we ird&key=1/000000000001.json", &body, &found, &err));
  CHECK_EQ(body, std::string("odd"));
  CHECK(st.get("jobs/missing", &body, &found, &err));
  CHECK(!found);
  std::vector<std::string> keys;
  CHECK(st.list("jobs/", &keys, &err));          // four keys over two pages
  CHECK_EQ(keys.size(), 4u);
  CHECK(std::find(keys.begin(), keys.end(), "jobs/c/000000000001.json") != keys.end());
  CHECK(st.del("jobs/b/000000000001.json", &err));
  CHECK(st.del("jobs/b/000000000001.json", &err));   // already gone is fine
  keys.clear();
  CHECK(st.list("jobs/", &keys, &err));
  CHECK_EQ(keys.size(), 3u);
}

TEST(a_prefix_keeps_one_deployment_out_of_another) {
  tu::FakeS3 s3;
  S3Options o = s3.options();
  o.prefix = "farm1/";
  S3Store one(o);
  std::string err;
  CHECK(one.put("jobs/a/1.json", "x", &err));
  CHECK(s3.objects.count("farm1/jobs/a/1.json") == 1);
  std::vector<std::string> keys;
  CHECK(one.list("jobs/", &keys, &err));
  CHECK_EQ(keys.size(), 1u);
  CHECK_EQ(keys[0], std::string("jobs/a/1.json"));
}

TEST(a_wrong_secret_or_a_down_server_is_an_error_not_a_hang) {
  tu::FakeS3 s3;
  S3Options o = s3.options();
  o.secret_key = "wrong";
  std::string err;
  CHECK(!S3Store(o).put("k", "v", &err));
  CHECK(err.find("403") != std::string::npos);
  CHECK(err.find("SignatureDoesNotMatch") != std::string::npos);
  s3.down = true;
  CHECK(!S3Store(s3.options()).put("k", "v", &err));
  CHECK(err.find("503") != std::string::npos);
  S3Options dead = s3.options();
  dead.endpoint = "http://127.0.0.1:1";
  CHECK(!S3Store(dead).put("k", "v", &err));
}

TEST(credentials_come_from_files_or_the_environment_never_the_config) {
  tu::TmpDir d;
  { std::ofstream(d.path + "/ak") << "AKFILE\n"; std::ofstream(d.path + "/sk") << "SKFILE\n"; }
  S3Options o;
  std::string err;
  CHECK(s3_load_credentials(d.path + "/ak", d.path + "/sk", &o, &err));
  CHECK_EQ(o.access_key, std::string("AKFILE"));
  CHECK_EQ(o.secret_key, std::string("SKFILE"));   // trailing newline trimmed
  CHECK(!s3_load_credentials(d.path + "/nope", d.path + "/sk", &o, &err));
  setenv("FARMD_S3_ACCESS_KEY", "AKENV", 1);
  setenv("FARMD_S3_SECRET_KEY", "SKENV", 1);
  S3Options e;
  CHECK(s3_load_credentials("", "", &e, &err));
  CHECK_EQ(e.access_key, std::string("AKENV"));
  unsetenv("FARMD_S3_ACCESS_KEY");
  unsetenv("FARMD_S3_SECRET_KEY");
  unsetenv("AWS_ACCESS_KEY_ID");
  unsetenv("AWS_SECRET_ACCESS_KEY");
  CHECK(!s3_load_credentials("", "", &e, &err));
}

TEST(the_sink_never_lets_a_lower_epoch_replace_a_higher_one) {
  tu::FakeS3 s3;
  S3Sink sink(s3.options());
  std::string err;
  CHECK(sink.put("j1", 2, "{\"key\":\"j1\",\"epoch\":2}", &err));
  CHECK(sink.put("j1", 1, "{\"key\":\"j1\",\"epoch\":1}", &err));   // a partitioned old owner still writing
  CHECK(sink.put("j2", 1, "{\"key\":\"j2\",\"epoch\":1}", &err));
  std::vector<std::string> bodies;
  CHECK(sink.load(&bodies, &err));
  CHECK_EQ(bodies.size(), 2u);
  std::sort(bodies.begin(), bodies.end());
  CHECK_EQ(bodies[0], std::string("{\"key\":\"j1\",\"epoch\":2}"));
  // a later epoch from this process removes the one it supersedes
  CHECK(sink.put("j2", 3, "{\"key\":\"j2\",\"epoch\":3}", &err));
  CHECK(s3.objects.count("jobs/j2/000000000001.json") == 0);
  CHECK(s3.objects.count("jobs/j2/000000000003.json") == 1);
}

// Against a real server, when asked: FARMD_S3_LIVE_ENDPOINT=http://host:port FARMD_S3_LIVE_BUCKET=BUCKET with credentials in
// FARMD_S3_ACCESS_KEY / FARMD_S3_SECRET_KEY (or the key files named by FARMD_S3_LIVE_ACCESS_FILE / FARMD_S3_LIVE_SECRET_FILE).
// Works in a throwaway prefix and removes what it wrote. Without the variable it does nothing.
TEST(a_real_s3_server_accepts_the_same_requests_when_one_is_named) {
  const char* ep = getenv("FARMD_S3_LIVE_ENDPOINT");
  if (!ep || !getenv("FARMD_S3_LIVE_BUCKET")) return;
  S3Options o;
  o.endpoint = ep;
  o.bucket = getenv("FARMD_S3_LIVE_BUCKET") ? getenv("FARMD_S3_LIVE_BUCKET") : "";
  if (getenv("FARMD_S3_LIVE_REGION")) o.region = getenv("FARMD_S3_LIVE_REGION");
  o.prefix = "selftest-" + std::to_string(getpid()) + "/";
  std::string err;
  const char* af = getenv("FARMD_S3_LIVE_ACCESS_FILE");
  const char* sf = getenv("FARMD_S3_LIVE_SECRET_FILE");
  CHECK(s3_load_credentials(af ? af : "", sf ? sf : "", &o, &err));
  S3Sink sink(o);
  CHECK(sink.put("jobs-a", 1, "{\"key\":\"jobs-a\",\"epoch\":1}", &err));
  CHECK(sink.put("jobs-a", 2, "{\"key\":\"jobs-a\",\"epoch\":2}", &err));
  CHECK(sink.put("jobs-b", 1, "{\"key\":\"jobs-b\",\"epoch\":1}", &err));
  if (!err.empty()) std::cerr << "live: " << err << "\n";
  std::vector<std::string> bodies;
  CHECK(sink.load(&bodies, &err));
  CHECK_EQ(bodies.size(), 2u);
  std::vector<std::string> keys;
  CHECK(sink.store().list("", &keys, &err));
  for (const auto& k : keys) sink.store().del(k, &err);
  keys.clear();
  CHECK(sink.store().list("", &keys, &err));
  CHECK_EQ(keys.size(), 0u);
}

TEST_MAIN()
