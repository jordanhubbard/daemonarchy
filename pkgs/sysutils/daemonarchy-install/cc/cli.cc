#include "cli.h"
#include "system/common/posix.hpp"

#include <cstdio>
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

#include <fstream>
#include <memory>
#include <sstream>

#include "apply.h"
#include "frontend.h"
#include "pkgs/sysutils/daemonarchy-first-boot/chime.h"
#include "answers.h"
#include "interview.h"
#include "job.h"
#include "inventory.h"
#include "plan.h"

namespace dinst {
namespace {
// The install screen: while the install job runs, the console shows the SDK-driven dashboard (system/installer-ui progress_dashboard: stage
// timeline, measured counters, activity meters, the Daemonarchy artwork) fed by the job's event file, instead of the job's own lines, which go to the
// log. It needs a terminal that can show it; without one, or with DAEMONARCHY_DASHBOARD=off, the job's lines are streamed as before.
std::string dashboard_binary() {
  if (const char *b = getenv("DAEMONARCHY_DASHBOARD_BIN")) return access(b, X_OK) == 0 ? b : "";
  for (const char *p : {"/usr/bin/progress_dashboard", "/usr/local/bin/progress_dashboard", "/usr/local/libexec/daemonarchy-installer/progress_dashboard"})
    if (access(p, X_OK) == 0) return p;
  return "";
}

bool dashboard_wanted(FILE *out) {
  const char *off = getenv("DAEMONARCHY_DASHBOARD"), *term = getenv("TERM");
  if (off && !strcmp(off, "off")) return false;
  if (!out || !isatty(fileno(out)) || !isatty(0) || !term || !*term || !strcmp(term, "dumb")) return false;
  return !dashboard_binary().empty();
}

struct Dashboard {
  pid_t pid = -1;
  std::string status;
};

Dashboard start_dashboard(const std::string &events, const std::string &status) {
  Dashboard d;
  d.status = status;
  for (const std::string &p : {events, status}) {   // both exist before the screen reads them; a stale result from an earlier run is cleared
    int fd = open(p.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | (p == status ? O_TRUNC : O_APPEND), 0600);
    if (fd >= 0) close(fd);
  }
  std::string bin = dashboard_binary();
  fflush(nullptr);
  d.pid = fork();
  if (d.pid == 0) {
    execl(bin.c_str(), "progress_dashboard", events.c_str(), status.c_str(), (char *)nullptr);
    _exit(127);
  }
  return d;
}

// The job ended with `rc`: tell the screen (the installer's result file is the only thing that says how it went), and wait for it to finish its
// last view (a failure waits for a key). A dashboard that died is not waited for.
void finish_dashboard(Dashboard &d, int rc) {
  if (d.pid <= 0) return;
  int clamped = rc < 0 ? 1 : (rc > 255 ? 255 : rc);
  dposix::WriteOptions opt;
  opt.fsync_file = false;
  (void)dposix::write_file_atomic(d.status, std::to_string(clamped) + "\n", opt);
  int st = 0;
  while (waitpid(d.pid, &st, 0) < 0 && errno == EINTR) {}
  d.pid = -1;
}

void write_private_config(const std::string &path, const std::string &text) {
  dposix::WriteOptions opt;
  opt.mode = 0600;
  opt.fsync_file = false;
  std::string err;
  if (!dposix::write_file_atomic(path, text, opt, &err))
    throw std::runtime_error("cannot write " + path + ": " + err);
}

Json load_json(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return Json::parse(ss.str());
}
std::string sget(const Json &d, const char *k, const std::string &def = "") {
  const Json *v = d.find(k);
  return v && v->is(Json::String) ? v->s : def;
}
int64_t iget(const Json &d, const char *k) {
  const Json &v = d.at(k);
  if (!v.is(Json::Int)) throw std::runtime_error(std::string(k) + ": must be an integer");
  return v.i;
}
}  // namespace

Disk disk_from_json(const Json &d) {
  Disk x;
  x.name = d.at("name").s;
  x.size = iget(d, "size");
  x.model = sget(d, "model");
  const Json *r = d.find("removable"), *m = d.find("is_install_medium");
  x.removable = r && r->is(Json::Bool) && r->b;
  x.is_install_medium = m && m->is(Json::Bool) && m->b;
  if (const Json *ps = d.find("partitions"))
    for (auto &p : ps->a) x.partitions.push_back({p.at("name").s, iget(p, "size"), sget(p, "kind"), sget(p, "mountpoint")});
  return x;
}

SetInfo set_info_from_json(const Json &d) {
  SetInfo s;
  s.digest = d.at("digest").s;
  s.name = d.at("name").s;
  s.version = d.at("version").s;
  s.paths = iget(d, "paths");
  s.nar_bytes = iget(d, "nar_bytes");
  s.arch = d.at("arch").s;
  s.abi = sget(d, "abi");
  s.signature = sget(d, "signature", "unverified");
  return s;
}

int plan_main(const std::vector<std::string> &args, FILE *out, FILE *err) {
  std::string config, disks, catalog, setinfo, arch;
  int64_t ram_mib = -1;
  bool json = false;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &a = args[i];
    auto val = [&]() -> std::string {
      if (i + 1 >= args.size()) throw std::runtime_error(a + " needs a value");
      return args[++i];
    };
    if (a == "--config") config = val();
    else if (a == "--disks") disks = val();
    else if (a == "--catalog") catalog = val();
    else if (a == "--set-info") setinfo = val();
    else if (a == "--arch") arch = val();
    else if (a == "--ram-mib") ram_mib = std::stoll(val());
    else if (a == "--json") json = true;
    else { fprintf(err, "plan: unknown argument %s\n", a.c_str()); return 64; }
  }
  if (config.empty() || disks.empty() || catalog.empty() || setinfo.empty() || arch.empty() || ram_mib < 0) {
    fputs("plan: --config, --disks, --catalog, --set-info, --arch and --ram-mib are required\n", err);
    return 64;
  }
  try {
    if (arch != "amd64" && arch != "aarch64") throw PlanError("unsupported architecture '" + arch + "'; 1.7 supports amd64 and aarch64");
    InstallConfig cfg = load_config(config);
    Json dj = load_json(disks);
    const Disk *found = nullptr;
    std::vector<Disk> all;
    for (auto &d : dj.at("disks").a) all.push_back(disk_from_json(d));
    for (auto &d : all) if (d.name == cfg.disk) found = &d;
    if (!found) {
      std::vector<std::string> names;
      for (auto &d : all) names.push_back(d.name);
      std::sort(names.begin(), names.end());
      std::string l;
      for (size_t i = 0; i < names.size(); i++) l += (i ? ", " : "") + names[i];
      throw PlanError("no disk " + cfg.disk + "; found: " + (l.empty() ? "none" : l));
    }
    std::vector<Profile> profiles = parse_catalog(load_json(catalog));
    Plan p = build_plan(cfg, *found, profiles, set_info_from_json(load_json(setinfo)), arch, ram_mib << 20);
    std::string text = json ? plan_json(p) : plan_text(p);
    fwrite(text.data(), 1, text.size(), out);
    return 0;
  } catch (const std::exception &e) {
    fprintf(err, "install refused: %s\n", e.what());
    return 2;
  }
}


