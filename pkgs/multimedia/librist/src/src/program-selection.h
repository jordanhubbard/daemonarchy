/* librist. Copyright (c) 2024 SipRadius LLC. All right reserved.
 * Author: Richard Rawlins
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef PROGRAM_SELECTION_H
#define PROGRAM_SELECTION_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * VSF TR-06-4 Part 6 - RIST Transport Stream Program Selection (sender side).
 *
 * A RIST Receiver requests a subset of the programs/PIDs of an MPEG-TS via the
 * Main Profile Keep-Alive JSON "contentSelection" key. The sender (this code)
 * parses that request per peer, filters the transport stream so only the
 * requested content remains (replacing the rest with NULL packets), and relies
 * on the standard librist NULL Packet Deletion to reclaim the bandwidth while
 * preserving CBR timing (spec section 4.3).
 *
 * The peer_program_selection structure is opaque; callers interact only through
 * the functions below.
 */
struct peer_program_selection;

/**
 * @brief Initialize the (process-global) program selection subsystem.
 * @return 0 on success, -1 on failure.
 */
int program_selection_init(void);

/**
 * @brief Add or update the program selection for a peer from keepalive JSON.
 *
 * Parses the top-level "contentSelection" array and stores one entry per flow.
 * Supports requestedPrograms/blockedPrograms (program_number lists) and
 * requestedPIDs/blockedPIDs (decimal/hex single values and ranges, e.g.
 * "0x110-0x11F" or "100-200"), per spec section 4.2. Invalid items are ignored.
 *
 * @param peer_key Process-unique peer key (the peer pointer).
 * @param json_content NUL-terminated JSON string containing contentSelection.
 * @return 0 on success, -1 on failure.
 */
int program_selection_add_peer(uintptr_t peer_key, const char *json_content);

/**
 * @brief Remove and free the program selection for a peer (safe if absent).
 * @return 0 if removed, -1 if not found.
 */
int program_selection_remove_peer(uintptr_t peer_key);

/**
 * @brief Quick check whether a peer has an active program selection.
 */
bool program_selection_peer_has_selection(uintptr_t peer_key);

/**
 * @brief Number of peers currently carrying a program selection.
 */
int program_selection_get_peer_count(void);

/**
 * @brief Tear down the subsystem, freeing all per-peer selections.
 */
void program_selection_cleanup(void);

/**
 * @brief Log the current program selection state (debugging).
 */
void program_selection_debug_dump(void);

/**
 * @brief Filter+prepare a transport stream for a peer/flow (Part 6).
 *
 * Copies @p input_data to @p output_data, parses PSI (PAT/CAT/PMT, including
 * multi-packet sections) into the peer's PSI cache, and replaces every PID not
 * selected for the matching flow with a NULL packet. NULL Packet Deletion is
 * applied later by the caller via the standard librist NPD path.
 *
 * Flow matching: the contentSelection entry whose UDPPort equals @p udp_port is
 * used; if the peer has exactly one entry it is used regardless of port (the
 * common single-flow case). If no entry matches, the stream passes through
 * unchanged.
 *
 * @param udp_port Inner destination UDP port of the flow being sent (0 if n/a).
 * @return 0 on success, -1 on error.
 */
int filter_and_compress_for_peer(const uint8_t *input_data, size_t input_len,
                                uint8_t *output_data, size_t *output_len,
                                size_t max_output_len, uintptr_t peer_key,
                                uint16_t udp_port);

#ifdef __cplusplus
}
#endif

#endif /* PROGRAM_SELECTION_H */
