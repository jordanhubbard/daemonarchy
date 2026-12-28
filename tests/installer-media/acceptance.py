#!/usr/bin/env python3
"""Installer-medium acceptance under QEMU/OVMF: the real interactive installer, a pre-existing 'Windows' disk, and the proof of where the reboot lands.

What it builds and does (nothing here touches a real disk or a USB device; every disk is a file):
  1. a fake Windows disk: GPT with an ESP (FAT32, EFI/Microsoft/Boot/bootmgfw.efi), an MSR and an NTFS partition; bootmgfw.efi is fakeos.c, a UEFI
     program that prints FAKE-WINDOWS-BOOT-MANAGER and never returns, so that "booted Windows" is a line on the serial console;
  2. an OVMF NVRAM (a copy of OVMF_VARS) in which "Windows Boot Manager" is Boot0005 and first in BootOrder, as on a machine that has Windows,
     and BootNext names the installation medium's entry (what picking the stick once in the firmware's boot menu does);
  3. stage 1: boot the medium (an NVMe device), answer the interactive installer's dialogs through the serial console, wait for INSTALL SUCCEEDED
     and for the machine to restart;
  4. stage 2: boot again without the medium. PASS only if the console shows the installed Daemonarchy's login prompt and not
     FAKE-WINDOWS-BOOT-MANAGER; the Windows disk's ESP and NTFS partition are checked untouched (the installer was told to use the other disk).
  5. optional (--debug): in stage 1, press Ctrl-C at the installer for a shell, run `daemonarchy-debug listen`, approve the agent's key and run a
     command over ssh through a QEMU port forward: the remote-debug capability the 1.6.x medium had.
Needs: qemu-system-x86_64, OVMF (OVMF_CODE_4M.fd, OVMF_VARS_4M.fd), sgdisk, mkfs.vfat, mkntfs, mtools, clang with lld-link, and virt-fw-vars
(pip install virt-firmware) to write the NVRAM. Test harness only: it is not part of the product.
usage: acceptance.py IMAGE.img WORKDIR [--debug] [--target-first]
"""
import json, os, re, shlex, socket, struct, subprocess, sys, time, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
CODE = "/usr/share/OVMF/OVMF_CODE_4M.fd"
VARS = "/usr/share/OVMF/OVMF_VARS_4M.fd"
GLOBAL = "8be4df61-93ca-11d2-aa0d-00e098032b8c"


def run(*a, **k):
    subprocess.run(a, check=True, **k)


def build_fakeos(work, loops):
    obj, out = os.path.join(work, "fakeos%d.o" % loops), os.path.join(work, "fakeos%d.efi" % loops)
    run("clang", "--target=x86_64-unknown-windows", "-DLOOPS=%d" % loops, "-ffreestanding", "-fno-stack-protector", "-fshort-wchar", "-mno-red-zone",
        "-c", os.path.join(HERE, "fakeos.c"), "-o", obj)
    run("lld-link", "-subsystem:efi_application", "-entry:efi_main", "-nodefaultlib", obj, "-out:" + out)
    return out