namespace {
// Common to the verbs that take their arguments as --name value pairs.
struct Args {
  std::vector<std::string> a;
  size_t i = 0;
  bool done() const { return i >= a.size(); }
  std::string next() { return a[i++]; }
  std::string value(const std::string &flag) {
    if (i >= a.size()) throw std::runtime_error(flag + " needs a value");
    return a[i++];
  }
};
struct InstallCliOpts {
  std::vector<std::string> sources, trusted_keys, forward;
  std::string save_config, answers_spec;
  std::string log_file = "/var/log/daemonarchy-install.log";
  std::string config_path, catalog, manifest, disks_path, arch = machine_arch(), altroot;
  std::string events = "-", medium = "/", state = "/tmp/daemonarchy-install-state.json";
  std::string job_key = "install", job_endpoint = default_job_endpoint(), job_token_file = default_job_token_file();
  int64_t ram_mib = 0;
  bool screens = false, charm = false, dry_run = false, resume = false, keep = false, rollback = false;
  bool allow_unsigned_dev = false;
};

int parse_install_args(const std::vector<std::string> &args, bool interactive, FILE *err, InstallCliOpts *opts) {
  const char *verb = interactive ? "interactive" : "install";
  Args p{args};
  try {
    while (!p.done()) {
      std::string f = p.next();
      if (f == "--config" && !interactive) opts->config_path = p.value(f);
      else if (interactive && f == "--source") opts->sources.push_back(p.value(f));
      else if (interactive && f == "--trusted-key") opts->trusted_keys.push_back(p.value(f));
      else if (interactive && f == "--screens") opts->screens = true;
      else if (interactive && f == "--charm") opts->charm = true;
      else if (interactive && f == "--answers") opts->answers_spec = p.value(f);
      else if (interactive && f == "--allow-unsigned-dev") opts->allow_unsigned_dev = true;
      else if (interactive && f == "--save-config") opts->save_config = p.value(f);
      else if (f == "--dry-run") opts->dry_run = true;
      else if (f == "--resume") opts->resume = true;
      else if (f == "--rollback") opts->rollback = true;
      else if (interactive && f == "--job") opts->job_key = p.value(f);
      else if (interactive && f == "--endpoint") opts->job_endpoint = p.value(f);
      else if (interactive && f == "--token-file") opts->job_token_file = p.value(f);
      else if (f == "--catalog") { opts->catalog = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->catalog}); }
      else if (f == "--manifest") { opts->manifest = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->manifest}); }
      else if (f == "--disks") { opts->disks_path = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->disks_path}); }
      else if (f == "--arch") { opts->arch = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->arch}); }
      else if (f == "--ram-mib") { std::string v = p.value(f); opts->ram_mib = std::stoll(v); opts->forward.insert(opts->forward.end(), {f, v}); }
      else if (f == "--altroot") { opts->altroot = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->altroot}); }
      else if (f == "--events") opts->events = p.value(f);
      else if (f == "--log") { opts->log_file = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->log_file}); }
      else if (f == "--medium") { opts->medium = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->medium}); }
      else if (f == "--state") { opts->state = p.value(f); opts->forward.insert(opts->forward.end(), {f, opts->state}); }
      else if (f == "--keep-on-failure") { opts->keep = true; opts->forward.push_back(f); }
      else { fprintf(err, "%s: unknown argument %s\n", verb, f.c_str()); return 64; }
    }
  } catch (const std::exception &e) {
    fprintf(err, "%s: %s\n", verb, e.what());
    return 64;
  }
  if (!interactive && opts->config_path.empty()) { fputs("install: --config is required\n", err); return 64; }
  if (opts->arch != "amd64" && opts->arch != "aarch64") { fprintf(err, "%s: --arch must be amd64 or aarch64\n", verb); return 64; }
  return 0;
}

