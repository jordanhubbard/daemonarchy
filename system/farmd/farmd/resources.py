# SPDX-License-Identifier: BSD-2-Clause
"""Local CPU, memory and disk accounting (Linux procfs, FreeBSD sysctl, portable fallbacks)."""
import os, subprocess, sys, threading, time

LINUX = sys.platform.startswith("linux")


def _sysctl(name):
    try:
        return subprocess.run(["sysctl", "-n", name], capture_output=True, text=True, timeout=5).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


def cpu_times():
    """Return (busy, total) jiffies, or None."""
    try:
        if LINUX:
            f = [int(x) for x in open("/proc/stat").readline().split()[1:]]
            idle = f[3] + (f[4] if len(f) > 4 else 0)
            return sum(f[:8]) - idle, sum(f[:8])
        f = [int(x) for x in _sysctl("kern.cp_time").split()]
        if len(f) >= 5:
            return sum(f) - f[4], sum(f)
    except (OSError, ValueError, IndexError):
        pass
    return None


def mem_info():
    """Return (total, available) bytes or None."""
    try:
        if LINUX:
            m = {}
            for line in open("/proc/meminfo"):
                k, _, v = line.partition(":")
                m[k] = int(v.split()[0]) * 1024
            return m["MemTotal"], m.get("MemAvailable", m["MemFree"])
        total = int(_sysctl("hw.physmem"))
        ps = int(_sysctl("hw.pagesize") or 4096)
        free = sum(int(_sysctl("vm.stats.vm.v_%s_count" % n) or 0) for n in ("free", "inactive", "laundry"))
        avail = free * ps
        # The ZFS ARC is wired memory but is given back under pressure: count what is above its floor as available.
        arc, arc_min = _sysctl("kstat.zfs.misc.arcstats.size"), _sysctl("kstat.zfs.misc.arcstats.c_min")
        if arc.isdigit() and arc_min.isdigit():
            avail += max(0, int(arc) - int(arc_min))
        return total, min(total, avail)
    except (OSError, ValueError, KeyError):
        return None


def disk_info(path):
    st = os.statvfs(path)
    return st.f_blocks * st.f_frsize, st.f_bavail * st.f_frsize


def tree_size(path):
    """Bytes under path without following symlinks."""
    total = 0
    stack = [path]
    while stack:
        p = stack.pop()
        try:
            with os.scandir(p) as it:
                for e in it:
                    try:
                        if e.is_dir(follow_symlinks=False):
                            stack.append(e.path)
                        else:
                            total += e.stat(follow_symlinks=False).st_size
                    except OSError:
                        pass
        except OSError:
            pass
    return total


def group_rss(pgids):
    """Sum RSS bytes per process group via ps (works the same on Linux and FreeBSD)."""
    out = {g: 0 for g in pgids}
    if not out:
        return out
    try:
        txt = subprocess.run(["ps", "-ax", "-o", "pgid=", "-o", "rss="], capture_output=True, text=True, timeout=10).stdout
    except (OSError, subprocess.SubprocessError):
        return out
    for line in txt.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0].isdigit() and int(parts[0]) in out:
            out[int(parts[0])] += int(parts[1]) * 1024
    return out


class Resources:
    """Cached utilization snapshot; sample() is called from the service tick."""

    def __init__(self, work_root, disk_budget=None, used_fn=None, metrics=("cpu", "mem", "disk")):
        self.work_root, self.disk_budget, self.used_fn, self.metrics = work_root, disk_budget, used_fn, tuple(metrics)
        self._prev, self._prev_t = cpu_times(), time.monotonic()
        self._cpu = 0.0
        self._lock = threading.Lock()
        self.snap = self.sample()

    def totals(self):
        mi = mem_info()
        dt, df = disk_info(self.work_root)
        return {"cpus": os.cpu_count() or 1, "mem_total": mi[0] if mi else 0, "disk_total": dt, "disk_free": df}

    def sample(self):
        with self._lock:
            cur, now = cpu_times(), time.monotonic()
            if not cur:
                self._cpu = min(1.0, os.getloadavg()[0] / (os.cpu_count() or 1))
            elif self._prev and now - self._prev_t >= 1.0 and cur[1] > self._prev[1]:
                # a window of at least a second, so a 0.1 s tick does not read noise
                self._cpu = (cur[0] - self._prev[0]) / float(cur[1] - self._prev[1])
                self._prev, self._prev_t = cur, now
            elif not self._prev:
                self._prev, self._prev_t = cur, now
            mi = mem_info()
            mem = 1.0 - mi[1] / float(mi[0]) if mi and mi[0] else 0.0
            dt, df = disk_info(self.work_root)
            disk = 1.0 - df / float(dt) if dt else 0.0
            if self.disk_budget and self.used_fn:
                disk = max(disk, self.used_fn() / float(self.disk_budget))
            u = {"cpu": round(max(0.0, min(1.0, self._cpu)), 4), "mem": round(max(0.0, min(1.0, mem)), 4),
                 "disk": round(max(0.0, min(1.0, disk)), 4)}
            u["max"] = max(u[m] for m in self.metrics)     # the metrics that count toward back-pressure; all are reported
            self.snap = u
            return u

    def utilization(self):
        return dict(self.snap)


def proc_start(pid):
    """Process start time string (identifies a pid across pid reuse), or None if it does not exist."""
    try:
        out = subprocess.run(["ps", "-o", "lstart=", "-p", str(pid)], capture_output=True, text=True, timeout=10).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return None
    return out or None
