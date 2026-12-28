// SPDX-License-Identifier: BSD-2-Clause
// mDNS: the wire format, an announcer answering a browser over loopback (unicast mode, so it needs no multicast routing),
// a real multicast exchange on a private group (skipped, loudly, if this host cannot multicast), and farmd + farmctl end to end.
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <cstring>

#include "http.hpp"
#include "mdns.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kFarmd = "system/farmd-cpp/farmd";
const char* kCtl = "system/farmd-cpp/farmctl";

int free_udp_port() {
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
  socklen_t l = sizeof a;
  getsockname(fd, reinterpret_cast<struct sockaddr*>(&a), &l);
  int p = ntohs(a.sin_port);
  close(fd);
  return p;
}

MdnsService sample() {
  MdnsService s;
  s.instance = "node-a"; s.host = "node-a.local"; s.port = 7391;
  s.addresses = {"192.0.2.10", "192.0.2.11"};
  s.txt = {{"api", "v1"}, {"version", "1.7.2"}, {"tls", "0"}};
  return s;
}

std::string run(const std::string& cmd, int* code) {
  FILE* p = popen((cmd + " 2>/dev/null").c_str(), "r");
  std::string out;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
  int st = pclose(p);
  *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  return out;
}
}  // namespace

TEST(response_round_trips_through_the_parser) {
  MdnsMessage m;
  CHECK(mdns_parse(mdns_build_response(sample()), &m));
  CHECK(m.response);
  CHECK_EQ(m.found.size(), size_t(1));
  CHECK_EQ(m.found[0].instance, std::string("node-a"));
  CHECK_EQ(m.found[0].host, std::string("node-a.local"));
  CHECK_EQ(m.found[0].port, 7391);
  CHECK_EQ(m.found[0].address, std::string("192.0.2.10"));
  CHECK_EQ(m.found[0].txt.at("version"), std::string("1.7.2"));
  CHECK_EQ(m.found[0].txt.at("api"), std::string("v1"));
  // a goodbye carries ttl 0 but still parses
  CHECK(mdns_parse(mdns_build_response(sample(), true), &m));
}

TEST(query_names_the_service) {
  MdnsMessage m;
  CHECK(mdns_parse(mdns_build_query(kMdnsService, true), &m));
  CHECK(!m.response);
  CHECK_EQ(m.questions.size(), size_t(1));
  CHECK_EQ(m.questions[0].first, std::string(kMdnsService));
  CHECK_EQ(m.questions[0].second, 12);
}

TEST(parser_follows_compression_and_survives_garbage) {
  // a response whose PTR target and SRV owner use a pointer to the question-less owner name at offset 12
  std::string good = mdns_build_response(sample());
  MdnsMessage m;
  // truncations at every length must fail cleanly, never crash
  for (size_t n = 0; n + 1 < good.size(); ++n) mdns_parse(good.substr(0, n), &m);
  // compression: the answer's owner and the PTR target ("x" + a pointer) both point at the question's name
  std::string c(12, '\0');
  c[5] = 1; c[7] = 1;                                           // one question, one answer
  std::string qname;
  for (const char* l : {"_farmd", "_tcp", "local"}) { qname.push_back(static_cast<char>(strlen(l))); qname += l; }
  qname.push_back(0);
  c += qname + std::string("\0\x0C\0\x01", 4);                // PTR IN
  c += std::string("\xC0\x0C", 2) + std::string("\0\x0C\0\x01\0\0\0\x78", 8) + std::string("\0\x04", 2) + std::string("\x01x\xC0\x0C", 4);
  CHECK(mdns_parse(c, &m));
  CHECK_EQ(m.found.size(), size_t(1));
  if (m.found.size() == 1) CHECK_EQ(m.found[0].instance, std::string("x"));
  // a pointer loop
  std::string loop(12, '\0');
  loop[5] = 1;                     // one question
  loop += std::string("\xC0\x0C", 2) + std::string("\0\x0C\0\x01", 4);
  CHECK(!mdns_parse(loop, &m));
  // random bytes
  unsigned x = 12345;
  for (int i = 0; i < 200; ++i) {
    std::string junk;
    for (int j = 0; j < 80; ++j) { x = x * 1103515245u + 12345u; junk.push_back(static_cast<char>(x >> 16)); }
    mdns_parse(junk, &m);
  }
  CHECK(true);
}

TEST(announcer_answers_a_browser_over_loopback) {
  MdnsOptions o;
  o.group = "127.0.0.1"; o.port = free_udp_port();   // not a multicast group: a plain unicast exchange
  MdnsAnnouncer a;
  std::string err;
  CHECK(a.start(o, sample(), &err));
  std::vector<MdnsFound> f = mdns_browse(o, 1.5, &err);
  CHECK_EQ(f.size(), size_t(1));
  if (f.size() == 1) {
    CHECK_EQ(f[0].instance, std::string("node-a"));
    CHECK_EQ(f[0].port, 7391);
    CHECK_EQ(f[0].address, std::string("192.0.2.10"));
  }
  a.stop();
  CHECK_EQ(mdns_browse(o, 0.5, &err).size(), size_t(0));   // nobody answers any more
}

