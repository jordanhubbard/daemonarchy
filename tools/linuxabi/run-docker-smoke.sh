#!/bin/sh
# Live FreeBSD/Daemonarchy smoke harness for running official Linux Docker binaries
# and executing an Alpine Linux shell under FreeBSD Linuxulator.
#
# Usage:
#   SSH_HOST=tester@127.0.0.1 SSH_PORT=2229 SSH_ASKPASS=/path/to/askpass.sh \
#     DOCKER_BIN_DIR=/tmp/linuxabi-audit/docker/arm64/docker \
#     ALPINE_TARBALL=/tmp/linuxabi-audit/alpine/alpine-minirootfs-3.21.3-aarch64.tar.gz \
#     sh tools/linuxabi/run-docker-smoke.sh

set -eu

SSH_HOST=${SSH_HOST:?set SSH_HOST (e.g. tester@127.0.0.1)}
SSH_PORT=${SSH_PORT:-2222}
DOCKER_BIN_DIR=${DOCKER_BIN_DIR:?set DOCKER_BIN_DIR (directory containing docker, dockerd, containerd, runc, ...)}
ALPINE_TARBALL=${ALPINE_TARBALL:?set ALPINE_TARBALL (alpine-minirootfs-*.tar.gz)}
REMOTE_DIR=${REMOTE_DIR:-/tmp/daemonarchy-docker-smoke}

SSH_OPTS="-p $SSH_PORT -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
SCP_OPTS="-P $SSH_PORT -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
if [ -n "${SSH_ASKPASS:-}" ]; then
    export SSH_ASKPASS
    export SSH_ASKPASS_REQUIRE=force
    export DISPLAY=:0
    SSH_OPTS="$SSH_OPTS -o PreferredAuthentications=password,keyboard-interactive"
    SCP_OPTS="$SCP_OPTS -o PreferredAuthentications=password,keyboard-interactive"
fi

rsh() {
    # shellcheck disable=SC2086
    ssh $SSH_OPTS "$SSH_HOST" "$@"
}

echo "==> [0] Inspecting target FreeBSD/Daemonarchy host"
rsh "uname -a; kldstat; sysctl compat.linux 2>/dev/null || true; mkdir -p $REMOTE_DIR/bin $REMOTE_DIR/alpine"

echo "==> [1] Uploading static Linux Docker binaries and Alpine minirootfs"
# shellcheck disable=SC2086
scp $SCP_OPTS \
    "$DOCKER_BIN_DIR/docker" \
    "$DOCKER_BIN_DIR/dockerd" \
    "$DOCKER_BIN_DIR/containerd" \
    "$DOCKER_BIN_DIR/containerd-shim-runc-v2" \
    "$DOCKER_BIN_DIR/ctr" \
    "$DOCKER_BIN_DIR/runc" \
    "$DOCKER_BIN_DIR/docker-init" \
    "$DOCKER_BIN_DIR/docker-proxy" \
    "$SSH_HOST:$REMOTE_DIR/bin/"
# shellcheck disable=SC2086
scp $SCP_OPTS "$ALPINE_TARBALL" "$SSH_HOST:$REMOTE_DIR/alpine/rootfs.tar.gz"

echo "==> [2] Running staged Linuxulator + Docker + Alpine probes on guest"
rsh "REMOTE_DIR=$REMOTE_DIR sh -s" <<'GUEST_EOF'
set -u
SUDO="sudo -n"
if ! $SUDO true 2>/dev/null; then
    if [ -r /tmp/guest_pass ]; then
        SUDO="sh -c 'cat /tmp/guest_pass | sudo -S -p \"\" \"\$@\"' _"
    fi
fi

echo "--- Ensuring linux64, linprocfs, linsysfs, fdescfs, tmpfs, nullfs loaded and /proc /sys /sys/fs/cgroup mounted ---"
for mod in linux_common linux64 linprocfs linsysfs fdescfs tmpfs nullfs; do
    sudo -n kldload "$mod" 2>/dev/null || true
done
kldstat | grep -E 'linux|fdesc|tmpfs|nullfs' || true
sysctl compat.linux.osrelease 2>/dev/null || true

