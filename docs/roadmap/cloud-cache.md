# Cloud cache for cloud fan-out (2026-12-29)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending; first measurement on three AWS FreeBSD 15.2 nodes below. Not done: a run with a warm bucket on a bigger target set, aarch64.
- **Code:** `farmctl cache proxy|serve` and `farmcache` (`system/farmd-cpp/cache_tools.cpp`, tests `cache_tools_test.cpp`), `s3_load_instance_role` (`s3.cpp`), units and rc script in `system/farmd-cpp/etc/`.

Cloud workers ([fleet-runners](../fleet-runners.md#a-cloud-vm-you-were-handed-stock-freebsd-on-ec2-tested-2026-12-29)) cannot reach the LAN cache. Every C/C++ target of the monorepo starts by building the
sysroot and the LLVM toolchain, which is about 36,000 actions; only a cache makes that bearable on 2 vCPU. This page records the cache layout that was built and tried, and what it measured.

## Layout

    ubumeh bazel-remote :9200 (S3 backed, unauthenticated, writable: the release cache)
          |  GET only (the cloud tool never sends anything else upstream)
    cloud cache B on the first cloud runner: `farmcache serve DIR 9300 TAILNET-IP --upstream http://UBUMEH:9200 --s3-bucket BUCKET`
          |  local directory -> bucket (instance role) -> ubumeh (read through; hits are kept in the directory and the bucket)
    every cloud runner: bazel --remote_cache=http://B:9300 --remote_upload_local_results

- **Bazel cannot chain caches**, so the workers talk only to B. B is the tiering: its directory first, the bucket next, the release cache last. A PUT from a worker goes to B's directory and the bucket, never to ubumeh.
  Unvetted cloud builds therefore cannot land in the release cache by construction of the tool; a worker that were given the ubumeh URL could still write there, so do not give it.
- **No bazel-remote on FreeBSD.** There is no `bazel-remote` package or Go toolchain on the 15.2 image; `farmcache` (one 230 KB binary, built with the base `c++` in 5 s: `c++ -std=c++17 -O2 -DFARMD_TLS -I. farmcache.cpp cache_tools.cpp http.cpp sha256.cpp tls.cpp s3.cpp json.cpp -o farmcache -lssl -lcrypto -lpthread`) is what runs. It speaks Bazel's HTTP cache protocol (`GET/HEAD/PUT /ac/<sha256>`, `/cas/<sha256>`, blobs checked against their name), `/_stats` shows counters. Supervised by `etc/rc.d/farmd_cache` (`daemon -r`).
- **Credentials.** The bucket is reached with the temporary credentials of the EC2 instance role (IMDSv2), fetched and renewed by the process; none is stored on a node. The nodes hold no ubumeh, signing or S3 key.
  The role was checked from a node: it can list, read, write **and delete** objects of the bucket; it cannot list buckets or read the bucket policy. (Delete is more than the cache needs; ask for list/get/put only.)
- **Network.** Intra-VPC traffic (172.31.0.0/20) is blocked by the security group (ping and TCP both), so the private addresses are unusable. The nodes are on the tailnet; B listens on its tailnet address and the other nodes read it there.
  Without a tailnet use the sparky-direct tunnels: `etc/farmd-cache-reverse@.service` (`ssh -R` from the controller to each node's loopback) and `farmd-cache-forward@.service` (`ssh -L` to a node's B), plus `etc/farmd-cache-proxy.service`, a **read-only** (GET/HEAD; PUT, POST, DELETE, PATCH answer 405) proxy of the release cache bound to the controller's loopback. Proven with curl: GET of a known blob 200 with the right bytes, PUT 405.
- **Read-only proxy.** `farmctl cache proxy UPSTREAM PORT [HOST]` is what to put in front of the release cache for any worker that must not write.

## Measurements

(see below; filled in from the runs)