def make_windows_disk(work, disk):
    run("truncate", "-s", "8G", disk)
    run("sgdisk", "-Z", disk, stdout=subprocess.DEVNULL)
    puid = str(uuid.uuid4())
    run("sgdisk", "-n", "1:2048:+100M", "-t", "1:EF00", "-c", "1:EFI system partition", "-u", "1:" + puid, "-n", "2:0:+16M", "-t", "2:0C01", "-c", "2:Microsoft reserved partition",
        "-n", "3:0:+2G", "-t", "3:0700", "-c", "3:Basic data partition", disk, stdout=subprocess.DEVNULL)
    out = subprocess.run(["sgdisk", "-p", disk], capture_output=True, text=True).stdout
    parts = {}
    for l in out.splitlines():
        t = l.split()
        if t and t[0].isdigit() and len(t) >= 3:
            parts[int(t[0])] = (int(t[1]), int(t[2]))
    esp, ntfs = os.path.join(work, "esp.img"), os.path.join(work, "ntfs.img")
    run("truncate", "-s", str((parts[1][1] - parts[1][0] + 1) * 512), esp)
    run("mkfs.vfat", "-F", "32", "-n", "SYSTEM", esp, stdout=subprocess.DEVNULL)
    run("mmd", "-i", esp, "::/EFI", "::/EFI/Microsoft", "::/EFI/Microsoft/Boot")
    run("mcopy", "-i", esp, build_fakeos(work, 1), "::/EFI/Microsoft/Boot/bootmgfw.efi")
    run("dd", "if=" + esp, "of=" + disk, "bs=512", "seek=%d" % parts[1][0], "conv=notrunc", stderr=subprocess.DEVNULL)
    run("truncate", "-s", str((parts[3][1] - parts[3][0] + 1) * 512), ntfs)
    run("mkntfs", "-F", "-Q", "-L", "Windows", ntfs, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    run("dd", "if=" + ntfs, "of=" + disk, "bs=512", "seek=%d" % parts[3][0], "conv=notrunc", stderr=subprocess.DEVNULL)
    os.unlink(esp); os.unlink(ntfs)
    return puid, parts[1]


def swap_fakeos(disk, efi, esp_start):
    run("mcopy", "-D", "o", "-i", "%s@@%d" % (disk, esp_start * 512), efi, "::/EFI/Microsoft/Boot/bootmgfw.efi")


def load_option(desc, dp):
    return struct.pack("<IH", 1, len(dp)) + desc.encode("utf-16-le") + b"\0\0" + dp


def make_nvram(work, out, puid, esp, stick_entry):
    """OVMF NVRAM: Boot0005 Windows Boot Manager first in BootOrder; stick_entry is the raw EFI_LOAD_OPTION OVMF made for the medium (Boot0001)."""
    hd = struct.pack("<BBHIQQ16sBB", 4, 1, 42, 1, esp[0], esp[1] - esp[0] + 1, uuid.UUID(puid).bytes_le, 2, 2)
    path = "\\EFI\\Microsoft\\Boot\\bootmgfw.efi".encode("utf-16-le") + b"\0\0"
    dp = hd + struct.pack("<BBH", 4, 4, 4 + len(path)) + path + bytes([0x7f, 0xff, 4, 0])
    j = {"version": 2, "variables": [
        {"name": "Boot0005", "guid": GLOBAL, "attr": 7, "data": load_option("Windows Boot Manager", dp).hex()},
        {"name": "Boot0001", "guid": GLOBAL, "attr": 7, "data": stick_entry.hex()},
        {"name": "BootOrder", "guid": GLOBAL, "attr": 7, "data": "05000100"}]}
    jf = os.path.join(work, "nvram.json")
    open(jf, "w").write(json.dumps(j))
    run("virt-fw-vars", "-i", VARS, "-o", out, "--set-json", jf, stderr=subprocess.DEVNULL)


def stick_entry():
    """The firmware's own entry for an NVMe device at PCI 00:02.0 (the first -device of the machine): PciRoot/Pci(2,0)/NVMe(1,0)."""
    dp = struct.pack("<BBHII", 2, 1, 12, 0x0A0341D0, 0) + struct.pack("<BBHBB", 1, 1, 6, 0, 2) + struct.pack("<BBHI8s", 3, 23, 16, 1, bytes(8)) + bytes([0x7f, 0xff, 4, 0])
    return load_option("UEFI QEMU NVMe Ctrl stick0 1", dp)


class Console:
    def __init__(self, sock):
        for _ in range(100):
            try:
                self.s = socket.socket(socket.AF_UNIX); self.s.connect(sock); break
            except OSError:
                time.sleep(0.2)
        self.s.setblocking(False)
        self.buf = b""

    def pump(self, t=0.3):
        end = time.time() + t
        while time.time() < end:
            try:
                d = self.s.recv(65536)
                if d: self.buf += d
            except BlockingIOError:
                time.sleep(0.05)

    @property
    def text(self):
        return re.sub(r"\x1b\[[0-9;?=]*[A-Za-z]", "", self.buf.decode("utf-8", "replace")).replace("\r", "")

    def wait(self, pat, timeout, since=0):
        end = time.time() + timeout
        while time.time() < end:
            self.pump(0.5)
            if re.search(pat, self.text[since:]):
                return True
        return False

    def send(self, s, delay=1.5):
        self.s.send(s.encode()); self.pump(delay)


def qemu(work, nvram, disks, log, sock, hostfwd=None):
    cmd = ["qemu-system-x86_64", "-machine", "q35", "-accel", "tcg", "-cpu", "Nehalem", "-m", "6144", "-smp", "4",
           "-drive", "if=pflash,format=raw,readonly=on,file=" + CODE, "-drive", "if=pflash,format=raw,file=" + nvram]
    for i, (path, snap) in enumerate(disks):
        cmd += ["-drive", "file=%s,format=raw,if=none,id=d%d%s" % (path, i, ",snapshot=on" if snap else ""), "-device", "nvme,drive=d%d,serial=disk%d" % (i, i)]
    cmd += ["-netdev", "user,id=n0" + (",hostfwd=tcp:127.0.0.1:%d-:22" % hostfwd if hostfwd else ""), "-device", "e1000,netdev=n0", "-display", "none",
            "-chardev", "socket,id=s0,path=%s,server=on,wait=off,logfile=%s" % (sock, log), "-serial", "chardev:s0", "-monitor", "none", "-no-reboot"]
    if os.path.exists(sock): os.unlink(sock)
    return subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