std::vector<Disk> load_install_disks(const InstallCliOpts &opts, bool interactive, FILE *err) {
  std::vector<Disk> disks;
  if (!opts.disks_path.empty()) {
    Json dj = load_json(opts.disks_path);
    for (auto &d : dj.at("disks").a) disks.push_back(disk_from_json(d));
    return disks;
  }
  auto inv = inventory_from_system();
  if (interactive && !inv.second.empty()) {
    std::string l;
    for (size_t i = 0; i < inv.second.size(); i++) l += (i ? ", " : "") + inv.second[i];
    fprintf(err, "warning: mounted devices that match no disk: %s\n", l.c_str());
  }
  return inv.first;
}

InstallConfig prepare_interactive_config(const InstallCliOpts &opts, const std::vector<Disk> &disks, FILE *err,
                                         std::vector<Profile> *profiles, std::unique_ptr<Prompter> *prompter,
                                         std::unique_ptr<Prompter> *kept_base, std::string *answers_text) {
  // Unattended: the answers file, not the screens, says everything; nothing is asked and a question that would have been ends the install.
  bool unattended = false;
  Json file_answers;
  std::string answers_disk;      // the drive the answers came from: never the install target
  if (!opts.answers_spec.empty()) {
    std::string text;
    if (load_answers_text(opts.answers_spec, &text, CidataEnv(), http_get, &answers_disk)) {
      std::vector<std::string> notes;
      file_answers = parse_answers(text, &notes);
      for (auto &n : notes) fprintf(err, "answers: %s is read and ignored\n", n.c_str());
      unattended = true;
    }
  }
  std::unique_ptr<Prompter> base;
  if (unattended) base = std::make_unique<UnattendedPrompter>();
  else if (opts.screens) base = std::make_unique<ScreenPrompter>();
  else base = std::make_unique<PlainPrompter>();
  if (opts.charm && !unattended) {
    *prompter = std::make_unique<CharmPrompter>(*base);
    *kept_base = std::move(base);
  } else {
    *prompter = std::move(base);
  }
  Media media(opts.medium, opts.trusted_keys);
  const Profile *chosen = nullptr;
  Profile chosen_copy;
  if (unattended) {
    *profiles = !media.profiles.empty() && opts.catalog.empty() ? media.profiles : load_catalog(opts.sources, opts.catalog);
    if (!opts.manifest.empty()) {
      Manifest m = manifest_from_spec(opts.manifest, media, opts.sources, opts.trusted_keys);
      chosen_copy = profile_for(*profiles, opts.arch, &m);
      file_answers.set("profile", jstr(chosen_copy.id));
    }
    if (!opts.sources.empty() && !file_answers.find("sources")) file_answers.set("sources", jarr(opts.sources));
    if (!opts.trusted_keys.empty() && !file_answers.find("trusted_keys")) file_answers.set("trusted_keys", jarr(opts.trusted_keys));
    Resolved r = resolve_answers(file_answers, disks, *profiles, opts.arch,
                                 answers_disk.empty() ? std::vector<std::string>{} : std::vector<std::string>{answers_disk});
    file_answers = r.config;
    if (!r.profile.id.empty()) { chosen_copy = r.profile; chosen = &chosen_copy; }
  } else if (!opts.catalog.empty() || !opts.manifest.empty()) {  // an explicit catalog file, or a named manifest, replaces the menu
    *profiles = !media.profiles.empty() && opts.catalog.empty() ? media.profiles : load_catalog(opts.sources, opts.catalog);
    if (!opts.manifest.empty()) {
      Manifest m = manifest_from_spec(opts.manifest, media, opts.sources, opts.trusted_keys);
      chosen_copy = profile_for(*profiles, opts.arch, &m);
      chosen = &chosen_copy;
    }
  } else {
    auto r = choose_profile(**prompter, media, opts.arch, opts.sources, opts.trusted_keys);
    chosen_copy = r.first;
    *profiles = r.second;
    chosen = &chosen_copy;
  }
  if (chosen && !chosen->manifest.empty())
    (*prompter)->say(fetch_manifest(chosen->manifest, media, opts.sources, opts.trusted_keys).summary());
  InterviewEnv iv_env;
  if (opts.ram_mib) iv_env.ram = opts.ram_mib << 20;
  Json answers = unattended ? file_answers : interview(**prompter, disks, *profiles, opts.arch, opts.sources, opts.trusted_keys, chosen, nullptr, iv_env);
  if (opts.allow_unsigned_dev) {   // the operator chose a development medium: the unsigned set and its unsigned manifest are accepted, and the install job is told so
    answers.set("allow_unsigned_dev", jbool(true));
    answers.set("confirm_unverified_manifest", jbool(true));
  }
  InstallConfig cfg = parse_config(answers);
  if (!cfg.sound.empty()) dfb::set_sound(cfg.sound);   // an answers file's choice (unattended installs are silent without one)
  *answers_text = answers.pretty() + "\n";
  if (!opts.save_config.empty()) write_private_config(opts.save_config, *answers_text);
  return cfg;
}

