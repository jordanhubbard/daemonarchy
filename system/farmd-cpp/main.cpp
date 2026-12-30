// SPDX-License-Identifier: BSD-2-Clause
// farmd: serve | token create|shared | version
#include <memory>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

#include "api.hpp"
#include "config_file.hpp"
#include "http.hpp"
#include "mdns.hpp"
#include "mesh.hpp"
#include "supervisor.hpp"
#include "tls.hpp"
#include "update.hpp"
#include "version.hpp"

using namespace farmd;

static std::atomic<bool> g_stop{false};
static void on_signal(int) { g_stop = true; }

static std::string join_args(int argc, char** argv, int from) { std::string s; for (int i = from; i < argc; ++i) s += std::string(i > from ? " " : "") + argv[i]; return s; }

static int serve(int argc, char** argv) {
  std::string cfgpath;
  for (int i = 2; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--config" && i + 1 < argc) cfgpath = argv[++i];
    else { std::cerr << "usage: farmd serve [--config FILE]\n"; return 2; }
  }
  Json j = Json::object();
  if (!cfgpath.empty()) {
    std::string lerr;
    if (!load_config_file(cfgpath, &j, &lerr)) { std::cerr << "farmd: cannot read config " << cfgpath << ": " << lerr << "\n"; return 2; }
  }
  Config cfg;
  std::string err;
  if (!Config::from_json(j, Config::environment(), &cfg, &err)) { std::cerr << "farmd: config: " << err << "\n"; return 2; }
  if (cfg.enforce_auth && cfg.tokens_file.empty() && cfg.shared_token_file.empty()) { std::cerr << "farmd: enforce_auth is set but neither tokens_file nor shared_token_file is\n"; return 2; }
  if (cfg.require_tls && cfg.tls_cert.empty()) { std::cerr << "farmd: require_tls is set but tls.cert is not\n"; return 2; }
  if (cfg.tls_cert.empty() != cfg.tls_key.empty()) { std::cerr << "farmd: tls.cert and tls.key go together\n"; return 2; }
  if (!cfg.tls_client_ca.empty() && cfg.tls_cert.empty()) { std::cerr << "farmd: tls.client_ca needs tls.cert and tls.key\n"; return 2; }
  std::unique_ptr<TlsServer> tls;
  const bool tls_on = !cfg.tls_cert.empty();
  if (!cfg.tls_cert.empty()) {
    if (cfg.listen.empty()) { std::cerr << "farmd: tls applies to the TCP listener, but listen is empty\n"; return 2; }
    tls = tls_server({cfg.tls_cert, cfg.tls_key, cfg.tls_client_ca}, &err);
    if (!tls) { std::cerr << "farmd: " << err << "\n"; return 2; }
  }
  Auth auth(cfg.tokens_file, cfg.shared_token_file);
  try { auth.check_files(); } catch (const std::exception& e) { std::cerr << "farmd: " << e.what() << "\n"; return 2; }
  signal(SIGPIPE, SIG_IGN);
  struct sigaction sa;
  sa.sa_handler = on_signal; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  sigaction(SIGTERM, &sa, nullptr); sigaction(SIGINT, &sa, nullptr);
  std::unique_ptr<Farm> farm_p;
  try { farm_p.reset(new Farm(cfg)); } catch (const std::exception& e) { std::cerr << "farmd: " << e.what() << "\n"; return 2; }
  Farm& farm = *farm_p;
  farm.set_auth_open(auth.open());
  farm.set_tls(tls != nullptr, tls != nullptr && !cfg.tls_client_ca.empty());
  // The running release: the installed update, a VERSION beside the executable, or the version built in.
  std::string running = running_version(cfg.update.install_root);
  farm.set_version(running);
  Updater updater(cfg.update, &farm, running);
  farm.set_updater(&updater);
  HttpServer srv([&](const Request& rq) { return handle_request(farm, auth, rq); }, 70u << 20);
  bool any = false;
  if (tls) srv.set_tls(std::move(tls));
  if (!cfg.listen.empty()) { if (!srv.listen_tcp(cfg.listen, &err)) { std::cerr << "farmd: " << err << "\n"; return 1; } any = true; }
  HttpServer usrv([&](const Request& rq) { return handle_request(farm, auth, rq); }, 70u << 20);
  if (!cfg.unix_socket.empty()) { if (!usrv.listen_unix(cfg.unix_socket, &err, cfg.unix_socket_mode, cfg.unix_socket_group)) { std::cerr << "farmd: " << err << "\n"; return 1; } any = true; usrv.start(); }
  if (!any) { std::cerr << "farmd: need listen or unix_socket\n"; return 2; }
  std::unique_ptr<Mesh> mesh;
  if (cfg.mesh.enabled) {
    MeshOptions mo;
    mo.self = cfg.node; mo.endpoint = cfg.mesh.endpoint.empty() ? "http://" + cfg.listen : cfg.mesh.endpoint;
    if (cfg.mesh.endpoint.empty()) {
      // listening on every interface: advertise the address that routes to the peers (a seed), not a NAT or bridge address
      size_t colon = cfg.listen.rfind(':');
      std::string host = cfg.listen.substr(0, colon);
      if (colon != std::string::npos && (host.empty() || host == "0.0.0.0")) {
        for (const auto& seed : cfg.mesh.seeds) {
          size_t b = seed.find("//");
          std::string rest = seed.substr(b == std::string::npos ? 0 : b + 2);
          std::string ip = local_address_toward(rest.substr(0, rest.find_first_of(":/")));
          if (ip.empty() || ip.rfind("127.", 0) == 0) continue;
          mo.endpoint = "http://" + ip + cfg.listen.substr(colon);
          break;
        }
      }
    }
    mo.token_file = cfg.mesh.token_file; mo.state_dir = cfg.state_dir; mo.checkpoint_dir = cfg.mesh.checkpoint_dir; mo.src_dir = cfg.mesh.src_dir; mo.seeds = cfg.mesh.seeds; mo.mdns = cfg.mesh.mdns; mo.mdns_interval = cfg.mesh.mdns_interval; mo.mdns_opt.group = cfg.mdns.group; mo.mdns_opt.port = cfg.mdns.port;
    mo.interval = cfg.mesh.interval; mo.suspect_after = cfg.mesh.suspect_after; mo.dead_after = cfg.mesh.dead_after; mo.replicas = cfg.mesh.replicas; mo.forget_after = cfg.mesh.forget_after; mo.dead_probe = cfg.mesh.dead_probe; mo.probe_timeout = cfg.mesh.probe_timeout;
    if (cfg.mesh.checkpoint.enabled) {
      const auto& k = cfg.mesh.checkpoint;
      S3Options so;
      so.endpoint = k.endpoint; so.bucket = k.bucket; so.prefix = k.prefix; so.region = k.region;
      std::string cerr;
      if (!s3_load_credentials(k.access_key_file, k.secret_key_file, &so, &cerr)) { std::cerr << "farmd: " << cerr << "\n"; return 2; }
      mo.sink = std::make_shared<S3Sink>(so);
    }
    mesh.reset(new Mesh(mo));
    farm.set_mesh(mesh.get());
  }
  if (!cfg.listen.empty()) srv.start();
  MdnsAnnouncer mdns;
  if (cfg.mdns.announce) {
    if (cfg.listen.empty()) { std::cerr << "farmd: mdns.announce needs a TCP listen address\n"; return 2; }
    std::string host = cfg.listen.substr(0, cfg.listen.rfind(':'));
    bool loopback = host.rfind("127.", 0) == 0 || host == "localhost" || host == "[::1]" || host == "::1";
    MdnsService svc;
    auto label = [](std::string s) { for (auto& ch : s) if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') ch = '-'; return s.substr(0, 63); };
    svc.instance = label(cfg.mdns.name.empty() ? cfg.node : cfg.mdns.name);
    svc.host = svc.instance + ".local";
    svc.port = srv.port();
    svc.addresses = cfg.mdns.addresses;
    if (svc.addresses.empty()) {
      if (loopback) { std::cerr << "farmd: mdns.announce needs a listen address other hosts can reach (listen is " << cfg.listen << ")\n"; return 2; }
      struct in_addr a;
      if (host != "0.0.0.0" && host != "" && inet_pton(AF_INET, host.c_str(), &a) == 1) svc.addresses.push_back(host);
      else svc.addresses = mdns_local_addresses();
    }
    if (svc.addresses.empty()) { std::cerr << "farmd: mdns.announce found no IPv4 address to advertise\n"; return 2; }
    svc.txt = {{"api", "v1"}, {"version", running}, {"node", cfg.node}, {"tls", tls_on ? "1" : "0"}};
    MdnsOptions mo; mo.group = cfg.mdns.group; mo.port = cfg.mdns.port;
    if (!mdns.start(mo, svc, &err)) { std::cerr << "farmd: " << err << "\n"; return 1; }
    farm.set_mdns(true);
  }
  farm.start_loop();
  if (mesh) mesh->start();
  std::cout << "farmd " << running << " serving" << (srv.port() ? " on port " + std::to_string(srv.port()) : "") << std::endl;
  int ticks = 0;
  while (!g_stop && !updater.restart_requested()) {
    usleep(100000);
    if (++ticks % 10 == 0) updater.tick();
  }
  bool restart = updater.restart_requested();
  // however the shutdown goes, it ends: a thread that never returns (a wedged disk, a store that does not answer) must not leave a farmd that serves
  // nothing and holds its port. The tasks it kept (shutdown_tasks "keep") are re-adopted by the next one.
  if (cfg.shutdown_deadline > 0) arm_deadline(cfg.shutdown_deadline, [] { fprintf(stderr, "farmd: shutdown did not finish in time; exiting\n"); _exit(1); });
  if (mesh) mesh->stop();
  mdns.stop();
  farm.bus().shutdown();   // ends the open event streams so the servers can stop
  srv.stop(); usrv.stop();
  farm.shutdown();
  if (restart) { std::cout << "farmd: restarting into the installed update" << std::endl; return kRestartStatus; }
  return 0;
}

// farmd selftest: exercise the core in a scratch state directory. Run by the updater on a candidate before it is switched in.
static int selftest(int argc, char** argv) {
  std::string dir;
  for (int i = 2; i + 1 < argc; ++i) if (std::string(argv[i]) == "--state-dir") dir = argv[i + 1];
  if (dir.empty()) { std::cerr << "usage: farmd selftest --state-dir DIR\n"; return 2; }
  Json j = Json::object();
  j["state_dir"] = dir; j["listen"] = ""; j["start_settle"] = 0; j["tick"] = 0.05; j["node"] = "selftest"; j["shutdown_tasks"] = "stop";
  j["metrics"] = Json(Json::Arr{Json("disk")}); j["thresholds"] = Json(Json::Obj{{"run", Json(1.0)}, {"reject", Json(1.0)}});
  j["kinds"] = Json(Json::Obj{{"echo", Json(Json::Obj{{"argv", Json(Json::Arr{Json("/bin/echo")})}})}});
  Config cfg;
  std::string err;
  if (!Config::from_json(j, {}, &cfg, &err)) { std::cerr << "selftest: config: " << err << "\n"; return 1; }
  try {
    Farm farm(cfg);
    farm.start_loop();
    Client admin;
    Json spec = Json::object();
    spec["kind"] = "echo"; spec["args"] = Json(Json::Arr{Json("selftest-ok")});
    std::string id = farm.submit(admin, spec).get("id").str();
    for (int i = 0; i < 300; ++i) {
      std::string st = farm.get(admin, id).get("state").str();
      if (st == "succeeded") { farm.shutdown(); std::cout << "selftest ok " << kVersion << "\n"; return 0; }
      if (st == "failed" || st == "cancelled") break;
      usleep(50000);
    }
    farm.shutdown();
  } catch (const std::exception& e) { std::cerr << "selftest: " << e.what() << "\n"; }
  return 1;
}

// farmd bundle OUT --version V --farmd BIN [--farmctl BIN]: write an update bundle (no key involved; signing is a separate step).
static int bundle(int argc, char** argv) {
  std::string out, ver, fd, fc;
  if (argc > 2) out = argv[2];
  for (int i = 3; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--version") ver = argv[i + 1]; else if (a == "--farmd") fd = argv[i + 1]; else if (a == "--farmctl") fc = argv[i + 1];
  }
  if (out.empty() || ver.empty() || fd.empty()) { std::cerr << "usage: farmd bundle OUT --version V --farmd BIN [--farmctl BIN]\n"; return 2; }
  auto slurp_file = [](const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
  try {
    std::vector<BundleFile> files = {{"VERSION", ver + "\n", false}, {"farmd", slurp_file(fd), true}};
    if (!fc.empty()) files.push_back({"farmctl", slurp_file(fc), true});
    write_bundle(out, files);
  } catch (const std::exception& e) { std::cerr << "farmd: " << e.what() << "\n"; return 1; }
  return 0;
}

// farmd bundle-check BUNDLE [--version V] [--allowed-signers F --sig F] [--identity I] [--pins F]: run the updater's own checks on a
// bundle without installing it: signature or pinned digest (when given), hardened extraction, VERSION, and the new farmd's selftest.
static int bundle_check(int argc, char** argv) {
  std::string path, ver, sig;
  UpdateConfig uc;
  if (argc > 2) path = argv[2];
  for (int i = 3; i + 1 < argc; i += 2) {
    std::string a = argv[i], v = argv[i + 1];
    if (a == "--version") ver = v; else if (a == "--sig") sig = v; else if (a == "--allowed-signers") uc.allowed_signers = v;
    else if (a == "--identity") uc.identity = v; else if (a == "--pins") uc.pinned_digests = v;
    else { std::cerr << "bundle-check: unknown option " << a << "\n"; return 2; }
  }
  if (path.empty()) { std::cerr << "usage: farmd bundle-check BUNDLE [--version V] [--allowed-signers F --sig F] [--identity I] [--pins F]\n"; return 2; }
  std::string dir = std::string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/farmd-bundle-check." + std::to_string(getpid());
  try {
    mkdir(dir.c_str(), 0700);
    extract_tar(path, dir);
    std::ifstream vf(dir + "/VERSION");
    std::string have;
    if (!vf || !std::getline(vf, have) || have.empty()) throw UpdateError("bundle has no VERSION");
    parse_version(have);
    if (ver.empty()) ver = have;
    if (have != ver) throw UpdateError("bundle VERSION " + have + " is not " + ver);
    std::string how = verify_bundle(path, ver, sig, uc);
    if (access((dir + "/farmd").c_str(), X_OK) != 0) throw UpdateError("bundle has no executable farmd");
    selftest_tree(dir);
    std::cout << "bundle ok: version " << ver << ", " << how << ", farmd selftest passed" << (access((dir + "/farmctl").c_str(), X_OK) == 0 ? ", farmctl present" : "") << "\n";
  } catch (const std::exception& e) {
    std::cerr << "bundle-check: " << e.what() << "\n";
    std::string c = "rm -rf '" + dir + "' '" + dir + ".selftest'";
    if (system(c.c_str())) {}
    return 1;
  }
  std::string c = "rm -rf '" + dir + "' '" + dir + ".selftest'";
  if (system(c.c_str())) {}
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::cerr << "usage: farmd serve [--config FILE] | supervise --config FILE -- COMMAND... | token create NAME --tokens-file F [--scopes a,b] [--kinds x,y] | token shared FILE | version\n"; return 2; }
  std::string cmd = argv[1];
  if (cmd == "version") { std::cout << running_version("") << "\n"; return 0; }
  if (cmd == "serve") return serve(argc, argv);
  if (cmd == "supervise") return supervise_main(argc, argv);
  if (cmd == "selftest") return selftest(argc, argv);
  if (cmd == "bundle") return bundle(argc, argv);
  if (cmd == "bundle-check") return bundle_check(argc, argv);
  if (cmd == "config" && argc > 3 && std::string(argv[2]) == "check") {
    // Load a JSON or Lua config, validate it, and print the normalized JSON (the way to convert a Lua config to JSON).
    Json j;
    std::string e;
    if (!load_config_file(argv[3], &j, &e)) { std::cerr << "farmd: " << e << "\n"; return 2; }
    Config c;
    if (!Config::from_json(j, {}, &c, &e)) { std::cerr << "farmd: config: " << e << "\n"; return 2; }
    std::cout << j.dump() << "\n";
    return 0;
  }
  if (cmd == "token") {
    try {
      std::string action = argc > 2 ? argv[2] : "";
      if (action == "shared" && argc > 3) { std::cout << Auth::create_shared_token(argv[3]) << "\n"; return 0; }
      if (action == "create" && argc > 3) {
        std::string file, scopes = "read,submit", kinds = "*";
        for (int i = 4; i < argc; ++i) {
          std::string a = argv[i];
          if (a == "--tokens-file" && i + 1 < argc) file = argv[++i];
          else if (a == "--scopes" && i + 1 < argc) scopes = argv[++i];
          else if (a == "--kinds" && i + 1 < argc) kinds = argv[++i];
        }
        auto split = [](const std::string& s) { std::vector<std::string> v; std::stringstream ss(s); std::string p; while (std::getline(ss, p, ',')) v.push_back(p); return v; };
        std::cout << Auth::create_token(file, argv[3], split(scopes), split(kinds)) << "\n";
        return 0;
      }
    } catch (const std::exception& e) { std::cerr << "farmd: " << e.what() << "\n"; return 1; }
  }
  (void)join_args;
  std::cerr << "farmd: unknown command\n";
  return 2;
}
