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

## IAM policy for the instance role (proposal)

The role checked from a node allowed list, read, write and **delete** on the bucket and nothing else (listing all buckets and reading the bucket policy were denied). A cache needs no delete (use a bucket lifecycle rule for expiry), so trim it to:

    {"Version": "2012-10-17", "Statement": [
      {"Effect": "Allow", "Action": "s3:ListBucket", "Resource": "arn:aws:s3:::BUCKET"},
      {"Effect": "Allow", "Action": ["s3:GetObject", "s3:PutObject"], "Resource": "arn:aws:s3:::BUCKET/*"}]}

## Network: the tailnet path

The security group blocks TCP and ICMP between the nodes, but the nodes' tailscale connect directly over the VPC addresses (UDP is let through), so node-to-node cache traffic is direct and stays inside the VPC.
Every node reaches ubumeh only through a DERP relay (`relay "sfo"`): a home NAT with no inbound UDP. That relay is the throughput limit of the read-through (see below). Opening UDP 41641 inbound in the security group lets tailscale try a direct path;
that was not done. The fallback for a node without tailscale is the sparky-direct `ssh -R` tunnels above; sparky's upload to AWS measured 0.4 MB/s, so it is no better.

## Measurements

Three stock FreeBSD 15.2 nodes (m7i-flex.large, 2 vCPU, 8 GiB), commit 8d8bcf632bdd, `--config=freebsd-amd64`, cache B as above, Bazel 9.2.0 from pkg.

- **Link.** ubumeh to a cloud node over the tailnet through the relay: 0.35 to 0.6 MB/s for one stream, 10 MB in 12 s with 8 streams; the same blobs from sparky on the LAN take 0.17 s, so the home uplink and the relay, not the cache, bound a cold run. Tailnet and LAN to ubumeh from sparky are the same (14.5 MB of 150 blobs: 0.17 s LAN, 0.21 s tailnet).
- **Blob mix.** A cold C target pulls about 50,000 requests and 0.5 to 1 GB from the release cache: thousands of blobs of a few KB, and a handful of 77 to 115 MB ones. Per-request latency and the large blobs both matter; a timeout of 45 s per read failed the large ones (they count as misses and Bazel rebuilds), so the upstream read timeout is 300 s and the Bazel `--remote_timeout` 900 s.
- **First node, cold B (`//pkgs/archivers/bzip2:all`, 1 node).** 2602 s (43 min): about 10,000 requests and 540 MB fetched from the release cache, and about 6,000 actions that the release cache does not hold compiled locally and stored in B and the bucket.
- **Second node, warm B (same target, other output root, other node).** 730 s: 33,504 actions, 30,595 remote cache hits, 0 executed locally (Bazel's summary line), critical path 88 s. So output roots and nodes do share through B; what takes the time is moving 30,000 small blobs.
- **Second package (`lz4:all`, node 1, B warm for the shared base).** 2294 s (38 min): its own closure is in neither cache, so it compiles locally (about 16,000 actions did not hit anywhere over the whole session) and is stored in B and the bucket.
- **3 nodes, one chunk each** (`farmctl fanout --chunk 1 --no-sync`, `fanout_slots` 1, one task per node, B warm for what the earlier runs built): `brotli` 471 s on node 1, `libarchive` 7 s on node 2 (nothing to build for this ABI), `lzo2` 912 s on node 3; wall time for the three **933 s**. Run one after the other
  on a single node the same chunks would take 471 + 7 + 912 = 1390 s (a sum of the three single-node times, **not** a separate 1-node run): speed-up 1.5 at best, bounded by the longest chunk (912 s), so a fan-out of three chunks of unequal size cannot do better than that.
- **Counters of B for the whole session** (about 6 hours, several aborted runs): 278,302 local hits, 14,759 reads through to the release cache (754 MB), 16,862 not found anywhere (compiled locally), 76,126 local writes, 90,883 objects stored in the bucket, 2 bucket errors; 0 read errors after the timeout change. About 2.9 GB were served to the Bazel clients from B's disk; 0 bytes from the bucket (it was never needed to refill B).
- **1 node against 3 nodes** is therefore only the estimate above. Not measured: a repeat with a warm bucket and a wiped B, aarch64, four nodes (the fourth, `amd64-aws-4`, waits for its tailnet login).
