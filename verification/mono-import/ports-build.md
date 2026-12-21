# Ports slice 0: build machinery (ports-build)

Source: daemonarchy-ports main (shallow clone, 2,968 lines in bazel/ports.list), imported on an amd64 FreeBSD builder with
`monoimport.py import --repo daemonarchy-ports --slice build/fetch/slices/ports-build.json`: 507 files, rewrites: 2,962 index entries,
74 labels, 2 root-relative paths; 7 labels name ports not yet imported (expected until the batches land).

Check run (real): in the monorepo with the MODULE.bazel lines of this change, `bazel query @ports_hub//:sysutils_filemon_src` on
the builder (Bazel 9.3.3) resolved the hub and printed `@ports_hub//:sysutils_filemon_src`; the extension reads
`//build/ports:ports_index.json`. No port is built by this slice; per-batch equivalence runs follow with the batches.
