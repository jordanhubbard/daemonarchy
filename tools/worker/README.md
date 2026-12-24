# worker (legacy remote build worker)

`daemonarchy-worker`, `daemonarchy-remote`, the rc.d service and the sample recipes: the WORKER-001 remote worker written
for the 1.4/1.5 era (design: [remote-worker](../../docs/remote-worker.md); record: [testing-remote-worker-20261028](../../docs/testing-remote-worker-20261028.md)).
It is shell, installs with `sh tools/worker/install.sh` (honours `DESTDIR`; enables nothing) and is tested by
`tests/remote-worker.sh`.

The 1.7 farm does not use it: builds are submitted to `farmd` ([system/farmd-cpp](../../system/farmd-cpp/README.md)).
Whether this directory is removed at the 1.7 cut-over is not decided in `build/cutover/retire-at-cutover.tsv`
(it is not listed there; unverified whether that is intended). Do not extend it.