TEST(local_address_toward_picks_the_routing_interface) {
  CHECK_EQ(local_address_toward("127.0.0.1"), std::string("127.0.0.1"));
  CHECK(local_address_toward("no-such-host.invalid").empty());
}

TEST(multicast_on_a_private_group) {
  std::vector<std::string> ips = mdns_local_addresses();
  if (ips.empty()) { std::cerr << "SKIP multicast: no up, non-loopback IPv4 interface\n"; return; }
  MdnsOptions o;
  o.group = "239.255.77.78"; o.port = free_udp_port();
  MdnsService s = sample();
  s.addresses = ips;
  MdnsAnnouncer a;
  std::string err;
  if (!a.start(o, s, &err)) { std::cerr << "SKIP multicast: " << err << "\n"; return; }
  std::vector<MdnsFound> f = mdns_browse(o, 2.0, &err);
  if (f.empty()) { std::cerr << "SKIP multicast: nothing came back over " << o.group << " (this host does not loop multicast to itself)\n"; return; }
  CHECK_EQ(f[0].instance, std::string("node-a"));
  CHECK_EQ(f[0].address, ips[0]);
}

TEST(farmd_announces_and_farmctl_discovers_it) {
  TmpDir td;
  int mport = free_udp_port();
  Json j = Json::object();
  j["node"] = "found-me"; j["listen"] = "127.0.0.1:0"; j["state_dir"] = td.path + "/s"; j["kinds"] = kinds_json();
  j["start_settle"] = 0; j["tick"] = 0.1; j["shutdown_tasks"] = "stop"; j["metrics"] = J(R"(["disk"])");
  j["mdns"] = Json(Json::Obj{{"announce", Json(true)}, {"group", Json("127.0.0.1")}, {"port", Json(mport)}, {"addresses", J(R"(["127.0.0.1"])")}});
  std::string cfg = td.path + "/c.json";
  std::ofstream(cfg) << j.dump();
  int fds[2];
  CHECK_EQ(pipe(fds), 0);
  pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], 1);
    execl(kFarmd, kFarmd, "serve", "--config", cfg.c_str(), nullptr);
    _exit(127);
  }
  close(fds[1]);
  std::string line;
  char ch;
  while (read(fds[0], &ch, 1) == 1 && ch != '\n') line += ch;      // "farmd V serving on port N"
  CHECK(line.find("serving on port") != std::string::npos);
  int port = atoi(line.c_str() + line.rfind(' '));
  std::string group = " --mdns-group 127.0.0.1 --mdns-port " + std::to_string(mport);
  int code = -1;
  std::string out = run(std::string(kCtl) + " fleet discover --seconds 1.5 --json" + group, &code);
  CHECK_EQ(code, 0);
  Json reg = J(out);
  CHECK_EQ(reg.get("workers").arr().size(), size_t(1));
  CHECK_EQ(reg.get("workers").arr()[0].get("name").str(), std::string("found-me"));
  CHECK_EQ(reg.get("workers").arr()[0].get("endpoint").str(), "http://127.0.0.1:" + std::to_string(port));
  // the discovered node is usable: fleet status --discover reaches it
  out = run(std::string(kCtl) + " fleet status --discover --seconds 1.5 --json" + group, &code);
  CHECK_EQ(code, 0);
  Json snap = J(out);
  CHECK_EQ(snap.get("workers").arr().size(), size_t(1));
  CHECK(snap.get("workers").arr()[0].get("reachable").as_bool());
  // capabilities say so
  Response r; std::string e;
  CHECK(http_request("http://127.0.0.1:" + std::to_string(port), "GET", "/v1/capabilities", {}, "", &r, &e, 5));
  CHECK(r.body.find("\"mdns\"") != std::string::npos);
  kill(pid, SIGTERM);
  int st;
  waitpid(pid, &st, 0);
  close(fds[0]);
  // nothing answers after the node is gone
  run(std::string(kCtl) + " fleet discover --seconds 0.5" + group, &code);
  CHECK_EQ(code, 4);
}

TEST(mdns_announce_needs_a_reachable_listen_address) {
  TmpDir td;
  Json j = Json::object();
  j["listen"] = "127.0.0.1:0"; j["state_dir"] = td.path + "/s"; j["kinds"] = kinds_json();
  j["mdns"] = Json(Json::Obj{{"announce", Json(true)}});
  std::string cfg = td.path + "/c.json";
  std::ofstream(cfg) << j.dump();
  int code = -1;
  run(std::string(kFarmd) + " serve --config " + cfg, &code);
  CHECK_EQ(code, 2);
}

TEST_MAIN()
