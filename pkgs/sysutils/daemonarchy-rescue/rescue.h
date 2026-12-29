// daemonarchy-rescue: the recovery console of the installed system (the 1.6.x `daemonarchy-rescue` and `rescue-setup`, rewritten in C++17).
//
// This library is the part that decides and changes things, with every path under an Env root so that tests run in a scratch tree: which boot
// entries (generations) exist and which is the default, which boot environments bectl lists, whether the login is usable, who may be reset, and
// the setup the installer runs on the target (the getty entry that starts the recovery console, the account list). main.cc is the menu.
#pragma once
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace rescue {

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

struct Env {
  std::string root = "/";   // prefix of every path (tests, and the installer's target)
  std::string path(const std::string &rel) const;
};

// ---- small helpers (also used by the menu)
bool exists(const std::string &p);
bool executable(const std::string &p);
std::string slurp(const std::string &p);                                  // "" when unreadable
void write_atomic(const std::string &p, const std::string &text, unsigned mode = 0644);   // throws Error
void make_dirs(const std::string &p, unsigned mode = 0755);
std::string trim(const std::string &s);
// Runs argv (no shell), feeds `input` to its stdin, captures stdout (stderr goes to the console); returns the exit status, -1 when it did not run.
int run(const std::vector<std::string> &argv, const std::string &input = "", std::string *out = nullptr);

// ---- generations: the boot entries on the ESP (daemonarchy-boot-entry/1, written by the installer, read by the BOOT-001 loader)
constexpr const char *ESP_REL = "boot/efi", *ENTRY_DIR = "EFI/daemonarchy/entries", *DEFAULT_FILE = "EFI/daemonarchy/default";
struct Generation {
  std::string file, title, profile, root, set, kernel;   // file: the entry's file name on the ESP
  int number = 0;
  bool interim = false, is_default = false, usable = false;
  std::string problem;   // why it is not usable (unreadable, no kernel on the ESP)
};
std::vector<Generation> list_generations(const Env &e);   // newest generation first; throws Error when there is no ESP entry directory
void select_generation(const Env &e, const std::string &file);   // makes `file` the default entry; throws Error unless it is a usable entry

// ---- boot environments (bectl list -H: name, active flags, mountpoint, space, created, tab separated)
struct BootEnv {
  std::string name, flags, mountpoint, space, created;
  bool running() const { return flags.find('N') != std::string::npos; }
  bool next_boot() const { return flags.find('R') != std::string::npos; }
};
std::vector<BootEnv> parse_boot_envs(const std::string &bectl_list_h);
// The loader.conf.local the installer writes names the dataset to mount as root; a copy of a boot environment still names the original.
std::string rewrite_mountfrom(const std::string &loader_conf_local, const std::string &dataset);
std::string pool_root_of(const std::string &mountfrom);   // "zfs:zroot/ROOT/default" -> "zroot/ROOT"; "" when it is not a ZFS root

// ---- the login and the accounts
// Why the login cannot be used (empty: it can): the program, its PAM service, the shell and the account databases.
std::vector<std::string> login_problems(const Env &e);
bool forced(const Env &e);                     // /var/db/daemonarchy/rescue/force exists: show the menu even when the login works
void set_forced(const Env &e, bool on);
struct Passwd { std::string name, hash; int uid = 0, gid = 0; };
std::vector<Passwd> parse_master_passwd(const std::string &text);
using CryptFn = std::function<std::string(const std::string &plain, const std::string &hash)>;
enum class Auth { Ok, Wrong, Locked };
// root's own password, checked without the login. An empty hash is Ok (an account with no password); "*" or "!"-led hashes are Locked.
Auth check_root_password(const Env &e, const std::string &plain, const CryptFn &crypt_fn);
// The accounts whose password the menu may reset: root, and those the installer recorded (setup) that still exist.
std::vector<std::string> resettable_accounts(const Env &e);

// ---- installer setup (daemonarchy-rescue setup --target T --account NAME ...)
// The gettytab entry and /etc/ttys lines that start this console on the first console and the serial console, and the account record.
std::string add_gettytab_entry(const std::string &gettytab);          // idempotent
std::string rewrite_ttys(const std::string &ttys);                    // idempotent; ttyv0 and ttyu0 start the recovery console
void setup_target(const Env &target, const std::vector<std::string> &accounts);
constexpr const char *GETTY_NAME = "daemonarchy.Rescue", *SELF = "/usr/sbin/daemonarchy-rescue";

}  // namespace rescue
