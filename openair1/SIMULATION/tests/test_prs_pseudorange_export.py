#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CSSL-1.0

import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest

script = Path(__file__).resolve().parents[3] / "ci-scripts/scripts/verify-prs-pseudorange.py"
spec = importlib.util.spec_from_file_location("prs_validator", script)
validator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validator)


class ExportValidation(unittest.TestCase):
    def setUp(self):
        self.rows = [{**dict.fromkeys(validator.IDENTITY, "1"), "observation_id": str(i),
                      "trp_id": "0", "resource_id": "0", "antenna": "0", "status": "VALID",
                      "pseudorange_m": str(1000 + (10 * 299792458 / 61440000 if i > 20 else 0)),
                      "sample_rate": "61440000"} for i in range(1, 41)]
        self.args = SimpleNamespace(after_id=20, through_id=40, baseline_after_id=0,
                                    baseline_through_id=20, trp=0, resource=0, antenna=0,
                                    tail=20, delay_samples=10, tolerance_samples=.01)

    def test_delay_change(self):
        self.assertAlmostEqual(validator.verify(self.rows, self.args)["error_m"], 0)

    def test_invalid_fresh_result(self):
        self.rows[-1]["status"] = "NO_DETECTION"
        with self.assertRaises(ValueError):
            validator.verify(self.rows, self.args)

    def test_clock_change(self):
        for row in self.rows[20:]:
            row["clock_generation"] = "2"
        with self.assertRaises(ValueError):
            validator.verify(self.rows, self.args)

    def test_stale_history(self):
        self.args.after_id = 40
        with self.assertRaises(ValueError):
            validator.verify(self.rows, self.args)


if __name__ == "__main__":
    unittest.main()
