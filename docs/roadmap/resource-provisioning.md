# Data-driven provisioning of external resources (design)

- **Status:** deferred
- **State note:** design only; no spec loader or reconciler exists yet, build order below
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** none yet: this is the design; nothing in `system/farmd-cpp` reads a resource spec. The S3 sink it feeds is built (`s3_test`, `mesh_test`).
- **Method:** operator directive of 2026-12-23, after the object-store bucket and user for the mesh ledger were created by hand with a vendor CLI; written against `config_file.cpp` (JSON and Lua config), `fleet_job.cpp` (jobs with leases) and `mesh.cpp`.
- **Related:** [farm mesh](farm-mesh.md), [build farm](build-farm.md), [remote execution](remote-execution.md), [farm service](farm-service.md)

## Directive (operator, 2026-12-23)

No S3 provider, storage product or orchestration tool is wired into farmd's code or depends on its command line client. An S3 server is one
configurable back-end. Wherever third-party tools manage storage, or orchestration tools create farm workers, the user supplies a flexible,
data-driven format that says how to provision and manage the life cycle of the external resource.

## What the code knows and what the data says

| Code (farmd) | Data (the operator's spec) |
|---|---|
| speaks a protocol: S3 with SigV4, the farmd HTTP API | which server, bucket, region, credential files |
| runs a *life cycle verb* for a resource as a job, records the result, retries, resumes after a takeover | what each verb is: the argument vector of whatever tool does it, and how to read success |
| orders resources by what they need | what depends on what |
| hands a consumer the resource's *outputs* by name | which tool produced them and where the secrets live |

The S3 sink already follows the first row: it needs an endpoint, bucket, region and two key files, and it does not care whether they came from a
self-hosted server or a cloud. This design adds the other three rows so that creating the bucket, the user and the key files is also data.

## The spec

One file, JSON or Lua (the formats farmd already loads), `resources.{json,lua}`, found through `resources_file` in the farmd config. Lua lets a
spec compute values; the result is the same table.

```lua
return {
  -- A provider says how to run each life cycle verb with some tool. It is data: any tool that can be run with an argument vector fits.
  providers = {
    ["object-store-cli"] = {
      run_on = "local",                       -- local | worker:NAME | ssh:HOST | tag:TAG (a farmd worker with that tag)
      env = { TOOL_CONFIG_DIR = "{state}/tool" },
      verbs = {
        check   = { argv = { "{tool}", "stat", "{target}/{bucket}" }, ok_exit = { 0 }, absent_exit = { 1 } },
        create  = { argv = { "{tool}", "mb", "--ignore-existing", "{target}/{bucket}" } },
        destroy = { argv = { "{tool}", "rb", "--force", "{target}/{bucket}" }, guard = "confirm" },
      },
    },
  },

  -- A resource is a thing that should exist: what it is, who provisions it, with which parameters, and what it needs first.
  resources = {
    ckpt_store = {
      kind = "s3-bucket",
      provider = "object-store-cli",
      params = { tool = "/usr/local/bin/mc", target = "site", bucket = "farm-checkpoints" },
      needs = { "ckpt_user" },
      on_remove = "keep",                     -- keep | destroy: what removing it from the spec does
      outputs = {                             -- what consumers may refer to, by name
        endpoint = "https://store.example:9000", bucket = "{bucket}", region = "us-east-1",
        access_key_file = "{ckpt_user.access_key_file}", secret_key_file = "{ckpt_user.secret_key_file}",
      },
    },
    worker_pool = {
      kind = "farm-workers",
      provider = "orchestrator-cli",          -- another provider entry: terraform, a cloud CLI, an ssh bootstrap script...
      params = { count = 4, arch = "amd64", image = "..." },
      outputs = { seeds = "{join_endpoints}" }, -- endpoints a new worker gossips with; read back from the tool's output
    },
  },
}
```

And a consumer names the resource instead of repeating its settings:

```lua
mesh = { enabled = true, checkpoint = { resource = "ckpt_store" } }
```

## Rules

1. **Verbs are argument vectors, never shell strings.** Substitution is `{name}` inside an element and never splits or re-parses it, so a value
   cannot inject an argument. A spec that needs a shell says so by naming `sh` and `-c` itself.
2. **The verbs are fixed, the meaning is data.** `check`, `create`, `update`, `destroy`, `status`; a provider defines the ones it supports. Success is an
   exit code set, or a pattern on output (`ok_match`), or a JSON path on output; `absent_exit` separates "does not exist" from "cannot tell".
3. **Reconciling is idempotent.** For a resource: `check`; if absent, `create`; `check` again; then collect `outputs`. Rerunning does nothing
   when the check passes. Anything but a clean answer from `check` is "unknown" and is never turned into a `create`.
4. **Every step is a farmd job.** A step carries a key, a lease and a retry policy like any other job (`fleet_job.cpp`), so it runs on the worker
   that can, survives a worker dying, and is taken over by a peer through the mesh. The reconcile state (desired, observed, outputs, last verb, last
   error) is a ledger record next to the job records and goes to the same checkpoint sink.
5. **Dependencies order the work** (`needs`); a cycle is a spec error, a failed dependency blocks its dependents and says why.
6. **Secrets are references.** Outputs name files or environment variables; a verb receives them through `env` or an argument that names a path.
   The spec, the ledger and the logs never contain a secret value; a verb's output is scrubbed of any value read from a secret reference.
7. **Destroy is guarded.** `destroy` runs only for `on_remove = "destroy"` and a `guard` that is satisfied (`confirm` needs an operator's
   explicit command, `tag:NAME` needs the resource to carry the tag). Removing an entry from the spec never deletes by itself.
8. **Dry run first.** `farmctl resources plan` prints what each verb would run, with secrets masked, and changes nothing.
9. **Worker provisioning is the same shape.** A `farm-workers` resource's provider creates and removes workers; its `outputs` give the mesh a seed
   endpoint, and a new worker joins by gossip. Losing a worker is the mesh's job (takeover); replacing it is the resource's (`check` sees fewer
   than `count`, `create` adds one).

## What to build, in order

1. The spec loader and the substitution and output-reference rules, with unit tests (no tools run).
2. The reconciler as farmd jobs, tested with a stand-in provider (a shell script that keeps its state in a file) so a test needs no external product.
3. `resource = NAME` in `mesh.checkpoint`, resolving the endpoint, bucket, region and key files from outputs.
4. `farmctl resources plan | apply | status | destroy`, and a fleet page view.
5. Example specs for a self-hosted object store, a cloud object store and a worker pool, kept as data files, not code, and labelled examples.

## The object store is /usr/obj (operator, 2026-12-23)

What the old system kept in `/usr/obj` is always an S3 object store, even when it is managed on the same host. A stand-alone host runs a
light local S3 daemon; the question is what happens when more workers arrive. Direction, to be confirmed against the candidates on a worker:

1. **Everything speaks S3 and nothing else.** farmd, Bazel's cache and the Nix cache take an endpoint, bucket and key files (the sink already
   does). Which daemon serves them is a resource in the spec above, so the choice can change without touching code.