int run_interactive_install_job(InstallCliOpts &opts, const Plan &plan, const std::string &answers_text, Prompter &prompter, FILE *out, FILE *err) {
  // Installing is a farmd job, here as everywhere (docs/roadmap/nix-installer.md): the answers go to a file only root reads, and the
  // install verb runs from it as a task that can be cancelled, detached from and resumed with the same --job.
  if (opts.save_config.empty()) {
    std::string dir = "/var/db/daemonarchy-install";
    if (mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) throw std::runtime_error("cannot create " + dir);
    opts.save_config = dir + "/config-" + opts.job_key + ".json";
    write_private_config(opts.save_config, answers_text);
  }
  if (!valid_job_key(opts.job_key)) throw std::runtime_error("--job wants [A-Za-z0-9._-], 64 characters at most");
  {   // the whole plan goes to the log; the console gets one line, then the stage-by-stage summary
    std::string t = plan_text(plan);
    if (FILE *lf = fopen(opts.log_file.c_str(), "a")) { fwrite(t.data(), 1, t.size(), lf); fclose(lf); }
  }
  fprintf(out, "Installing %s on %s (the whole disk is erased). The verbose log is %s.\n", plan.profile.id.c_str(), plan.disk.c_str(), opts.log_file.c_str());
  JobSpec js;
  js.verb = "install";
  js.job = opts.job_key;
  js.rollback = opts.rollback;
  js.args = {"--config", opts.save_config, "--events", opts.log_file + ".events"};   // the stage events go to a file beside the log; the console gets the summary
  js.args.insert(js.args.end(), opts.forward.begin(), opts.forward.end());
  auto backend = open_backend(opts.job_endpoint, opts.job_token_file);
  std::string events_file = opts.log_file + ".events";
  Dashboard dash;
  FILE *job_log = nullptr;
  if (dashboard_wanted(out)) {
    job_log = fopen(opts.log_file.c_str(), "a");   // the job's own lines go to the log while the screen is up
    if (job_log) dash = start_dashboard(events_file, opts.log_file + ".status");
  }
  int rc = job_log ? run_job(*backend, js, job_log, job_log) : run_job(*backend, js, out, err);
  if (job_log) { fclose(job_log); finish_dashboard(dash, rc); }
  // The outcome is always shown as a screen of its own: the success text only when the job finished and exited 0, the failure text with the
  // reason otherwise (the job's own lines above name the step; nothing here says "installed" for a job that did not finish).
  std::string done;
  if (rc == 0) done = "Daemonarchy was installed on " + plan.disk + ".\n\nA UEFI boot entry named Daemonarchy was created and put first in the boot order. Remove the installation medium, then restart.";
  else if (rc == 7) done = "";
  else if (rc == 3) done = "The installation was cancelled. " + plan.disk + " is in an unknown state and holds no usable system.";
  else done = "The installation FAILED (status " + std::to_string(rc) + "). " + plan.disk + " is in an unknown state and holds no usable system.\n\nThe lines above say which step failed; run `daemonarchy-install attach --job " + opts.job_key + "` to read the job again.";
  if (!done.empty()) {
    try { prompter.say(done); } catch (const std::exception &) {}
    fprintf(err, "%s\n", rc == 0 ? "INSTALL SUCCEEDED" : "INSTALL FAILED");
  }
  return rc;
}

