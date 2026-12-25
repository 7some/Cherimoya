# SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
# SPDX-License-Identifier: GPL-3.0-or-later

"""Player-facing labels for release-binaries. Tags remain the updater's identity."""

import json
import os
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path


VERSION_FILE = Path(__file__).resolve().parents[2] / "VERSION"
VERSION_RE = re.compile(
    r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-rc([1-9][0-9]*))?$"
)


def api(path, *args):
    endpoint = f"repos/{os.environ['GITHUB_REPOSITORY']}/{path}"
    return json.loads(subprocess.check_output(["gh", "api", endpoint, *args]))


def read_version():
    try:
        version = VERSION_FILE.read_text(encoding="utf-8").strip()
    except OSError:
        return ""
    return version if VERSION_RE.fullmatch(version) else ""


def version_label(version):
    return f"Cherimoya {version}" if VERSION_RE.fullmatch(version) else ""


def build_label():
    number = os.environ["GITHUB_RUN_NUMBER"]
    if os.environ["GITHUB_EVENT_NAME"] != "workflow_dispatch":
        return "", ""
    if os.environ["PUBLISH_RELEASE"] == "false":
        return f"Test build {number}", ""
    ref = os.environ["GITHUB_REF"]
    if os.environ["PUBLISH_RELEASE"] != "true" or not (
            ref == "refs/heads/nx2" or ref.startswith("refs/heads/release/")):
        return "", ""

    if os.environ["NIGHTLY"] == "true":
        run = api(f"actions/runs/{os.environ['GITHUB_RUN_ID']}")
        started = datetime.strptime(run["created_at"], "%Y-%m-%dT%H:%M:%SZ")
        return (f"Nightly · {started.day} {started:%b %Y · %H:%M UTC}",
                f"{started:%Y-%m-%d %H:%M UTC}")

    if os.environ["NIGHTLY"] != "false":
        return "", ""
    version = read_version()
    if not version:
        print("::warning::VERSION is missing or invalid; keeping the original build identity",
              file=sys.stderr)
        return "", ""
    return version_label(version), ""


if __name__ == "__main__":
    try:
        label, built = build_label()
    except (KeyError, TypeError, ValueError, subprocess.CalledProcessError):
        print("::warning::No reliable build metadata; keeping the original identity", file=sys.stderr)
        label, built = "", ""
    print(f"label={label}")
    print(f"built={built}")