2. **No GPL-family software in the base path (operator, 2026-12-23).** The BSD projects do not want GPL software in the critical path of building
   base components, so the minimum footprint cannot depend on MinIO (AGPLv3) or Garage (AGPLv3). Those are allowed when the user asks for them
   or in a desktop configuration, as resources in the spec; the file server's MinIO stays what it is, a user-chosen store. The default is permissive:
   a small S3 store of our own in farmd (BSD-2, a directory of content-addressed objects behind the SigV4 and GET/PUT/DELETE/LIST that farmd already
   speaks as a client, seeded by the test server in `fake_s3.hpp`), which needs no other daemon on a stand-alone host; and for scale-out an
   Apache-2.0 daemon whose single-node mode is its cluster mode with one member (SeaweedFS is the candidate to try on FreeBSD), so growing is adding
   members. A daemon that is single-drive only and distributed only by a fresh deployment forces a copy later.
3. **Do not make the daemon federate.** The contents are content-addressed and rebuildable: a cache object is named by its digest and never
   changes. So a second store can start empty and be filled by read-through (ask the local store, then the peers' stores, then the builder) and
   write-back, and an S3-to-S3 mirror is always a valid migration. Federation is then a property of the client's list of stores, which farmd's
   member table can supply, and any S3 daemon can take part.
4. **Mutable state is the exception** (the mesh ledger, release records): one object per version, as the checkpoint sink already writes it, so
   a lagging or partitioned store cannot overwrite a newer record.

## Not decided

- Whether `update` is automatic when parameters change or always an explicit command.
- Drift reporting: how often `check` runs for resources that are already satisfied.
- The cloud runs planned for AWS and Azure need the Azure Blob protocol (not S3-compatible) as a second sink; the provisioning format is the same.
