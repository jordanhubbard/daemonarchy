// SPDX-License-Identifier: BSD-2-Clause
// Lua and JSON config loading: conversion, sandbox, errors, and that the result drives Config.
#include <cstdlib>

#include "config.hpp"
#include "config_file.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
bool lua(const std::string& src, Json* j, std::string* err) { return farmd::load_lua_source(src, "=test", j, err); }
}  // namespace

TEST(lua_table_becomes_json) {
  Json j;
  std::string e;
  CHECK(lua(R"(return { node = "w1", max_running = 4, thresholds = { run = 0.8, reject = 0.95 }, tags = { "a", "b" }, on = true, big = 3.0 })", &j, &e));
  CHECK_EQ(j.get("node").str(), std::string("w1"));
  CHECK_EQ(j.get("max_running").as_int(), 4LL);
  CHECK(j.get("max_running").is_int());
  CHECK(j.get("big").is_int());
  CHECK_EQ(j.get("thresholds").get("reject").as_double(), 0.95);
  CHECK_EQ(j.get("tags").arr().size(), size_t(2));
  CHECK_EQ(j.get("tags").arr()[1].str(), std::string("b"));
  CHECK(j.get("on").as_bool());
}

TEST(lua_can_compute_and_read_env) {
  setenv("FARMD_TEST_NODE", "from-env", 1);
  Json j;
  std::string e;
  CHECK(lua(R"(local n = 2 * 3
return { node = env("FARMD_TEST_NODE"), max_running = n, other = env("FARMD_TEST_UNSET_VAR", "dflt"), s = string.format("%d-x", n) })", &j, &e));
  CHECK_EQ(j.get("node").str(), std::string("from-env"));
  CHECK_EQ(j.get("max_running").as_int(), 6LL);
  CHECK_EQ(j.get("other").str(), std::string("dflt"));
  CHECK_EQ(j.get("s").str(), std::string("6-x"));
}

TEST(lua_sandbox_has_no_io_os_require_load) {
  for (const char* body : {"return { x = io.open('/etc/passwd') }", "return { x = os.getenv('HOME') }", "return { x = require('os') }",
                           "return { x = load('return 1')() }", "return { x = dofile('/etc/passwd') }", "return { x = package.path }", "return { x = debug.traceback() }"}) {
    Json j;
    std::string e;
    CHECK(!lua(body, &j, &e));
    CHECK(!e.empty());
  }
}

TEST(lua_errors_are_reported_not_fatal) {
  Json j;
  std::string e;
  CHECK(!lua("return {", &j, &e));                         // syntax error
  CHECK(!lua("return 5", &j, &e));                         // not a table
  CHECK(e.find("return {") != std::string::npos);
  CHECK(!lua("error('boom')", &j, &e));
  CHECK(e.find("boom") != std::string::npos);
  CHECK(!lua("return { f = function() end }", &j, &e));    // functions cannot be config
  CHECK(!lua("while true do end", &j, &e));                // instruction budget
  CHECK(e.find("too long") != std::string::npos);
  CHECK(!lua("return { 1, 2, a = 3 }", &j, &e));           // mixed table
}

TEST(lua_and_json_files_load_and_make_a_config) {
  TmpDir td;
  std::ofstream(td.path + "/c.lua") << R"(return { node = "lua-node", listen = "127.0.0.1:0", state_dir = ")" << td.path << R"(/st",
  max_backlog = 7, kinds = { echo = { argv = { "/bin/echo" }, description = "echo" } } })";
  std::ofstream(td.path + "/c.json") << R"({"node":"json-node","listen":"127.0.0.1:0","state_dir":")" << td.path << R"(/st2","max_backlog":9})";
  Json a, b;
  std::string e;
  CHECK(farmd::load_config_file(td.path + "/c.lua", &a, &e));
  CHECK(farmd::load_config_file(td.path + "/c.json", &b, &e));
  farmd::Config ca, cb;
  CHECK(farmd::Config::from_json(a, {}, &ca, &e));
  CHECK(farmd::Config::from_json(b, {}, &cb, &e));
  CHECK_EQ(ca.node, std::string("lua-node")); CHECK_EQ(ca.sched.max_backlog, 7);
  CHECK_EQ(cb.node, std::string("json-node")); CHECK_EQ(cb.sched.max_backlog, 9);
  CHECK(ca.kinds.count("echo"));
  CHECK(!farmd::load_config_file(td.path + "/missing.lua", &a, &e));
}

TEST(mesh_checkpoint_config_names_an_s3_server_and_key_files_only) {
  Json j;
  std::string e;
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true,
    checkpoint = { endpoint = "http://store.example:9000", bucket = "ck", prefix = "farm1/", region = "eu-west-1",
                   access_key_file = "/etc/farmd/ak", secret_key_file = "/etc/farmd/sk" } } })", &j, &e));
  farmd::Config c;
  CHECK(farmd::Config::from_json(j, {}, &c, &e));
  CHECK(c.mesh.checkpoint.enabled);
  CHECK_EQ(c.mesh.checkpoint.endpoint, std::string("http://store.example:9000"));
  CHECK_EQ(c.mesh.checkpoint.bucket, std::string("ck"));
  CHECK_EQ(c.mesh.checkpoint.region, std::string("eu-west-1"));
  CHECK_EQ(c.mesh.checkpoint.secret_key_file, std::string("/etc/farmd/sk"));
  // the region defaults to the SigV4 conventional one; the bucket has no default and is required
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true, checkpoint = { endpoint = "http://h:9100", bucket = "b" } } })", &j, &e));
  farmd::Config d;
  CHECK(farmd::Config::from_json(j, {}, &d, &e));
  CHECK_EQ(d.mesh.checkpoint.bucket, std::string("b"));
  CHECK_EQ(d.mesh.checkpoint.region, std::string("us-east-1"));
  // mDNS seeding of the mesh
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true, mdns = true, mdns_interval = 5 } })", &j, &e));
  farmd::Config md;
  CHECK(farmd::Config::from_json(j, {}, &md, &e));
  CHECK(md.mesh.mdns);
  CHECK_EQ(md.mesh.mdns_interval, 5.0);
  CHECK(!d.mesh.mdns);                          // off unless asked for
  // no bucket, no endpoint, or another kind is refused rather than guessed
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true, checkpoint = { endpoint = "http://h:1" } } })", &j, &e));
  farmd::Config nb;
  CHECK(!farmd::Config::from_json(j, {}, &nb, &e));
  CHECK(e.find("bucket") != std::string::npos);
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true, checkpoint = { bucket = "x" } } })", &j, &e));
  farmd::Config f;
  CHECK(!farmd::Config::from_json(j, {}, &f, &e));
  CHECK(e.find("endpoint") != std::string::npos);
  CHECK(lua(R"(return { node = "w1", listen = "127.0.0.1:0", mesh = { enabled = true, checkpoint = { kind = "azure", endpoint = "x" } } })", &j, &e));
  CHECK(!farmd::Config::from_json(j, {}, &f, &e));
}

TEST_MAIN()
