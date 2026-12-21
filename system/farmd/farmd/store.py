# SPDX-License-Identifier: BSD-2-Clause
"""Task persistence and garbage collection. farmd only ever deletes directories it created."""
import json, os, re, secrets, shutil, stat, threading, time

from . import resources

MARKER = ".farmd-owned"
MARKER_TEXT = "created by farmd; only task directories below tasks/ are ever removed\n"
ID_RE = re.compile(r"^[0-9]{10}-[0-9a-f]{8}$")
TERMINAL = ("succeeded", "failed", "cancelled")


def new_id():
    return "%d-%s" % (time.time(), secrets.token_hex(4))


def safe_relpath(p):
    """Validate an input or artifact name: relative, no traversal, no odd characters."""
    if not isinstance(p, str) or not p or len(p) > 200 or p.startswith("/") or "\x00" in p:
        return False
    parts = p.split("/")
    return all(x not in ("", ".", "..") and re.match(r"^[A-Za-z0-9._+=@,-]+$", x) for x in parts)


class Store:
    def __init__(self, state_dir):
        self.root = os.path.realpath(state_dir)
        os.makedirs(self.root, mode=0o700, exist_ok=True)
        os.chmod(self.root, 0o700)
        m = os.path.join(self.root, MARKER)
        if not os.path.exists(m):
            with open(m, "w") as f:
                f.write(MARKER_TEXT)
        self._save_lock = threading.Lock()
        self.tasks_dir = os.path.join(self.root, "tasks")
        os.makedirs(self.tasks_dir, mode=0o700, exist_ok=True)

    def task_dir(self, tid):
        if not ID_RE.match(tid):
            raise ValueError("bad task id")
        return os.path.join(self.tasks_dir, tid)

    def create_dirs(self, tid, mode=0o700):
        d = self.task_dir(tid)
        for sub in ("", "in", "out", "work", "tmp"):
            os.makedirs(os.path.join(d, sub), mode=mode, exist_ok=True)
        return d

    def save(self, task):
        d = self.task_dir(task["id"])
        os.makedirs(d, mode=0o700, exist_ok=True)
        with self._save_lock:        # saves come from the request, scheduler and waiter threads
            tmp = os.path.join(d, ".task.json.new")
            with open(tmp, "w") as f:
                json.dump(dict(task), f, sort_keys=True)
                f.flush()
                os.fsync(f.fileno())
            os.rename(tmp, os.path.join(d, "task.json"))

    def load_all(self):
        out = []
        for name in sorted(os.listdir(self.tasks_dir)):
            if not ID_RE.match(name):
                continue
            try:
                with open(os.path.join(self.tasks_dir, name, "task.json")) as f:
                    t = json.load(f)
                if t.get("id") == name:
                    out.append(t)
            except (OSError, ValueError):
                continue
        return out

    def remove(self, tid):
        """Remove one task directory if (and only if) it is a real directory farmd created."""
        d = self.task_dir(tid)
        st = os.lstat(d)
        if not stat.S_ISDIR(st.st_mode) or not os.path.isfile(os.path.join(d, "task.json")):
            return False
        if os.path.realpath(d) != d:
            return False
        shutil.rmtree(d)
        return True

    def size(self, tid):
        return resources.tree_size(self.task_dir(tid))

    def total_size(self):
        return resources.tree_size(self.tasks_dir)

    def gc(self, tasks, max_age, max_total, now=None):
        """tasks: id -> task dict (all known). Collect terminal tasks by age, then oldest-first by total size.
        Returns the list of removed ids. Active tasks and unknown directories are never touched."""
        now = now if now is not None else time.time()
        done = sorted((t for t in tasks.values() if t["state"] in TERMINAL and t.get("finished")),
                      key=lambda t: t["finished"])
        removed = []
        for t in list(done):
            if now - t["finished"] > max_age and self.remove(t["id"]):
                removed.append(t["id"])
                done.remove(t)
        sizes = {t["id"]: self.size(t["id"]) for t in done}
        total = sum(sizes.values())
        for t in done:
            if total <= max_total:
                break
            if self.remove(t["id"]):
                removed.append(t["id"])
                total -= sizes[t["id"]]
        return removed
