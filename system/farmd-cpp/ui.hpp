// SPDX-License-Identifier: BSD-2-Clause
// The monitoring pages: static HTML with vanilla JS, no external resources, embedded in the binaries.
#pragma once

namespace farmd {
const char* ui_node_page();   // served by farmd at /ui, reads that farmd's /v1 API
const char* ui_fleet_page();  // served by `farmctl fleet serve`, reads its own /api/fleet
const char* ui_worker_page(); // served by `farmctl fleet serve` at /worker/NAME, reads /api/fleet/worker/NAME
}  // namespace farmd
