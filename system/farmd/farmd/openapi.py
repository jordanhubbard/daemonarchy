# SPDX-License-Identifier: BSD-2-Clause
"""OpenAPI 3.0 description of the v1 API, served at GET /v1/openapi.json. Compatibility: within v1 only additive changes
(new endpoints, optional request fields, new response fields); clients must ignore unknown fields. A breaking change
ships as /v2 beside /v1 for at least one release; capabilities.api_versions lists what a node serves."""
from . import API_VERSION, __version__

_ERR = {"description": "Error", "content": {"application/json": {"schema": {"$ref": "#/components/schemas/Error"}}}}
_BP = {"description": "Back-pressure: rejected, never silent. Retry-After header, utilization in the body",
       "headers": {"Retry-After": {"schema": {"type": "integer"}}},
       "content": {"application/json": {"schema": {"$ref": "#/components/schemas/Rejection"}}}}
_OK = {"description": "OK", "content": {"application/json": {"schema": {"type": "object"}}}}


def _op(summary, tag, auth=True, ok="200", body=False, extra=None):
    o = {"summary": summary, "tags": [tag], "responses": {ok: _OK, "default": _ERR}}
    if auth:
        o["security"] = [{"bearer": []}, {}]       # {} : open farms need no token
    if body:
        o["requestBody"] = {"content": {"application/json": {"schema": {"type": "object"}}}}
    o["responses"].update(extra or {})
    return o


_TID = [{"name": "id", "in": "path", "required": True, "schema": {"type": "string", "pattern": "^[0-9]{10}-[0-9a-f]{8}$"}}]

PATHS = {
    "/v1/health": {"get": _op("Liveness probe", "probe", auth=False)},
    "/v1/ready": {"get": _op("Readiness probe (503 while draining or stalled)", "probe", auth=False, extra={"503": _OK})},
    "/v1/openapi.json": {"get": _op("This document", "probe", auth=False)},
    "/v1/metrics": {"get": _op("Prometheus text metrics", "ops")},
    "/v1/capabilities": {"get": _op("Versions, features, kinds, resources, utilization", "discovery")},
    "/v1/status": {"get": _op("Utilization, accepting level, counts", "discovery")},
    "/v1/tasks": {"get": _op("List tasks", "tasks"),
                  "post": _op("Submit a task (idempotency_key or Idempotency-Key makes retries safe)", "tasks", ok="201", body=True,
                              extra={"429": _BP, "503": _BP})},
    "/v1/tasks/{id}": {"parameters": _TID, "get": _op("Get a task", "tasks"), "patch": _op("Update priority, labels, resources", "tasks", body=True),
                       "delete": _op("Delete a finished task", "tasks")},
    "/v1/tasks/{id}/cancel": {"parameters": _TID, "post": _op("Cancel a queued or running task", "tasks")},
    "/v1/tasks/{id}/heartbeat": {"parameters": _TID, "post": _op("Renew the task's lease", "tasks")},
    "/v1/tasks/{id}/logs": {"parameters": _TID, "get": _op("Combined stdout and stderr", "tasks")},
    "/v1/tasks/{id}/artifacts": {"parameters": _TID, "get": _op("List result files", "tasks")},
    "/v1/tasks/{id}/artifacts/{path}": {"parameters": _TID, "get": _op("Download a result file", "tasks")},
    "/v1/drain": {"post": _op("Stop accepting work; running tasks finish", "ops")},
    "/v1/undrain": {"post": _op("Resume accepting work", "ops")},
    "/v1/update": {"get": _op("Update state", "update")},
    "/v1/update/check": {"post": _op("Pull: check, verify (if configured) and install", "update")},
    "/v1/update/push": {"post": _op("Push a bundle (body = tar bytes; X-Farmd-Version, X-Farmd-Signature base64 optional)", "update")},
}


def spec():
    return {"openapi": "3.0.3", "info": {"title": "farmd", "version": "%d (farmd %s)" % (API_VERSION, __version__)},
            "paths": PATHS,
            "components": {"securitySchemes": {"bearer": {"type": "http", "scheme": "bearer"}},
                           "schemas": {"Error": {"type": "object", "properties": {"error": {"type": "string"}, "message": {"type": "string"}}},
                                       "Rejection": {"type": "object", "properties": {
                                           "error": {"enum": ["overloaded", "backlog_full", "draining"]}, "state": {"enum": ["rejected"]},
                                           "retry_after": {"type": "integer"}, "utilization": {"type": "object"},
                                           "thresholds": {"type": "object"}, "backlog": {"type": "object"}}}}}}
