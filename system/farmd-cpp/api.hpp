// SPDX-License-Identifier: BSD-2-Clause
// Maps HTTP requests onto Farm operations (API v1). Only /v1/health, /v1/ready and /v1/openapi.json are unauthenticated.
#pragma once
#include "auth.hpp"
#include "farm.hpp"
#include "http.hpp"

namespace farmd {
Response handle_request(Farm& farm, Auth& auth, const Request& rq);
Json openapi_spec();
}  // namespace farmd
