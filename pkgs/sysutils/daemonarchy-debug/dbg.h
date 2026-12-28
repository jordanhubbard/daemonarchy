// daemonarchy-debug internals: state, grant, listener, status, diagnostics, bundle. See debug.cc for the commands.
#pragma once
#include <sys/types.h>

#include <cstdio>
#include <string>
#include <vector>

namespace ddbg {

// ---- util.cc
std::string state_dir();                 // /var/db/daemonarchy/remote-debug (0700, root); $DAEMONARCHY_DEBUG_STATE overrides it for tests
std::string status_path();               // /var/run/daemonarchy-debug.status; $DAEMONARCHY_DEBUG_STATUS overrides it
std::string log_dir();                   // /var/log/daemonarchy-debug; $DAEMONARCHY_DEBUG_LOGS overrides it
std::string self_path();                 // /usr/sbin/daemonarchy-debug; $DAEMONARCHY_DEBUG_SELF overrides it
bool is_fp(const std::string &s);        // a fingerprint becomes a file name: only the characters of base64 and "SHA256:" are let through
std::string fp_file(const std::string &fp);
void mkdirs(const std::string &p, mode_t m);
bool exists(const std::string &p);
int64_t mtime(const std::string &p);     // 0 when missing
int64_t file_size(const std::string &p);
std::string slurp(const std::string &p);
bool spit(const std::string &p, const std::string &t, mode_t m = 0600);   // temporary file, fsync, rename
void append_file(const std::string &p, const std::string &t, mode_t m = 0600);
std::string trim(std::string s);
std::vector<std::string> list_dir(const std::string &d);                  // names, no dot files, sorted
int run(const std::vector<std::string> &argv, std::string *out = nullptr, int timeout_s = 0);   // exit status; 127 when it cannot start; 124 on timeout
std::string utc_now();
std::string sanitize_activity(const std::string &raw);   // printable ASCII, one line, 160 characters: nothing a terminal could act on
std::string proc_command(pid_t pid);     // the command line of a process ("" when gone)

// ---- grant.cc: the retained grant and its listener
// grant: a file in the state directory. It exists from the first `listen` until `stop` or `unpair`; a reboot or a suspended listener keeps it,
// with the approved keys and the host key, so access resumes at boot without anyone at the console.
bool has_grant(const std::string &st);
size_t approved_count(const std::string &st);
size_t pending_count(const std::string &st);
std::string ensure_host_key(const std::string &st);                       // creates the key once; the fingerprint never changes after
std::string host_fingerprint(const std::string &key);
pid_t listener_pid(const std::string &st);                                // our sshd (matched by its configuration path), 0 when none
bool listener_answers(int port);                                          // an SSH banner on 127.0.0.1:port
std::vector<std::string> addresses();                                     // non-loopback IPv4 addresses, "a.b.c.d (em0)" is not used: plain addresses
bool have_address();
int configured_port(const std::string &st);                               // 2222 when none is recorded
// Starts the listener. console: an operator is at the console, so unknown keys wait for a y; without it only approved keys get in (boot resume).
// Returns "" or the reason it did not start. A grant that already exists is kept (resumed); a new one is created.
std::string start_listener(const std::string &st, int port, bool console, bool background);
void suspend_listener(const std::string &st);                             // stop sshd; the grant and its approvals stay
void stop_listener(const std::string &st);                                // stop sshd and forget the grant and every approval (the host key stays)
// Derived from what is really running: unpaired, orphaned, stopped, degraded, listening, attached.
std::string phase(const std::string &st);
size_t live_attachments(const std::string &st);                           // markers with a live process and a lease younger than 45 seconds
std::string render_status(const std::string &st, const std::string &ph, int64_t now);   // the public key=value file
void publish_status(const std::string &st);
void decide(const std::string &st, bool approve, const std::string &fp);  // console approval or denial of a pending key
std::vector<std::string> pending_keys(const std::string &st);             // "fingerprint<TAB>type"
int authorize(const std::string &st, const std::string &type, const std::string &key, const std::string &fp, FILE *out = stdout, int wait_ds = 300);   // the sshd AuthorizedKeysCommand: prints the key to out when approved
int resume(const std::string &st);                                        // boot resume: 0 resumed or nothing to do, 1 could not
int reconcile(const std::string &st);                                     // one watchdog pass; publishes the status
int wifi(const std::string &verb);                                        // retention hook: `daemonarchy-net wifi save|restore`
void write_progress(const std::string &st, const std::string &line);
int export_grant(const std::string &st, const std::string &target);       // copy the retained grant under TARGET for the installed system

// ---- observe.cc
std::string snapshot_text();             // one bounded, read-only snapshot of the machine
int cmd_snapshot();
int cmd_observe(const std::string &st);  // snapshot, retained log, then follow the collector
int cmd_collect(const std::string &st);  // the collector: heartbeat samples into the log directory, rotated at 4 MiB
void ensure_collector(const std::string &st);
std::string dmesg_delta(const std::string &before, const std::string &after);   // what is new in the kernel ring

// ---- bundle.cc
struct BundleArgs { std::string log, trace, journal, out; bool to_stdout = false, send = false; };
int cmd_bundle(const std::string &st, const BundleArgs &a);

}  // namespace ddbg