mount | grep -q ' on /proc ' || sudo -n mount -t linprocfs linprocfs /proc
mount | grep -q ' on /sys ' || sudo -n mount -t linsysfs linsysfs /sys
if [ -d /sys/fs/cgroup ] && ! mount | grep -q ' on /sys/fs/cgroup '; then
    sudo -n mount -t tmpfs cgroup2 /sys/fs/cgroup
    sudo -n sh -c '
        printf "cpu memory pids\n" >/sys/fs/cgroup/cgroup.controllers
        printf "cpu memory pids\n" >/sys/fs/cgroup/cgroup.subtree_control
        printf "" >/sys/fs/cgroup/cgroup.procs
        printf "populated 1\nfrozen 0\n" >/sys/fs/cgroup/cgroup.events
        printf "0\n" >/sys/fs/cgroup/cgroup.freeze
        printf "max 100000\n" >/sys/fs/cgroup/cpu.max
        printf "100\n" >/sys/fs/cgroup/cpu.weight
        printf "max\n" >/sys/fs/cgroup/memory.max
        printf "low 0\nhigh 0\nmax 0\noom 0\noom_kill 0\n" >/sys/fs/cgroup/memory.events
        printf "max\n" >/sys/fs/cgroup/pids.max
    '
fi

echo "--- Stage 1: Direct Linux ELF64 Alpine /bin/sh under Linuxulator ---"
rm -rf "$REMOTE_DIR/alpine/root"
mkdir -p "$REMOTE_DIR/alpine/root"
tar -xzf "$REMOTE_DIR/alpine/rootfs.tar.gz" -C "$REMOTE_DIR/alpine/root"
sudo -n chroot "$REMOTE_DIR/alpine/root" /bin/sh -c 'echo "STAGE1_OK: $(uname -srm) alpine=$(cat /etc/alpine-release) id=$(id -u)"' </dev/null || echo "STAGE1_FAIL=$?"

echo "--- Stage 2: Official static Linux Docker binaries (--version) ---"
chmod +x "$REMOTE_DIR/bin/"*
for b in docker dockerd containerd ctr runc docker-init; do
    printf "  %-16s: " "$b"
    "$REMOTE_DIR/bin/$b" --version 2>&1 | head -n 1 || true
done

echo "--- Stage 3: runc spec + runc run Alpine /bin/sh ---"
BUNDLE="$REMOTE_DIR/runc-bundle"
for pass in 1 2; do
    mount | awk -v p="$REMOTE_DIR/" 'index($3, p) == 1 {print $3}' | sort -r | while read -r mp; do
        sudo -n umount -f "$mp" 2>/dev/null || true
    done
done
sudo -n rm -rf "$BUNDLE" "$REMOTE_DIR/runc-state"
mkdir -p "$BUNDLE/rootfs"
tar -xzf "$REMOTE_DIR/alpine/rootfs.tar.gz" -C "$BUNDLE/rootfs"
(cd "$BUNDLE" && "$REMOTE_DIR/bin/runc" spec </dev/null 2>&1 || true)
if [ -f "$BUNDLE/config.json" ]; then
    python3 - "$BUNDLE/config.json" <<'PY'
import json, sys
p = sys.argv[1]
cfg = json.load(open(p))
cfg["process"]["terminal"] = False
cfg["process"]["args"] = ["/bin/sh", "-c", "echo RUNC_ALPINE_OK $(uname -srm) $(cat /etc/alpine-release)"]
json.dump(cfg, open(p, "w"), indent=2)
PY
    sudo -n "$REMOTE_DIR/bin/runc" --root "$REMOTE_DIR/runc-state" run -b "$BUNDLE" alpine-smoke </dev/null 2>&1 || echo "STAGE3_RUNC_EXIT=$?"
fi

echo "--- Stage 4: containerd + dockerd startup probe ---"
sudo -n pkill -9 -f "$REMOTE_DIR/bin/(dockerd|containerd)" 2>/dev/null || true
for pass in 1 2; do
    mount | awk -v p="$REMOTE_DIR/" 'index($3, p) == 1 {print $3}' | sort -r | while read -r mp; do
        sudo -n umount -f "$mp" 2>/dev/null || true
    done
done
sudo -n rm -rf "$REMOTE_DIR/docker-data" "$REMOTE_DIR/docker-exec" "$REMOTE_DIR/containerd-root" "$REMOTE_DIR/containerd-state"
mkdir -p "$REMOTE_DIR/docker-data" "$REMOTE_DIR/docker-exec" "$REMOTE_DIR/containerd-root" "$REMOTE_DIR/containerd-state"
sudo -n rm -f "$REMOTE_DIR/containerd.sock" "$REMOTE_DIR/docker.sock" "$REMOTE_DIR/dockerd.pid"
cat >"$REMOTE_DIR/containerd.toml" <<EOF
version = 2
root = "$REMOTE_DIR/containerd-root"
state = "$REMOTE_DIR/containerd-state"
disabled_plugins = ["io.containerd.grpc.v1.cri", "io.containerd.cri.v1.runtime", "io.containerd.cri.v1.images"]
[grpc]
  address = "$REMOTE_DIR/containerd.sock"
