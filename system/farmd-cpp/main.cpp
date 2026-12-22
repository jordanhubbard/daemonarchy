// SPDX-License-Identifier: BSD-2-Clause
// farmd: serve | token create|shared | version
#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <fstream>
#include <iostream>
#include <sstream>

#include "api.hpp"
#include "config_file.hpp"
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
  Auth auth(cfg.tokens_file, cfg.shared_token_file);
  try { auth.check_files(); } catch (const std::exception& e) { std::cerr << "farmd: " << e.what() << "\n"; return 2; }
  signal(SIGPIPE, SIG_IGN);
  struct sigaction sa;
  sa.sa_handler = on_signal; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  sigaction(SIGTERM, &sa, nullptr); sigaction(SIGINT, &sa, nullptr);
  Farm farm(cfg);
  farm.set_auth_open(auth.open());
  HttpServer srv([&](const Request& rq) { return handle_request(farm, auth, rq); });
  bool any = false;
  if (!cfg.listen.empty()) { if (!srv.listen_tcp(cfg.listen, &err)) { std::cerr << "farmd: " << err << "\n"; return 1; } any = true; }
  HttpServer usrv([&](const Request& rq) { return handle_request(farm, auth, rq); });
  if (!cfg.unix_socket.empty()) { if (!usrv.listen_unix(cfg.unix_socket, &err)) { std::cerr << "farmd: " << err << "\n"; return 1; } any = true; usrv.start(); }
  if (!any) { std::cerr << "farmd: need listen or unix_socket\n"; return 2; }
  if (!cfg.listen.empty()) srv.start();
  farm.start_loop();
  std::cout << "farmd " << kVersion << " serving" << (srv.port() ? " on port " + std::to_string(srv.port()) : "") << std::endl;
  while (!g_stop) usleep(100000);
  srv.stop(); usrv.stop();
  farm.shutdown();
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::cerr << "usage: farmd serve [--config FILE] | token create NAME --tokens-file F [--scopes a,b] [--kinds x,y] | token shared FILE | version\n"; return 2; }
  std::string cmd = argv[1];
  if (cmd == "version") { std::cout << kVersion << "\n"; return 0; }
  if (cmd == "serve") return serve(argc, argv);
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
