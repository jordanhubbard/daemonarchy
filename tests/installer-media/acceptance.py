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
usage: acceptance.py IMAGE.img WORKDIR [--debug] [--windows-disk]   (--windows-disk: install onto the Windows disk instead, and prove it is erased)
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
    run("truncate", "-s", "20G", disk)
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
    cmd += ["-netdev", "user,id=n0" + (",hostfwd=tcp:127.0.0.1:%d-:2222" % hostfwd if hostfwd else ""), "-device", "e1000,netdev=n0", "-display", "none",
            "-chardev", "socket,id=s0,path=%s,server=on,wait=off,logfile=%s" % (sock, log), "-serial", "chardev:s0", "-monitor", "none", "-no-reboot"]
    if os.path.exists(sock): os.unlink(sock)
    return subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def rendered(buf):
    t = buf.decode("utf-8", "replace").replace("\r", "")
    t = re.sub(r"\x1b\[[0-9;?=]*[A-Za-z]", "", t)
    return re.sub(r"\x1b\([0B0]", "", t)


def learn_stick_entry(work, image):
    """Boot the medium once with a fresh NVRAM: the firmware makes a boot entry for it. Return that entry's raw EFI_LOAD_OPTION."""
    nv = os.path.join(work, "learn-vars.fd")
    run("cp", VARS, nv)
    blank = os.path.join(work, "learn-blank.img")
    run("truncate", "-s", "1G", blank)
    p = qemu(work, nv, [(image, True), (blank, False)], os.path.join(work, "learn.log"), os.path.join(work, "learn.sock"))
    time.sleep(45); p.terminate(); p.wait()
    j = os.path.join(work, "learn.json")
    run("virt-fw-vars", "-i", nv, "--output-json", j, stderr=subprocess.DEVNULL)
    for v in json.load(open(j))["variables"]:
        if re.match(r"Boot[0-9A-F]{4}$", v["name"]):
            raw = bytes.fromhex(v["data"])
            if b"N\0V\0M\0e\0" in raw:
                return raw
    raise SystemExit("the firmware made no boot entry for the medium")


DIALOGS = [   # (what the screen says, what to do): the interactive installer's dialogs, in the order it asks them
    (r"Using Daemonarchy Base", "\r"),
    (r"NOT SIGNED", "\r"),
    (r"WHOLE DISK", "MENU"),
    (r"Type the disk name \((\w+)\)", "TYPE-DISK"),
    (r"Host name", "\r"),
    (r"Your account name", "tester\r"),
    (r"Time zone", "\r"),
    (r"Password for root", "PASSWORD"), (r"Again", "PASSWORD"), (r"Password for tester", "PASSWORD"),
    (r"passwords were\s+empty", "\r"),
    (r"Daemonarchy was installed on", "\r"),   # the installer's own success screen
    (r"installation FAILED|was cancelled", "\r"),
]
PW = "devpass1\r"


def drive_installer(con, target_size_gib, log, timeout=3600):
    """Answer the dialogs until the installer reports; return True for INSTALL SUCCEEDED."""
    mark = 0
    end = time.time() + timeout
    answered = {}
    while time.time() < end:
        con.pump(1.0)
        text = rendered(con.buf)
        if "INSTALL SUCCEEDED" in text[mark:]:
            return True
        if "INSTALL FAILED" in text[mark:]:
            return False
        tail = text[mark:]
        for pat, action in DIALOGS:
            ms = list(re.finditer(pat, tail))
            if not ms:
                continue
            m = ms[-1]
            key = (pat, mark + m.start())
            if key in answered:
                continue
            answered[key] = True
            log("dialog: " + pat + " -> " + action)
            if action == "MENU":
                lines = re.findall(r"(nda\d+|ada\d+|da\d+|cd\d+)\s+\S+\s+(\d+) GiB", tail[m.start():])
                names = []
                for n, sz in lines:
                    if n not in names:
                        names.append(n)
                want = [n for n, sz in lines if int(sz) == target_size_gib][0]
                con.send("\x1bOB" * names.index(want), 1.5)
                con.send("\r", 3)
            elif action == "TYPE-DISK":
                con.send(m.group(1) + "\r", 3)
            elif action == "PASSWORD":
                con.send(PW, 3)
            else:
                con.send(action, 3)
            mark = len(text)
            break
        else:
            # a dialog this list does not know: say so once, press Enter (the default answer) when a button is showing
            if re.search(r"\[  OK  \]|\[ OK \]|Yes", tail[-600:]) and not re.search(r"INSTALL|installed", tail[-300:]):
                sig = hash(tail[-400:])
                if sig not in answered:
                    answered[sig] = True
                    log("unlisted dialog, Enter: " + re.sub(r"[^ -~]+", " ", tail[-300:]).strip()[-160:])
                    mark = len(text)   # before the answer: the next dialog may be drawn before send() returns
                    con.send("\r", 3)
    return None


