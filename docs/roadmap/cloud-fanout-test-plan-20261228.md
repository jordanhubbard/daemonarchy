# Cloud fan-out test plan (2026-12-28)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending; the first AWS run (three stock FreeBSD 15.2 nodes, 2026-12-29) is recorded in [fleet-runners](../fleet-runners.md#a-cloud-vm-you-were-handed-stock-freebsd-on-ec2-tested-2026-12-29); done when a cloud fan-out with a shared cache has a recorded speed-up

Operator request: AWS is paused until after the release, but the farm concept still needs a test on cloud FreeBSD instances: does fan-out buy real
parallelism, and can non-local machines host the benchmarks (the local hosts are shared between efforts). Short-lived, may burn the credits in days.
This page is research and a plan. **Nothing was created, listed or signed in to**; no credential was looked for; only public pages were read (all on
2026-12-28). "UNVERIFIED" marks what I could not confirm from a source. The mechanism is the existing one: provider specs are data
([fleet-runners](../fleet-runners.md), `fleet/runner-providers/`), no vendor code.

## 1. Providers

Prices are for about 8 vCPU / 16 GiB, on demand, per hour, from the pages cited (third-party aggregators where stated).

| # | Provider | FreeBSD image | CLI/API with a token | 8 vCPU/16 GiB per hour | Notes and limits |
|---|---|---|---|---|---|
| 1 | **AWS EC2** | Foundation/Percival AMIs, amd64 and arm64 (Graviton); flavours base, small, cloud-init; 14.x and 15.0 releases, SSM parameters such as `/aws/service/freebsd/amd64/base/ufs/15.0/RELEASE` ([list post](https://lists.freebsd.org/archives/freebsd-cloud/2026-January/000076.html), [status report](https://www.freebsd.org/status/report-2025-04-2025-06/ec2)); 15.0 on Marketplace ([listing](https://aws.amazon.com/marketplace/pp/prodview-vnapmjh56ncaw)) | `aws ec2 run-instances`; keys deprecated by AWS, login currently blocked (HTTP 400) | c7i.2xlarge 0.357, c7g.2xlarge 0.289 us-east-2 ([doit](https://www.doit.com/compute/spot/us-east-2/c7g.2xlarge), aggregator, not the AWS price list) | Free plan: eligible types for accounts after 2025-07-15 are t3.micro/small, t4g.micro/small, c7i-flex.large, m7i-flex.large ([AWS docs](https://docs.aws.amazon.com/AWSEC2/latest/UserGuide/ec2-free-tier-usage.html)), none has 8 vCPU. So 8-vCPU workers need a paid plan; whether credits carry over is UNVERIFIED. New-account vCPU quota UNVERIFIED (likely the next wall). Credits and plan: [AWS billing](https://docs.aws.amazon.com/awsaccountbilling/latest/aboutv2/free-tier-plans.html) ($100 + earnable $100, 6 months; the "183 days / $120" of the request differs, UNVERIFIED). Per-second billing for Linux: UNVERIFIED for FreeBSD AMIs. |
| 2 | **Vultr** | Stock "FreeBSD 15 x64" and "14 x64" ([page](https://www.vultr.com/servers/freebsd)); no aarch64 listed; own ISO upload exists | `vultr-cli`/REST with one bearer API key (`VULTR_API_KEY`); `POST /v2/instances` with `os_id`, `plan`, base64 `user_data` ([docs](https://docs.vultr.com/how-to-deploy-a-vultr-server-with-cloudinit-userdata.md)) | vhp-8c-16gb-amd/intel 0.132, 350 GB NVMe ([pricing](https://www.vultr.com/pricing/compute/)); CPU-optimized 0.219 | Simplest token model. Billing granularity, new-account instance limit, any signup credit, and whether FreeBSD honours `user_data` are UNVERIFIED. |
| 3 | **Hetzner Cloud** | No stock image. FreeBSD 15.0 RELEASE ISOs (amd64 and arm64) are attachable to all cloud users ([post](https://lists.freebsd.org/archives/freebsd-cloud/2025-December/000073.html)); install once on the console, snapshot, clone from the snapshot ([community recipe](https://github.com/paulc/hcloud-freebsd)) | `hcloud` with a per-project token (read/write) ([tutorial](https://community.hetzner.com/tutorials/howto-hcloud-cli)); `attach-iso`, `create-image --type snapshot` | CPX42 (8/16); price UNVERIFIED and in flux: monthly rose 2026-06-15 ([notice](https://docs.hetzner.com/general/infrastructure-and-availability/price-adjustment/), [report](https://northflank.com/blog/hetzner-cloud-server-price-increases)); aggregators disagree (0.08 to 0.25) | The one-time console install is manual typing (see operator rule). Server quota, ID check for new accounts: UNVERIFIED. |
| 4 | **Google Compute Engine** | Project `freebsd-org-cloud-dev`, family names `freebsd-15-0-amd64-ufs` style; the old `freebsd-15-0` family went stale ([bug 291354](https://bugs.freebsd.org/bugzilla/show_bug.cgi?id=291354)); arm64: UNVERIFIED | `gcloud` (browser login or service-account key: more steps) | not read (UNVERIFIED) | New-account CPU quota and free credit UNVERIFIED. |
| 5 | **DigitalOcean** | No FreeBSD stock image found; custom images are "Linux and Unix-like" ([docs](https://docs.digitalocean.com/products/images/custom-images/)) | `doctl`, token | Basic 0.14286, per-second from 2026-01-01, 60 s minimum ([pricing](https://www.digitalocean.com/pricing/droplets)) | FreeBSD custom-image support: UNVERIFIED. |
| 6 | **Oracle Cloud** | arm64 images appeared in 13.1, later disappeared ([2024 bug](https://lists.freebsd.org/archives/freebsd-arm/2024-January/003616.html)); custom qcow2 import works but needs UEFI and the A1 shape set ([notes](https://people.freebsd.org/~dch/posts/2022-03-26-building-custom-freebsd-images)); release tooling has OCI targets (2025-03) | `oci` CLI (API-key config file, many steps) | Always Free A1 is 4 OCPU/24 GiB in total: too small for fan-out; paid A1 price not read | Good for one aarch64 box, not for 8-16 workers. FreeBSD 15 on OCI UNVERIFIED. |
| 7 | **Azure** | Official images listed only to 13.0 ([docs](https://learn.microsoft.com/azure/virtual-machines/linux/freebsd-intro-on-azure)); no arm64 | `az` (login) | not read | Poor fit. |
| 8 | **Linode/Akamai** | Not officially supported; raw `.img.gz` upload, $0.10/GB-month ([docs](https://techdocs.akamai.com/cloud-computing/docs/upload-an-image), [guide](https://www.akamai.com/cloud/guides/install-freebsd-on-linode/)) | token | not read | Poor fit. |
| 9 | **Scaleway** | None; custom full-disk qcow2 via Object Storage snapshot import, unsupported by them ([tutorial](https://www.scaleway.com/en/docs/tutorials/create-openwrt-image-for-scaleway)) | token | not read | Poor fit. |
| 10 | **Equinix Metal** | Native FreeBSD support ended 2025-01-05; service shut down 2026-06-30 ([FAQ](https://docs.equinix.com/metal/eos-faq)) | n/a | n/a | Out. |

Not read: GCE/Azure/OCI/Scaleway/Linode prices, any provider's new-account quotas.

## 2. Can farmd (built for 16-CURRENT) run on stock cloud FreeBSD?

Evidence in this repository:

- Our own stock workers are stock FreeBSD images: `fleet/config.json` `vm.freebsd_version` is `15.2`, image `BASIC-CLOUDINIT-ufs`, then `pkg install` of `bazel9` and the profile packages
  (`.claude/skills/fleet-workers/SKILL.md`). The same cloud-init flavour exists on EC2. So a worker is "stock image + packages", not a special image.
- farmd links only libc, libc++, libm, libz and the in-tree OpenSSL on FreeBSD (`system/farmd-cpp/BUILD.bazel` `linkopts`/`select`); no Linux or Python helper.
- `docs/roadmap/farm-service.md` shows `os_release: 16.0-CURRENT` only as an example payload. I could not tell from the repo which running workers are 15.x or 16-CURRENT, and I cannot execute FreeBSD binaries on this Linux host, so **running a 16-built farmd on a stock 15.x is not tested**.
- General FreeBSD rule (from experience, not re-read today): binaries built on an older release run on newer; the reverse can fail on newer symbol versions in libc/libc++. A 16-CURRENT-sysroot farmd on 14.x/15.x is therefore a risk, not a promise.

Recommendation (least effort that works): **stock FreeBSD 15.x cloud-init image, with farmd and farmctl built for that ABI** and given to `farmctl fleet runner create --bindir DIR`
(the runner docs already say the bindir must match the runner's ABI). First instance doubles as the experiment: (1) copy the existing 16 farmd and run it; if it starts, use it;
(2) if not, build farmd there (`bazel build --config=freebsd //system/farmd-cpp:farmd` on the first worker, as the local VM workers do) and reuse that binary for all N.
Make the first worker a snapshot/image after setup (packages, bazel, farmd, source tree) and clone N from it, so the 10-minute `pkg` install is paid once.
A Daemonarchy-built cloud image (import as a custom image) is only needed if the stock path fails; it is per-provider work (AWS snapshot import, GCE tar.gz image, OCI qcow2) and not needed for a fan-out test.
Whether `base_set` for ABI freebsd16.0 builds correctly on a 15.x host: the local VM workers appear to do exactly that, UNVERIFIED for this run; check with one small target first.

## 3. Experiment design

- **Fleet:** 8 then 16 workers, 8 vCPU / 16 GiB / 100 GB each (world builds were seen to need more memory per job: 6 Bazel servers died on 12 GB, so use `--maxrun` 3-4 per worker; `farmctl fleet runner plan --abi amd64 --workload world` sets sizes). amd64 first; aarch64 (EC2 Graviton) later and never blocking.
- **Create:** `farmctl fleet runner create wN --provider SPEC --abi amd64 --cpus 8 --mem-gib 16 --disk-gb 100 --bindir DIR` (run `--dry-run` first, example below). Each is recorded in the inventory, so `delete` only destroys what it made, and `list` proves it is gone.
- **Control plane:** use a separate farm config containing only the cloud workers (`--farm-config fleet/farm.cloud.local.json`, untracked). `farmctl fanout` is client-driven (the controller talks to each worker), so workers need not reach each other or the LAN, and the 7 local workers and the cloud ones can be driven from the same controller for a hybrid run. Do not let cloud nodes gossip with the LAN mesh: the dynamic registry (PR #1266) would advertise public NAT addresses to local nodes. Give the cloud set their own seed (one of them) with `mesh.endpoint` set to the private address if all are in one provider network, or run mesh off for the test.
- **Workload 1 (now):** cold `//build/nix/world:base_set`, split by `farmctl fanout --config CLOUD.json --commit REF --targets targets.txt --abis amd64 --chunk N --retries 2 --report r.json` (targets from `farmctl farm targets`; whether its output feeds `--targets` unchanged is flagged unverified in docs/farm-usage.md, so check on a dry list). Results stay on the workers; the report carries per-chunk success and workers used.
- **Workload 2 (after release):** `make buildworld -j` vs cold Bazel on one 8-vCPU instance (and on 16 workers by fanout), same commit, same instance type: the benchmark platform use. Record wall time, CPU-seconds and peak memory from `farmctl scrape`.
- **Cache path (the 10.11.100.4:9200 cache is LAN-only; its S3 backend keys never leave ubumeh):**
  A. *Cold, local disk cache per worker* (`--disk_cache` on the instance): needs nothing, and is the honest "cold" number. Use for the baseline and the 1-vs-N speedup.
  B. *One ephemeral `bazel-remote` on a cloud coordinator instance with local disk and no S3*, shared by the N workers over the private network: shows fan-out with sharing, as the real farm does; cost one more instance. **Recommended for the fan-out run.**
  C. *Reverse ssh tunnel to the LAN cache* (`ssh -R`): possible, but the cache is unauthenticated, warm hits would hide compute, and the home uplink becomes the bottleneck. Not for this test.
  Never copy the bucket keys or a cache credential to a cloud node.
- **Speedup:** T(1 cloud worker, cold) and T(N cloud workers, cold) give the scaling curve; compare with the same commit on the existing local workers (sum of their `jobs`), report speedup per core-hour, and the unparallelizable tail (critical path) so we do not call a DAG limit a farm failure. Stop at N where adding workers stops helping.
- **Cost model** (USD 120, no tax, ignoring disk/transfer/idle setup): hours = 120 / price; per worker-hour that is
  Vultr 0.132: 909 worker-hours (16 workers for 56 h; 8 for 113 h); DigitalOcean 0.143: 840; EC2 c7g.2xlarge 0.289: 415 (16 for 26 h); EC2 c7i.2xlarge 0.357: 336 (16 for 21 h, 8 for 42 h). Budget about 1 hour per worker for setup unless cloned from a snapshot. A whole 16-worker experiment of 6 h (setup + 4 runs) costs about 13 (Vultr) to 34 (EC2 c7i) USD.

## 4. Security

- farmd on 7391 has no secrets on the node and, by the 2026-12-27 decision, no authentication on the trusted LAN. A cloud is not that LAN: restrict 7391 and ssh to the operator's address in the provider firewall/security group (one /32), or leave 7391 closed and use the existing ssh loopback tunnel (a runner with no `--farmd-url` gets `127.0.0.1:PORT` from 17391). Prefer the tunnel for the first run. If a node must listen publicly, enable the farmd token/TLS options in `docs/roadmap/farm-service.md` first.
- No signing keys, no S3 keys, no ubumeh cache credentials, no ssh private keys on cloud nodes; the provider API key stays on the operator's workstation (env var read by the CLI, never in a spec or `--var`). Use a throwaway ssh keypair for the instances.
- Delete everything at the end: `farmctl fleet runner delete` for each, then confirm in the provider console that no instance, snapshot, volume or IP is left; set a billing alert/budget before the first create.

## 5. Recommendation

Ranked for this test:

1. **Vultr first, now.** Only candidate with a stock FreeBSD 15 x64 image, one bearer API key, a plain CLI, an 8 vCPU/16 GiB plan at 0.132/h, and no browser login. Costs real money, not credits (UNVERIFIED whether any signup credit exists), but a 6-hour 16-worker run is about 13 USD.
2. **AWS EC2 after the release**, when login works: it has the credits, the best FreeBSD image program (incl. Graviton), cloud-init AMIs and fixed SSM names. Blockers to resolve first: login, 8-vCPU types are outside the free plan, vCPU quota. Same spec shape with `aws`; the id and ssh-info mapping is a few lines of JSON.
3. **Hetzner** if its price is acceptable: needs one manual console install, then snapshot clones.
4. GCE, then DigitalOcean/OCI (single aarch64 box). Azure, Linode, Scaleway: not worth it. Equinix Metal: gone.

One-time operator steps for Vultr: (1) create the account with a payment method (decide a spending cap; add a low balance alert); (2) in the console create an API key, set an access control list to the controller's address, and `export VULTR_API_KEY=...` in the shell that runs farmctl (never in a file in the repo); (3) install `vultr-cli`; (4) register a throwaway public ssh key and note its id (`vultr-cli ssh-key create`/`list`); (5) `vultr-cli os list` and note the id of FreeBSD 15 x64; (6) tell the agent: `os_id`, `ssh_key_id`, region. Everything after that (`--dry-run`, then real `create`) is the agent's, with the operator's go-ahead.

Spec: `fleet/runner-providers/vultr-freebsd.json` (data only). `farmctl fleet runner provider check` passes; the dry run of `runner create` prints these commands and changes nothing:

    vultr-cli instance create --region ewr --plan vhp-8c-16gb-amd --os OSID --host fan01 --label fan01 --ssh-keys KEYID --output json
    vultr-cli instance get fan01 --output json
    (wait for ssh, deploy farmd from --bindir, register, verify)

The `vultr-cli` flag names, its JSON field names (`id`, `main_ip`), `id_from`, the default user, and the real `create` output were NOT checked against a live account; the first real create must be of one instance and the spec corrected from `vultr-cli instance create --help` before 16 are made. The id from `create` is used for `get` and `delete`; the dry run shows the name because no id exists yet.

## Open questions for the operator

1. Is spending real money on Vultr (about 13-35 USD per experiment) acceptable now, or must this wait for AWS credits?
2. Is the AWS account allowed to move off the free plan (needed for 8 vCPU), and do credits survive that? Please check the Billing console.
3. Which controller runs the experiment (sparky/madmax, or the operator's workstation), and is the ssh-tunnel-only exposure acceptable for the first run?
4. Do we need aarch64 in the cloud test, or amd64 only (x86-first)?
5. Hetzner: acceptable to do the one manual console install to make a snapshot?
