# Part 6 - RIST Transport Stream Program Selection

VSF TR-06-4 Part 6:2024. A RIST **Receiver** asks the **Sender** to transmit
only a subset of the programs/PIDs in an MPEG-TS. The sender filters the stream
down to the requested content and lets the standard librist NULL Packet Deletion
reclaim the freed bandwidth, so a thin downstream link only carries what the
receiver actually wants while CBR timing is preserved.

Detail source: `src/program-selection.c` / `src/program-selection.h`.

## 1. Control plane - the request

The receiver expresses its request as a JSON object carried in the Main Profile
Keep-Alive JSON payload (and in the Advanced Profile keep-alive, CI=0x8000):

```json
{
  "contentSelection": [
    {
      "UDPPort": 5000,
      "DestinationIP": "239.0.0.1",
      "SourceIP": "10.0.0.2",
      "requestedPrograms": [1, 3],
      "blockedPrograms": [],
      "requestedPIDs": ["0x100", "0x110-0x11F"],
      "blockedPIDs": [256]
    }
  ]
}
```

- One array **entry per flow**. The entry is matched to an outgoing flow by
  `UDPPort` (the inner destination UDP port). If a peer carries exactly one
  entry it is applied to that peer's flow regardless of port (the common
  single-flow case); an entry with `UDPPort` 0 acts as a wildcard fallback.
- `requestedPrograms` / `blockedPrograms` are MPEG program numbers (1-65535).
- `requestedPIDs` / `blockedPIDs` accept decimal and hex values **and ranges**
  (`"100-200"`, `"0x110-0x11F"`). Invalid items are ignored per the spec.
- The J capability bit is advertised in the keep-alive so a peer can tell the
  far end supports the JSON payload.

The sender advertises support and applies a request only when the JSON actually
changes (to avoid re-parsing on every keep-alive). Untrusted input is bounded:
at most 64 KiB of JSON and at most 64 contentSelection entries per peer.

## 2. Data plane - the filter

For each peer/flow with a selection, every TS packet on the send path
(`send_filtered_data_to_peer` -> `filter_and_compress_for_peer`) is evaluated:

1. **Learn PSI.** PAT (PID 0), CAT (PID 1) and each PMT are parsed into a
   **per-peer** PSI cache. Sections that span multiple TS packets are
   reassembled before parsing. The cache maps program number -> PMT PID, PCR PID
   and elementary PIDs, and tracks EMM PIDs from the CAT.
2. **Decide inclusion** (`should_include_pid`), in order:
   - Mandatory PIDs always pass: PSI/SI (PID <= 0x1F), all PMT PIDs, all EMM PIDs.
   - An explicit `requestedPIDs` match passes; an explicit `blockedPIDs` match
     is dropped (even if the PID belongs to a requested program).
   - `requestedPrograms`: a PID belonging to a requested program passes;
     everything else is dropped.
   - Otherwise `blockedPrograms` drops PIDs of blocked programs.
   - If only specific PIDs were requested, everything else is dropped; with no
     program/PID requests (or only blocks) PIDs are included by default.
3. **Replace, don't remove.** Non-selected PIDs are overwritten in place with a
   standard NULL packet (PID 0x1FFF). The bandwidth is reclaimed later by the
   existing NULL Packet Deletion path, keeping packet counts and timing intact.

## 3. Concurrency

- A process-global registry maps peer -> selection; each peer entry has its own
  lock guarding its flow list and PSI cache.
- The per-packet hot path takes a lock-free fast path: when no peer anywhere has
  a selection (the overwhelmingly common case) the registry mutex is never
  touched.
- Peer teardown / removal drains any in-flight filter before freeing, so a
  selection can be replaced or removed concurrently with sending.

## 4. Public API

```c
/* include/librist/receiver.h */
RIST_API int rist_receiver_set_content_selection(struct rist_ctx *ctx,
                                                 struct rist_peer *peer,
                                                 const char *json_str);
```

Set on the receiver (pass `peer = NULL` to apply to all peers); the JSON is
carried to the sender in the keep-alive. The sender side is automatic - no
application calls are required to filter. Applications pass selection JSON
through the public receiver API; `ristreceiver` has no selection CLI option.

## 5. Tests

`test/rist/unit/program_selection_test.c` builds a synthetic MPTS (PAT + two
PMTs + elementary packets) and asserts program selection, PID ranges,
`blockedPIDs`, and the add/remove lifecycle through the public API.
