# SPDX-License-Identifier: BSD-2-Clause
"""farmd: a per-node task service for Daemonarchy (docs/roadmap/farm-service.md)."""
import os

__version__ = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "VERSION")).read().strip()
API_VERSION = 1
UPDATE_NAMESPACE = "farmd-update@daemonarchy"
