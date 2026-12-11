#!/usr/local/bin/bash
# Real authenticated SSH on a separate, genuinely full 2 MiB tmpfs. Never fill
# the worker's root filesystem or relax pairing/attachment tracking.
set -euo pipefail
[[ $(uname -s) == FreeBSD && $EUID == 0 ]] || exit 1
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d /root/daemonarchy-debug-space.XXXXXX)
port=${DEBUG_SPACE_TEST_PORT:-23463}
mounted=NO
dbg=$work/remote-debug
cleanup() {
  local result=$?
  trap - EXIT
  rm -f "$work/fs/fill"
  [[ ! -x $dbg ]] || "$dbg" unpair >/dev/null 2>&1 || true
  if [[ $mounted == YES ]] && ! umount "$work/fs"; then
    echo 'FAIL: private full-state test mount is still busy; preserve its directory.' >&2
    exit 1
  fi
  rm -rf "$work"
  exit "$result"
}
trap cleanup EXIT
mkdir "$work/fs" "$work/public"
mount -t tmpfs -o size=2097152,mode=0700 tmpfs "$work/fs"
mounted=YES
sed -e "s|^state=.*|state=$work/fs/state|" \
    -e "s|^legacy=.*|legacy=$work/no-legacy|" \
    -e "s|^self=.*|self=$dbg|" \
    -e "s|^public_state=.*|public_state=$work/public/status|" \
    "$here/overlay/usr/local/libexec/daemonarchy-installer/remote-debug" >"$dbg"
cp "$here/overlay/usr/local/libexec/daemonarchy-installer/network-addresses" "$work/"
chmod 700 "$dbg"
ssh-keygen -q -t ed25519 -N '' -f "$work/client"
ssh-keygen -q -t ed25519 -N '' -f "$work/rejected"
"$dbg" _start "$port" >"$work/start"
# A retained console approval is the fixture's authorization, as in the lease
# tests. Original session tests separately exercise the actual pairing prompts.
read -r key_type key_body _ <"$work/client.pub"
touch "$work/fs/state/$(printf '%s %s' "$key_type" "$key_body" | sha256 -q).approved"
# Exercise a retained grant with no approval console: unknown keys must be
# refused immediately rather than enter the normal interactive pairing wait.
rm -f "$work/fs/state/console-approval"
python3.12 - "$work" "$port" <<'NATIVE'
from pathlib import Path
from contextlib import closing
import errno,hashlib,os,select,shlex,socket,stat,subprocess,sys,time
work=Path(sys.argv[1]);port=int(sys.argv[2]);fs=work/'fs';state=fs/'state';reserve=state/'.recovery-reserve'
assert fs.stat().st_dev!=work.stat().st_dev,'refuse to fill the worker filesystem'
v=os.statvfs(fs);assert 1024**2<=v.f_blocks*v.f_frsize<=3*1024**2
assert reserve.is_file() and not reserve.is_symlink() and reserve.stat().st_size==262144
assert stat.S_IMODE(reserve.stat().st_mode)==0o600
public=(state/'host_key.pub').read_text().split();known=work/'known_hosts';known.write_text('[127.0.0.1]:'+str(port)+' '+public[0]+' '+public[1]+'\n')
ssh=['/usr/bin/ssh','-n','-p',str(port),'-oIdentitiesOnly=yes','-oBatchMode=yes','-oStrictHostKeyChecking=yes','-oUserKnownHostsFile='+str(known),'-oLogLevel=ERROR','-oConnectTimeout=5']
def command(key,body):return ssh+['-i',str(work/key),'root@127.0.0.1',body]
def run(key,body):return subprocess.run(command(key,body),capture_output=True,timeout=30)
def fill():
 assert fs.stat().st_dev!=work.stat().st_dev
 v=os.statvfs(fs);assert v.f_blocks*v.f_frsize<=3*1024**2
 count=0
 with (fs/'fill').open('xb',buffering=0) as f:
  # A failed large tmpfs write can leave space for a small attachment marker.
  # Exhaust the remaining pages and final partial page before claiming full.
  for chunk in (65536,4096,1):
   while count<4*1024**2:
    try:written=f.write(bytes(chunk))
    except OSError as e:
     assert e.errno==errno.ENOSPC,e
     break
    assert written>0
    count+=written
   else:raise AssertionError('private filesystem did not reach ENOSPC')
 assert os.statvfs(fs).f_bavail==0,'private filesystem still has free blocks'
 return count
before=hashlib.sha256(reserve.read_bytes()).hexdigest();first_fill=fill()
r=run('rejected','touch '+shlex.quote(str(work/'unauthorized')))
assert r.returncode!=0 and not (work/'unauthorized').exists()
assert reserve.is_file() and hashlib.sha256(reserve.read_bytes()).hexdigest()==before
# The approved command frees only the fixture fill file. Inspect its live
# attachment marker while the actual SSH command is still running.
output=work/'approved.stdout';errors=work/'approved.stderr';output.touch()
with output.open('rb') as watched,output.open('wb') as out,errors.open('wb') as err,closing(select.kqueue()) as events:
 events.control([select.kevent(watched.fileno(),filter=select.KQ_FILTER_VNODE,flags=select.KQ_EV_ADD|select.KQ_EV_CLEAR,fflags=select.KQ_NOTE_WRITE)],0,0)
 body='printf SPACE_RECOVERY_OK; rm -f '+shlex.quote(str(fs/'fill'))+'; sleep 2'
 child=subprocess.Popen(command('client',body),stdout=out,stderr=err)
 try:
  end=time.monotonic()+20
  while output.read_bytes()!=b'SPACE_RECOVERY_OK':
   assert child.poll() is None,(child.returncode,errors.read_text())
   remaining=end-time.monotonic();assert remaining>0,'approved SSH recovery deadline'
   events.control(None,1,remaining)
  markers=list((state/'connected').iterdir());assert len(markers)==1
  heartbeat=int(markers[0].read_text());assert heartbeat>1;os.kill(heartbeat,0)
  assert not reserve.exists(),'recovery must release the owned reserve'
  assert child.wait(timeout=10)==0,errors.read_text()
 finally:
  if child.poll() is None:child.terminate();child.wait(timeout=5)
assert not list((state/'connected').iterdir()),'attachment marker survived disconnect'
r=run('client','true');assert r.returncode==0,r.stderr
assert reserve.is_file() and reserve.stat().st_size==262144,'healthy reconnect did not replenish reserve'
# A symlink is never recovery storage. Deny execution while full instead of
# unlinking/following it or running an untracked approved command.
reserve.unlink();sentinel=work/'must-survive';sentinel.write_bytes(b'preserve unrelated data')
reserve.symlink_to(sentinel);second_fill=fill()
r=run('client','touch '+shlex.quote(str(work/'untracked')))
assert r.returncode!=0 and not (work/'untracked').exists()
assert reserve.is_symlink() and sentinel.read_bytes()==b'preserve unrelated data'
(fs/'fill').unlink();reserve.unlink()
r=run('client','true');assert r.returncode==0,r.stderr
assert reserve.is_file() and reserve.stat().st_size==262144
r=subprocess.run([str(work/'remote-debug'),'unpair'],capture_output=True,timeout=30);assert r.returncode==0,r.stderr
r=run('client','true');assert r.returncode!=0
assert not state.exists(),'Unpair retained the grant'
print('PASS: real ENOSPC, unknown-key refusal, tracked approved SSH recovery, reserve replenishment, unsafe-reserve refusal and Unpair revocation')
print('private full-filesystem bytes:',first_fill,second_fill)
NATIVE