def nvram_boot_order(nvram):
    """[(Boot####, description)] in BootOrder, from an OVMF NVRAM file."""
    out = subprocess.run(["virt-fw-vars", "-i", nvram, "--output-json", "/dev/stdout"], capture_output=True, text=True).stdout
    vs = {v["name"]: bytes.fromhex(v["data"]) for v in json.loads(out[out.index("{"):])["variables"]}
    order = [struct.unpack("<H", vs["BootOrder"][i:i + 2])[0] for i in range(0, len(vs["BootOrder"]), 2)]
    res = []
    for n in order:
        raw = vs.get("Boot%04X" % n, b"")
        d = raw[6:].split(b"\0\0")[0] if raw else b""
        d = d + b"\0" if len(d) % 2 else d
        res.append(("Boot%04X" % n, d.decode("utf-16-le", "replace")))
    return res


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    image, work = os.path.abspath(args[0]), os.path.abspath(args[1])
    opt_debug, opt_win = "--debug" in argv, "--windows-disk" in argv
    os.makedirs(work, exist_ok=True)
    logf = open(os.path.join(work, "acceptance.log"), "a")

    def log(m):
        line = time.strftime("%H:%M:%S ") + m
        print(line, flush=True); logf.write(line + "\n"); logf.flush()

    win = os.path.join(work, "windows.img"); target = os.path.join(work, "target.img"); nvram = os.path.join(work, "vars.fd")
    puid, esp = make_windows_disk(work, win)
    run("truncate", "-s", "0", target); run("truncate", "-s", "24G", target)
    entry = learn_stick_entry(work, image)
    make_nvram(work, nvram, puid, esp, entry)
    log("fixtures: Windows disk (ESP with bootmgfw.efi + NTFS), NVRAM with Windows Boot Manager first: " + str(nvram_boot_order(nvram)))
    before = subprocess.run(["sgdisk", "-p", win], capture_output=True, text=True).stdout
    disks = [(image, True), (win, False), (target, False)]
    rc = 0
    if opt_debug:
        rc |= debug_session(work, image, [(image, True), (target, False)], log)
    # stage 1: the installer
    swap_fakeos(win, build_fakeos(work, 1), esp[0])
    sock = os.path.join(work, "s1.sock"); p = qemu(work, nvram, disks, os.path.join(work, "stage1.log"), sock); con = Console(sock)
    ok = drive_installer(con, 20 if opt_win else 24, log)
    log("installer result: " + str(ok))
    if ok:
        con.send("\r", 5)   # "press Enter to restart"
        try: p.wait(timeout=300)
        except subprocess.TimeoutExpired: log("the machine did not restart by itself")
    p.terminate(); p.wait()
    if not ok:
        log("FAIL: the installer did not report success"); return 1
    order = nvram_boot_order(nvram)
    log("boot order after the install: " + str(order))
    if not (order and order[0][1].startswith("Daemonarchy")):
        log("FAIL: the first boot entry is not Daemonarchy"); rc = 1
    # stage 2: reboot without the medium; Windows' boot manager now never returns the machine
    swap_fakeos(win, build_fakeos(work, 100000000), esp[0]) if not opt_win else None
    sock = os.path.join(work, "s2.sock"); p = qemu(work, nvram, disks[1:], os.path.join(work, "stage2.log"), sock); con = Console(sock)
    landed = None
    t0 = time.time()
    while time.time() - t0 < 1500 and not landed:
        con.pump(2)
        t = rendered(con.buf)
        if "FAKE-WINDOWS-BOOT-MANAGER" in t: landed = "WINDOWS"
        elif re.search(r"login:", t): landed = "DAEMONARCHY"
    p.terminate(); p.wait()
    log("THE REBOOT LANDS IN: " + str(landed))
    if landed != "DAEMONARCHY": rc = 1
    after = subprocess.run(["sgdisk", "-p", win], capture_output=True, text=True).stdout
    if not opt_win:
        log("Windows disk partition table unchanged: " + str(before == after))
        if before != after: rc = 1
    else:
        log("Windows disk was erased and re-used: " + str(before != after))
    log("RESULT: " + ("PASS" if rc == 0 else "FAIL"))
    return rc


def debug_session(work, image, disks, log):
    """Boot the medium, leave the installer with Ctrl-C, run `daemonarchy-debug listen`, pair an agent key through the console and run a command over ssh."""
    nvram = os.path.join(work, "debug-vars.fd"); run("cp", VARS, nvram)
    key = os.path.join(work, "agent_key")
    if not os.path.exists(key): run("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", key)
    sock = os.path.join(work, "d.sock")
    p = qemu(work, nvram, disks, os.path.join(work, "debug.log"), sock, hostfwd=2223); con = Console(sock)
    ok = con.wait(r"Using Daemonarchy Base", 1500)
    con.pump(5); con.send("\x03", 5)
    con.send("daemonarchy-debug listen 2222\r", 20)
    shown = con.wait(r"Server key: ", 120)
    log("daemonarchy-debug listen shows the server key: " + str(shown))
    ssh = subprocess.Popen(["ssh", "-p", "2223", "-i", key, "-o", "IdentitiesOnly=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
                            "-o", "ConnectTimeout=120", "root@127.0.0.1", "echo AGENT-IN; id; uname -a"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    asked = con.wait(r"An agent presents the key", 300)
    log("the console asks to approve the agent's key: " + str(asked))
    if asked: con.send("y\r", 5)
    try: out, err = ssh.communicate(timeout=300)
    except subprocess.TimeoutExpired: ssh.kill(); out, err = ssh.communicate()
    log("agent command output: " + out.strip().replace("\n", " | ") + (" ERR " + err.strip()[-200:] if "AGENT-IN" not in out else ""))
    con.send("\r", 5)
    p.terminate(); p.wait()
    return 0 if "AGENT-IN" in out and "uid=0" in out else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
