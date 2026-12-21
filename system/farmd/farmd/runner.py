# SPDX-License-Identifier: BSD-2-Clause
"""Pluggable task runners. All run the task as its own process group; they differ in confinement.

process  default: plain process group with rlimits (portable; Linux and FreeBSD)
jail     FreeBSD: the command is run inside a pre-created jail with jexec (the operator makes the jail)
cgroup   Linux: the process is moved into a per-task cgroup v2 directory with memory.max and cpu.max set (best effort)
"""
import os, shutil


class ProcessRunner:
    name = "process"

    def __init__(self, cfg):
        self.cfg = cfg

    def wrap(self, argv, run_as=None):
        return argv

    def attach(self, task_id, pid, limits):
        """Called right after spawn; returns a cleanup callable or None."""
        return None


class JailRunner(ProcessRunner):
    name = "jail"

    def wrap(self, argv, run_as=None):
        jail = self.cfg["jail"]
        if not jail:
            raise ValueError("runner.jail names the jail to use")
        cmd = ["/usr/sbin/jexec"] + (["-U", run_as] if run_as else []) + [str(jail)]
        return cmd + argv


class CgroupRunner(ProcessRunner):
    name = "cgroup"

    def attach(self, task_id, pid, limits):
        root = self.cfg["cgroup_root"]
        if not root:
            return None
        path = os.path.join(root, "farmd-" + task_id)
        try:
            os.makedirs(path)
            self._w(path, "memory.max", str(limits["mem_bytes"]))
            self._w(path, "cpu.max", "%d 100000" % (100000 * limits.get("cpus", 1)))
            self._w(path, "cgroup.procs", str(pid))
        except OSError:
            shutil.rmtree(path, ignore_errors=True) if os.path.isdir(path) and not os.listdir(path) else None
            return None
        return lambda: os.path.isdir(path) and _rmdir(path)

    @staticmethod
    def _w(d, name, val):
        with open(os.path.join(d, name), "w") as f:
            f.write(val)


def _rmdir(path):
    try:
        os.rmdir(path)
    except OSError:
        pass


def make(cfg):
    return {"process": ProcessRunner, "jail": JailRunner, "cgroup": CgroupRunner}[cfg["type"]](cfg)
