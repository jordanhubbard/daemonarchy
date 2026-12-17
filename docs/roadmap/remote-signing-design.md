# Remote signing with keys off the build hosts (1.7 design)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals RELENG-170 and CACHE-001
- **Completion / archival evidence:** pending. This is a design written on 2026-12-17 after an operator direction. No signer, protocol or code exists and nothing was run.
- **Method:** the operator's requirement, plus the signing uses recorded in [the package shim contract](pkg-shim-contract.md) and the 1.6 key-window scripts. The mechanism and every choice below are proposals.

## Requirement (operator, 2026-12-17)

Signing keys must not be stored on the hosts that build. Build workers may be ephemeral, and they are distributed and parallel. The 1.6 key windows run on a named host (madmax) and are the interim mechanism; they do not fit that requirement for 1.7.

## Signing is decoupled from building (operator, 2026-12-17)

All builds generate purely unsigned artifacts. Developer testing and staging loops must work without any signing
machinery: no build or test target may need a key, a signer or a signed input. Signing is a separate, later release
step that takes finished artifact digests and returns signatures. Consequences to design for:

- Unsigned artifacts are the build outputs and the unit of caching and testing. A signature is metadata attached
  afterwards and never changes the bytes it covers (detached signatures, and signed catalogue entries that name
  digests).
- Tests that today consume a signed Secure Boot bundle, a signed catalogue or a signed feed need an unsigned or
  development-trust mode for local and staging runs, clearly marked so an unsigned artifact cannot be mistaken for
  a release. Which tests those are is not yet listed.
- Verification at install time still checks signatures for releases; a development trust root is a separate,
  explicit configuration and not a bypass.

Signing is the final step between staging and releasing to production (operator, 2026-12-17). At that point the
keys are either generated for the specific release or fetched from a central location. Both fit the proposal below:
the signer is invoked only for the release step, and which source supplies the keys (a per-release key, or a
central store) is a choice of the signer, not of any build or staging loop.

## What is signed

- The Secure Boot bundle, its signature and certificate.
- The package catalogue: in 1.7 a signed Nix `narinfo` set and cache index, which replaces the `pkg repo` catalogue.
- Release image checksums and the release manifest.

## Proposal

1. **A signer that holds the keys, separate from every worker.** Its form (a hardware token on the operator's machine, an HSM, or a cloud key service) is an open decision. Keys never move to a worker, and never appear in a worker's environment, logs or build inputs.
2. **Workers submit digests, never keys.** A worker sends the signer the digest and kind of an artifact and receives a detached signature. The worker proves its identity with a short-lived credential for that one build, not a stored secret.
3. **Signing depends on agreement between workers.** Builds are meant to be reproducible: an identical derivation produced byte-identical output on three FreeBSD workers in the [Nix trial](nix-freebsd-trial-20261217.md). The signer signs a digest only when independent workers reported it for the same derivation.
4. **The operator approves releases, not hosts.** A release manifest listing the artifact digests is what the operator approves. The signer signs only digests in an approved manifest, so a compromised worker cannot obtain a signature for anything else.
5. **Peers stay transport only.** Consumers of the [peer-to-peer caches](package-cache-design.md) verify signatures against public keys already trusted, so a peer cannot forge a package.

## Open decisions

- The signer technology, and where it lives.
- Whether Secure Boot (Authenticode) signing can be done by signing a digest remotely, or needs the key operation inside the signer.
- Key rotation and recovery with no copy on any build host.
- How the interim 1.6.x key windows are retired.

Rule that does not change: no agent reads, copies, prints or moves key material.
