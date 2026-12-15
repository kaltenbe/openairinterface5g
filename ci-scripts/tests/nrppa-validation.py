import contextlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest


validator_path = Path(__file__).resolve().parents[1] / "yaml_files/5g_vrtsim_ul_tdoa_positioning/validate_nrppa.py"
spec = importlib.util.spec_from_file_location("validate_nrppa", validator_path)
validator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validator)


class TestTrpInformation(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.response = {
            "action": "stop", "state": "encoded", "pos_sibs": [],
            "transfers": [{"gnb_id": 0xe00, "state": "encoded", "nrppa_hex": "0007"}],
        }
        self.records = [
            f"trp information: updating gnbId: 0xe00 trpId: {trp} PRS sets: 0"
            for trp in range(1, 9)
        ]
        self.lmf_events = ["TRP information request", "trp information received"]
        self.gnb_events = [
            "Processing Received TRP Information Request",
            "Received TRP Information Response info from RRC",
        ]

    def validate(self):
        response = self.root / "response.json"
        lmf = self.root / "lmf.log"
        gnb = self.root / "gnb.log"
        response.write_text(json.dumps(self.response))
        lmf.write_text("\n".join(self.lmf_events + self.records))
        gnb.write_text("\n".join(self.gnb_events))
        with contextlib.redirect_stdout(io.StringIO()):
            validator.validate_trp_information(response, lmf, gnb)

    def test_complete_discovery(self):
        self.validate()

    def test_missing_trp(self):
        self.records.pop()
        with self.assertRaisesRegex(ValueError, "Expected TRPs"):
            self.validate()

    def test_duplicate_trp(self):
        self.records.append(self.records[0])
        with self.assertRaisesRegex(ValueError, "Expected TRPs"):
            self.validate()

    def test_wrong_gnb(self):
        self.records[0] = self.records[0].replace("0xe00", "0xe01")
        with self.assertRaisesRegex(ValueError, "Expected TRPs"):
            self.validate()

    def test_location_already_started(self):
        self.lmf_events.append("Received determine_location_post Request")
        with self.assertRaisesRegex(ValueError, "before TRP validation"):
            self.validate()

    def test_missing_wire_exchange(self):
        self.gnb_events.pop()
        with self.assertRaisesRegex(ValueError, "Missing gNB discovery event"):
            self.validate()

    def test_control_sent(self):
        self.response["state"] = "amf_transfer_initiated"
        with self.assertRaisesRegex(ValueError, "Unexpected TRP discovery response"):
            self.validate()

    def test_empty_pdu(self):
        self.response["transfers"][0]["nrppa_hex"] = ""
        with self.assertRaisesRegex(ValueError, "encoded dry-run PDU"):
            self.validate()


class TestAssistanceInformation(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.response = {
            "action": "start", "state": "amf_transfer_initiated",
            "transfers": [{"gnb_id": 3584, "state": "amf_transfer_initiated", "nrppa_hex": "0007"}],
            "pos_sibs": [
                {"type": kind, "payload_hex": "01", "wrapped_hex": "02"}
                for kind in ("posSibType6-1", "posSibType6-2")
            ],
        }

    def validate(self):
        path = Path(self.directory.name) / "response.json"
        path.write_text(json.dumps(self.response))
        with contextlib.redirect_stdout(io.StringIO()):
            validator.validate_assistance_information(path)

    def test_accepted_transfer(self):
        self.validate()

    def test_dry_run(self):
        self.response["state"] = "encoded"
        with self.assertRaisesRegex(ValueError, "not accepted"):
            self.validate()

    def test_failed_transfer(self):
        self.response["transfers"][0]["state"] = "failed"
        with self.assertRaisesRegex(ValueError, "transfer failed"):
            self.validate()

    def test_wrong_target(self):
        self.response["transfers"][0]["gnb_id"] = 17
        with self.assertRaisesRegex(ValueError, "gNB 0xe00"):
            self.validate()

    def test_missing_sib(self):
        self.response["pos_sibs"].pop()
        with self.assertRaisesRegex(ValueError, "both positioning SIBs"):
            self.validate()

    def test_empty_wrapper(self):
        self.response["pos_sibs"][0]["wrapped_hex"] = ""
        with self.assertRaisesRegex(ValueError, "no encoded payload or wrapper"):
            self.validate()


if __name__ == "__main__":
    unittest.main()
