#!/usr/bin/env python3
"""Self-tests for the local palera1n live-validation harness."""

from __future__ import annotations

import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from palera1n_live_validation import Harness, StdioAdapter, Target


class HarnessCommandValidationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.harness = Harness(
            Target("target-udid", "0x1234"),
            "protected-udid",
            StdioAdapter(),
        )

    def test_accepts_explicit_target_udid_option(self) -> None:
        self.harness.validate_command(["/tmp/palera1n", "--udid", "target-udid", "-I"])
        self.harness.validate_command(["/tmp/palera1n", "--udid=target-udid", "-I"])

    def test_accepts_explicit_target_ecid_option(self) -> None:
        self.harness.validate_command(["/tmp/palera1n", "--ecid", "4660", "-I"])
        self.harness.validate_command(["/tmp/palera1n", "--ecid=0x1234", "-I"])

    def test_rejects_target_value_without_target_option(self) -> None:
        with self.assertRaisesRegex(ValueError, "missing --udid or --ecid"):
            self.harness.validate_command(["/tmp/palera1n", "-l", "target-udid"])

    def test_rejects_wrong_target_option(self) -> None:
        with self.assertRaisesRegex(ValueError, "--udid does not match"):
            self.harness.validate_command(["/tmp/palera1n", "--udid", "other-udid"])
        with self.assertRaisesRegex(ValueError, "--ecid does not match"):
            self.harness.validate_command(["/tmp/palera1n", "--ecid", "0x9999"])

    def test_rejects_protected_udid_anywhere(self) -> None:
        with self.assertRaisesRegex(ValueError, "protected SMServer"):
            self.harness.validate_command(["/tmp/palera1n", "--udid", "target-udid", "protected-udid"])


if __name__ == "__main__":
    unittest.main()