EOF
sudo -n sh -c "PATH=$REMOTE_DIR/bin:\$PATH $REMOTE_DIR/bin/containerd --config $REMOTE_DIR/containerd.toml </dev/null >$REMOTE_DIR/containerd.log 2>&1 & echo \$! >$REMOTE_DIR/containerd.pid"
sleep 2
echo "--- containerd.log ---"
head -n 40 "$REMOTE_DIR/containerd.log" || true

sudo -n sh -c "PATH=$REMOTE_DIR/bin:\$PATH $REMOTE_DIR/bin/dockerd \
  --data-root=$REMOTE_DIR/docker-data \
  --exec-root=$REMOTE_DIR/docker-exec \
  --pidfile=$REMOTE_DIR/dockerd.pid \
  --host=unix://$REMOTE_DIR/docker.sock \
  --containerd=$REMOTE_DIR/containerd.sock \
  --feature containerd-snapshotter=true \
  --storage-driver=native \
  --iptables=false --ip6tables=false --bridge=none \
  </dev/null >$REMOTE_DIR/dockerd.log 2>&1 & echo \$! >$REMOTE_DIR/dockerd.bg.pid"
sleep 3
echo "--- dockerd.log ---"
head -n 60 "$REMOTE_DIR/dockerd.log" || true

if [ -S "$REMOTE_DIR/docker.sock" ]; then
    echo "--- Stage 5: docker version + import + run Alpine /bin/sh (--net=none, --net=host, -i, -it PTY) ---"
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" version </dev/null 2>&1 || true
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" import "$REMOTE_DIR/alpine/rootfs.tar.gz" alpine:3.21 </dev/null 2>&1 || true
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" run --rm --net=none alpine:3.21 /bin/sh -c 'echo DOCKER_NET_NONE_OK uname=$(uname -srm) alpine=$(cat /etc/alpine-release) id=$(id)' </dev/null 2>&1
    echo "STAGE5_NET_NONE_EXIT=$?"
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" run --rm --net=host alpine:3.21 /bin/sh -c 'echo DOCKER_NET_HOST_OK uname=$(uname -srm) alpine=$(cat /etc/alpine-release)' </dev/null 2>&1
    echo "STAGE5_NET_HOST_EXIT=$?"
    printf 'echo DOCKER_PIPE_I_OK $((21*2)) $(cat /etc/alpine-release)\nexit 0\n' | \
      sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" run --rm -i --net=none alpine:3.21 /bin/sh 2>&1
    echo "STAGE5_PIPE_I_EXIT=$?"
    python3 - "$REMOTE_DIR/bin/docker" "unix://$REMOTE_DIR/docker.sock" <<'PY'
import os, pty, select, sys, time
docker_bin, host_url = sys.argv[1], sys.argv[2]
pid, fd = pty.fork()
if pid == 0:
    os.execvp("sudo", [
        "sudo", "-n", docker_bin, "-H", host_url,
        "run", "--rm", "-it", "--net=none", "alpine:3.21", "/bin/sh",
    ])
out, sent, deadline = b"", False, time.time() + 10
while time.time() < deadline:
    r, _, _ = select.select([fd], [], [], 0.3)
    if fd in r:
        try:
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            out += chunk
        except OSError:
            break
    if not sent and (b"#" in out or time.time() > deadline - 7):
        os.write(fd, b"echo DOCKER_PTY_IT_OK tty=$(tty) alpine=$(cat /etc/alpine-release) uname=$(uname -srm)\nexit 0\n")
        sent = True
_, st = os.waitpid(pid, 0)
print(out.decode("utf-8", "replace"))
print("STAGE5_PTY_IT_EXIT=%d" % os.waitstatus_to_exitcode(st))
PY
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" ps -a 2>&1 || true
    sudo -n "$REMOTE_DIR/bin/docker" -H "unix://$REMOTE_DIR/docker.sock" rmi alpine:3.21 2>&1 || true
else
    echo "STAGE5_SKIPPED: $REMOTE_DIR/docker.sock not created"
fi

# Clean up background daemons we started
for pf in "$REMOTE_DIR/dockerd.bg.pid" "$REMOTE_DIR/containerd.pid"; do
    if [ -f "$pf" ]; then
        sudo -n kill "$(cat "$pf")" 2>/dev/null || true
    fi
done
sudo -n pkill -9 -f "containerd-shim" 2>/dev/null || true
GUEST_EOF
