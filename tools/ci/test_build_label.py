# SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
# SPDX-License-Identifier: GPL-3.0-or-later

import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from build_label import build_label, read_version, version_label


class BuildLabelTest(unittest.TestCase):
    def setUp(self):
        env = patch.dict(os.environ, GITHUB_RUN_NUMBER="710", GITHUB_RUN_ID="101",
                         GITHUB_EVENT_NAME="workflow_dispatch", GITHUB_REF="refs/heads/nx2",
                         PUBLISH_RELEASE="true", NIGHTLY="false")
        env.start()
        self.addCleanup(env.stop)
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.version_file = Path(self.dir.name) / "VERSION"
        file_patch = patch("build_label.VERSION_FILE", self.version_file)
        file_patch.start()
        self.addCleanup(file_patch.stop)
        self.write_version("1.0.0")

    def write_version(self, value):
        self.version_file.write_text(value, encoding="utf-8")

    @patch("build_label.api")
    def test_stable_title_uses_version(self, api):
        self.assertEqual(build_label(), ("Cherimoya 1.0.0", ""))
        self.write_version("1.0.1-rc2\n")
        self.assertEqual(build_label(), ("Cherimoya 1.0.1-rc2", ""))
        api.assert_not_called()

    def test_version_must_be_valid(self):
        for value in ("", "1.0", "01.0.0", "1.0.0-rc0", "1.0.0-rc", "v1.0.0", "1.0.0 night"):
            self.write_version(value)
            self.assertEqual(read_version(), "")
            self.assertEqual(version_label(value), "")
        self.assertEqual(version_label("0.1.0"), "Cherimoya 0.1.0")

    @patch("build_label.api")
    def test_invalid_or_missing_version_keeps_original_identity(self, api):
        for value in ("", "not-a-version"):
            self.write_version(value)
            self.assertEqual(build_label(), ("", ""))
        self.version_file.unlink()
        self.assertEqual(build_label(), ("", ""))
        api.assert_not_called()

    @patch("build_label.api")
    def test_release_branch_uses_version(self, api):
        os.environ.update(GITHUB_REF="refs/heads/release/1.0.1", GITHUB_RUN_NUMBER="800")
        self.write_version("1.0.1-rc1\n")
        self.assertEqual(build_label(), ("Cherimoya 1.0.1-rc1", ""))
        api.assert_not_called()

    @patch("build_label.api", return_value={"created_at": "2026-12-15T12:50:44Z"})
    def test_nightly_uses_run_creation_not_rolling_release(self, api):
        os.environ.update(NIGHTLY="true", GITHUB_RUN_NUMBER="709")
        self.assertEqual(build_label(), ("Nightly · 15 Dec 2026 · 12:50 UTC", "2026-12-15 12:50 UTC"))
        api.assert_called_once_with("actions/runs/101")

    @patch("build_label.api")
    def test_only_unpublished_manual_runs_are_testers(self, api):
        os.environ.update(PUBLISH_RELEASE="false", GITHUB_REF="refs/heads/test/fix")
        self.assertEqual(build_label(), ("Test build 710", ""))
        os.environ["NIGHTLY"] = "true"
        self.assertEqual(build_label(), ("Test build 710", ""))
        os.environ["PUBLISH_RELEASE"] = "true"
        self.assertEqual(build_label(), ("", ""))
        os.environ["PUBLISH_RELEASE"] = "false"
        for event in ("schedule", "push"):
            os.environ["GITHUB_EVENT_NAME"] = event
            self.assertEqual(build_label(), ("", ""))
        api.assert_not_called()


if __name__ == "__main__":
    unittest.main()