int run_direct_install(const InstallCliOpts &opts, const InstallConfig &cfg, const Plan &plan, FILE *out, FILE *err) {
  FILE *ev = opts.events == "-" ? out : fopen(opts.events.c_str(), "a");
  if (!ev) throw std::runtime_error("cannot open " + opts.events);
  Context ctx;
  ctx.config = &cfg;
  ctx.events = ev;
  ctx.medium_root = opts.medium;
  ctx.state_path = opts.state;
  ctx.keep_on_failure = opts.keep;
  // The verbose log (every step and every line a step says) goes to a file; the console gets the short stage-by-stage account and the failure.
  FILE *vlog = fopen(opts.log_file.c_str(), "a");
  ctx.log = [vlog, err](const std::string &m) { if (vlog) { fprintf(vlog, "%s\n", m.c_str()); fflush(vlog); } else fprintf(err, "%s\n", m.c_str()); };
  ctx.summary = [err](const std::string &m) { fprintf(err, "%s\n", m.c_str()); };
  int rc = 0;
  install_cancel_handlers();   // SIGTERM (farmd's cancel) and SIGINT end the running step and leave a journal that --resume or --rollback reads
  try {
    if (opts.rollback) {
      int n = Runner(ctx).rollback(plan);
      fprintf(err, "rolled back %d steps\n", n);
      if (ev != out) fclose(ev);
      return 0;
    }
    Runner(ctx).run(plan, opts.resume);
  } catch (const InstallCancelled &e) {
    fprintf(err, "install cancelled during step %s; the journal %s keeps the steps done: --resume continues, --rollback undoes them\n", e.step.c_str(), opts.state.c_str());
    if (ev != out) fclose(ev);
    return 3;
  } catch (const InstallFailed &e) {
    fprintf(err, "install failed: %s\n", e.what());
    if (!e.undo_errors.empty()) {
      std::string l;
      for (size_t i = 0; i < e.undo_errors.size(); i++) l += (i ? "; " : "") + e.undo_errors[i];
      fprintf(err, "the target could not be cleaned: %s\n", l.c_str());
    }
    rc = 1;
  }
  if (ev != out) fclose(ev);
  if (rc == 0) fprintf(err, "installed %s on %s\n", plan.profile.id.c_str(), plan.disk.c_str());
  return rc;
}

}  // namespace

