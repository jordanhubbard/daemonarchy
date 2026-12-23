#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# First-boot check of the farm of one, installed by `installer-e2e.py install --firstboot-script`. Runs once at boot as an rc.d
# script and prints its results to the console (the serial log the e2e boot reads), ending with E2E-DONE. It uses a stand-in
# `bazel` so the make shim's job can finish on an image that has no Bazel.
# `make` is called as /usr/local/bin/make and pkg as /usr/bin/pkg: the e2e base set is made from a host that still has FreeBSD's own
# make (usr/bin) and pkg stub (usr/sbin), which come first on PATH; the 1.7 base has neither.
#
# PROVIDE: e2e_firstboot
# REQUIRE: farmd LOGIN
. /etc/rc.subr
name=e2e_firstboot
rcvar=e2e_firstboot_enable
start_cmd=e2e_run
stop_cmd=:
e2e_run() {
	exec >/dev/console 2>&1
	fail=0
	say() { echo "E2E: $*"; }
	chk() { d=$1; shift; if "$@" >/tmp/e2e.out 2>&1; then say "ok   $d"; else say "FAIL $d (rc=$?)"; sed 's/^/E2E:   /' /tmp/e2e.out | tail -8; fail=$((fail + 1)); fi; }
	sleep 3
	chk "service farmd status" service farmd status
	chk "socket /var/run/farmd/farmd.sock exists" test -S /var/run/farmd/farmd.sock
	chk "farmctl status over the socket (root)" farmctl status
	say "farmctl status: $(farmctl status 2>&1 | head -3 | tr '\n' ' ')"
	# make, as an ordinary user in wheel (the socket's group), through the farmd job: a stand-in bazel records who ran it
	pw useradd e2e -m -G wheel -s /bin/sh -c 'e2e user' >/dev/null 2>&1
	mkdir -p /usr/local/bin /tmp/e2e-ws
	printf '#!/bin/sh\necho "stand-in bazel as $(id -un) uid=$(id -u) in $(pwd): $*"\n' > /usr/local/bin/bazel
	chmod 0755 /usr/local/bin/bazel
	: > /tmp/e2e-ws/MODULE.bazel
	chmod 0755 /tmp/e2e-ws; chmod 0644 /tmp/e2e-ws/MODULE.bazel
	chk "make buildworld through farmd as e2e" su e2e -c '/usr/local/bin/make -C /tmp/e2e-ws buildworld'
	say "make output: $(cat /tmp/e2e.out | tr '\n' ' ')"
	chk "the make job exists on the farm (origin=make)" sh -c 'farmctl task list --label origin=make | grep -q .'
	chk "the make job ran as e2e, not root" sh -c '/usr/local/bin/make -C /tmp/e2e-ws attach 2>&1 | grep -q "as e2e"'
	# pkg: a root job through the dinst-pkg kind
	chk "daemonarchy-pkg gc (the pkg shim's binary) through farmd (dinst-pkg)" timeout 60 /usr/bin/daemonarchy-pkg gc
	say "pkg output: $(cat /tmp/e2e.out | head -5 | tr '\n' ' ')"
	sh -c 'farmctl task list' >/tmp/e2e.list 2>&1
	chk "pkg job in the farm" sh -c 'farmctl task list | grep -q dinst-pkg'
	say "tasks: $(farmctl task list 2>&1 | head -8 | tr '\n' '|')"
	say "E2E-DONE failures=$fail"
}
load_rc_config $name
: ${e2e_firstboot_enable:=NO}
run_rc_command "$1"
