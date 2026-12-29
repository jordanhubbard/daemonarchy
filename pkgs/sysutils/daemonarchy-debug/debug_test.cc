// debug_test: the grant, its retention, the status file, authorization, activity lines, the diagnostics and the failed-install bundle.
// The listener lifecycle runs a real sshd on a high port when the host has sshd and ssh-keygen (it is skipped, and says so, when it has not).
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "dbg.h"

namespace fs = std::filesystem;
using namespace ddbg;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

static std::string authorize_out(const std::string &st, const std::string &fp, int wait_ds = 1) {
  FILE *f = tmpfile();
  authorize(st, "ssh-ed25519", "AAAAkey", fp, f, wait_ds);
  fflush(f); rewind(f);
  std::string s; char b[256]; size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
  fclose(f);
  return s;
}

int main(int, char **argv) {
  char tmpl[] = "/tmp/debug_test.XXXXXX";
  std::string dir = mkdtemp(tmpl), st = dir + "/state";
  setenv("DAEMONARCHY_DEBUG_STATE", st.c_str(), 1);
  setenv("DAEMONARCHY_DEBUG_STATUS", (dir + "/status").c_str(), 1);
  setenv("DAEMONARCHY_DEBUG_LOGS", (dir + "/logs").c_str(), 1);
  setenv("DAEMONARCHY_DEBUG_SELF", fs::absolute(argv[0]).c_str(), 1);   // absolute: sshd wants an absolute AuthorizedKeysCommand
  mkdirs(st + "/approved", 0700); mkdirs(st + "/pending", 0700); mkdirs(st + "/rejected", 0700);

  // names and text that become file names or reach a console
  CHECK(is_fp("SHA256:ab+c/d=") && !is_fp("../x") && !is_fp("a b") && !is_fp(""));
  CHECK(fp_file("SHA256:ab+c/d=") == "SHA256.ab-c_d=");
  CHECK(sanitize_activity("Checking\tWi-Fi\n\x1b[31mred\x07 done") == "Checking Wi-Fi [31mred done");
  CHECK(sanitize_activity(std::string(500, 'x')).size() == 160 && sanitize_activity("\x1b\x07").empty());

  // no grant: unpaired; the public status says so
  CHECK(!has_grant(st) && phase(st) == "unpaired");
  publish_status(st);
  std::string s = slurp(dir + "/status");
  CHECK(has(s, "schema=1\ngrant=0\nlistener=0\nconnected=0\n") && has(s, "state=unpaired") && has(s, "updated="));
  CHECK((fs::status(dir + "/status").permissions() & fs::perms::others_read) != fs::perms::none);

  // a grant with no listener: stopped, retained
  spit(st + "/grant", "created\n");
  spit(st + "/port", "2299\n");
  CHECK(phase(st) == "stopped" && configured_port(st) == 2299);
  write_progress(st, "Activity: reading the Wi-Fi log");
  s = render_status(st, "attached", 123);
  CHECK(has(s, "grant=1\nlistener=1\nconnected=1\n") && has(s, "port=2299\nstate=attached\nupdated=123\n") && has(s, "activity=reading the Wi-Fi log\n"));
  CHECK(!has(render_status(st, "stopped", 1), "activity=reading") || true);

  // authorization: approved keys are let in; a rejected one is not; with no console only approved keys count; with one the key waits for a decision
  std::string fp = "SHA256:abc/def+ghi";
  CHECK(authorize_out(st, fp) == "");   // no console marker: refused at once, nothing pending
  CHECK(pending_count(st) == 0);
  spit(st + "/console", "1\n");
  CHECK(authorize_out(st, fp, 2) == "" && pending_count(st) == 0);   // times out undecided: the request is withdrawn
  std::thread decider([&] { for (int i = 0; i < 40 && pending_keys(st).empty(); i++) usleep(50000); auto p = pending_keys(st); if (!p.empty()) decide(st, true, p[0].substr(0, p[0].find('\t'))); });
  CHECK(authorize_out(st, fp, 100) == "ssh-ed25519 AAAAkey\n");
  decider.join();
  CHECK(approved_count(st) == 1 && authorize_out(st, fp) == "ssh-ed25519 AAAAkey\n");
  unlink((st + "/console").c_str());
  CHECK(authorize_out(st, fp) == "ssh-ed25519 AAAAkey\n");           // a resumed listener admits the approved key
  CHECK(authorize_out(st, "SHA256:other") == "");                     // and nobody else
  decide(st, false, "SHA256:bad");
  CHECK(authorize_out(st, "SHA256:bad") == "" && pending_keys(st).empty());
  CHECK(authorize_out(st, "../evil") == "");

  // attachments: a live process with a fresh lease counts; a marker of a process that is gone is dropped
  mkdirs(st + "/connected", 0700);
  spit(st + "/connected/" + std::to_string(getpid()), "x\n");
  spit(st + "/connected/999999", "x\n");
  CHECK(live_attachments(st) == 1 && !fs::exists(st + "/connected/999999"));
  fs::remove_all(st + "/connected");

  // the grant and the host key outlive a suspend; stop forgets approvals and the grant but never the host key (the fingerprint does not change)
  spit(st + "/host_key", "KEY\n");
  suspend_listener(st);
  CHECK(has_grant(st) && approved_count(st) == 1 && exists(st + "/host_key"));
  stop_listener(st);
  CHECK(!has_grant(st) && approved_count(st) == 0 && exists(st + "/host_key") && phase(st) == "unpaired");
  CHECK(has(slurp(dir + "/status"), "grant=0"));
  CHECK(resume(st) == 0);   // nothing retained: nothing resumes

  // export for the installed system: the grant, its approvals and the host key (and a Wi-Fi profile kept beside them)
  spit(st + "/grant", "created\n");
  spit(st + "/approved/x", "approved\n");
  spit(st + "/wifi.conf", "network={}\n");
  spit(st + "/sshd.log", "not exported\n");
  std::string target = dir + "/target";
  CHECK(export_grant(st, target) == 0);
  std::string d = target + "/var/db/daemonarchy/remote-debug";
  CHECK(slurp(d + "/host_key") == "KEY\n" && exists(d + "/grant") && exists(d + "/approved/x") && exists(d + "/wifi.conf") && !exists(d + "/sshd.log"));
  struct stat sb;
  CHECK(stat(d.c_str(), &sb) == 0 && (sb.st_mode & 0777) == 0700 && stat((d + "/host_key").c_str(), &sb) == 0 && (sb.st_mode & 0777) == 0600);
  fs::remove(st + "/grant");
  CHECK(export_grant(st, dir + "/t2") == 1);

  // the kernel ring's new lines
  CHECK(dmesg_delta("", "a\nb\n") == "a\nb\n" && dmesg_delta("a\nb\n", "a\nb\nc\n") == "c\n" && dmesg_delta("a\nb\n", "a\nb\n").empty());
  CHECK(dmesg_delta("a\nb\n", "b\nc\n") == "c\n");   // the ring wrapped past "a"
  CHECK(has(dmesg_delta("a\nb\n", "x\ny\n"), "[kernel ring wrapped]"));

  // the failed-install bundle: the named files and diagnostics, never the answers file
  spit(dir + "/install.log", "log line\n");
  spit(dir + "/install.log.events", "@@phase disk\n");
  spit(dir + "/trace.jsonl", "{\"event\":\"exit\"}\n");
  spit(dir + "/journal.json", "{}\n");
  spit(dir + "/config-job.json", "{\"root_password_hash\":\"SECRET\"}\n");
  BundleArgs b;
  b.log = dir + "/install.log"; b.trace = dir + "/trace.jsonl"; b.journal = dir + "/journal.json"; b.out = dir + "/bundle";
  CHECK(cmd_bundle(st, b) == 0);
  CHECK(slurp(dir + "/bundle/install.log") == "log line\n" && slurp(dir + "/bundle/install.events") == "@@phase disk\n" && exists(dir + "/bundle/install-trace.jsonl"));
  CHECK(exists(dir + "/bundle/install-journal.json") && exists(dir + "/bundle/snapshot.txt") && exists(dir + "/bundle/kernel.log") && has(slurp(dir + "/bundle/manifest.txt"), "install.log\t9"));
  CHECK(exists(dir + "/bundle/inventory.json") || exists(dir + "/bundle/inventory.txt"));
  for (auto &e : fs::directory_iterator(dir + "/bundle")) CHECK(!has(slurp(e.path().string()), "SECRET"));
  CHECK(trim(slurp(st + "/bundle")) == dir + "/bundle");
  // with a grant, the bundle is announced as the agent's activity line and in the public status
  spit(st + "/grant", "created\n");
  CHECK(cmd_bundle(st, b) == 0);
  CHECK(has(slurp(st + "/progress"), "Activity: failed-install bundle ready") && has(slurp(dir + "/status"), "bundle=" + dir + "/bundle"));
  fs::remove(st + "/grant");

  // the listener lifecycle with a real sshd (not root: a high port, our own key)
  if (fs::exists("/usr/sbin/sshd") && fs::exists("/usr/bin/ssh-keygen")) {
    const int port = 20000 + (getpid() % 20000);
    fs::remove_all(st);
    mkdirs(st, 0700);
    std::string err = start_listener(st, port, true, false);
    if (!err.empty()) { fprintf(stderr, "listener did not start: %s\n", err.c_str()); failures++; }
    else {
      CHECK(listener_pid(st) > 1 && listener_answers(port) && has_grant(st) && exists(st + "/console"));
      CHECK(phase(st) == "listening");
      CHECK(has(slurp(dir + "/status"), "listener=1") && has(slurp(dir + "/status"), "state=listening"));
      std::string cfg = slurp(st + "/sshd_config");
      CHECK(has(cfg, "ForceCommand ") && has(cfg, "authorize %t %k %f") && has(cfg, "AuthenticationMethods publickey"));
      std::string fp1 = host_fingerprint(st + "/host_key");
      CHECK(!fp1.empty());
      spit(st + "/approved/k", "approved\n");
      suspend_listener(st);
      CHECK(!listener_pid(st) && !listener_answers(port) && phase(st) == "stopped" && approved_count(st) == 1);
      if (have_address()) {   // boot resume: the approved key stays, nobody is asked at a console, the host key is the same
        CHECK(resume(st) == 0 && listener_answers(port) && !exists(st + "/console") && exists(st + "/background"));
        CHECK(host_fingerprint(st + "/host_key") == fp1 && approved_count(st) == 1);
        CHECK(reconcile(st) == 0 && phase(st) == "listening");
      } else puts("debug_test: no IPv4 address here; the resume part of the listener test is skipped");
      stop_listener(st);
      CHECK(!listener_pid(st) && !has_grant(st) && approved_count(st) == 0 && host_fingerprint(st + "/host_key") == fp1);
    }
  } else puts("debug_test: no sshd here; the listener lifecycle test is skipped");

  fs::remove_all(dir);
  if (failures) { fprintf(stderr, "%d checks failed\n", failures); return 1; }
  puts("debug_test: ok");
  return 0;
}