static int install_impl(const std::vector<std::string> &args, FILE *out, FILE *err, bool interactive) {
  const char *verb = interactive ? "interactive" : "install";
  InstallCliOpts opts;
  if (int rc = parse_install_args(args, interactive, err, &opts); rc != 0) return rc;
  try {
    InstallConfig cfg;
    std::vector<Profile> profiles;
    std::unique_ptr<Prompter> prompter, kept_base;   // kept_base: the prompter a charm skin draws for
    std::string answers_text;   // interactive: the interview's answers, which the install job reads from a file
    PrepareOptions po;
    po.catalog_path = opts.catalog;
    po.altroot = opts.altroot;
    po.medium = opts.medium;
    if (!interactive) {
      cfg = load_config(opts.config_path);
      if (!opts.manifest.empty()) cfg.manifest = opts.manifest;
    }
    std::vector<Disk> disks = load_install_disks(opts, interactive, err);
    if (interactive) {
      cfg = prepare_interactive_config(opts, disks, err, &profiles, &prompter, &kept_base, &answers_text);
      po.profiles = &profiles;
      po.prompter = prompter.get();
    }
    int64_t ram = opts.ram_mib ? opts.ram_mib << 20 : machine_ram();
    Plan plan = prepare(cfg, disks, opts.arch, ram, po);
    if (opts.dry_run) {
      std::string t = plan_text(plan);
      fwrite(t.data(), 1, t.size(), out);
      return 0;
    }
    if (interactive) return run_interactive_install_job(opts, plan, answers_text, *prompter, out, err);
    return run_direct_install(opts, cfg, plan, out, err);
  } catch (const Cancelled &e) {
    fprintf(err, "%s cancelled: %s\n", verb, e.what());
    return 3;
  } catch (const std::exception &e) {
    fprintf(err, "%s refused: %s\n", verb, e.what());
    return 2;
  }
}

int install_main(const std::vector<std::string> &args, FILE *out, FILE *err) { return install_impl(args, out, err, false); }
int interactive_main(const std::vector<std::string> &args, FILE *out, FILE *err) { return install_impl(args, out, err, true); }


}  // namespace dinst
