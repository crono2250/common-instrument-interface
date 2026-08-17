import sys
import unittest
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))

from visa_smoke import SmokeFailure, run_smoke  # noqa: E402


class FakeInstrument:
    def __init__(self, identity="OpenAI,CII-ESP32,00000001,0.1.0"):
        self.identity = identity
        self.timeout = 0
        self.read_termination = ""
        self.write_termination = ""
        self.values = {
            "DATA:INT32 0": "-42",
            "DATA:UINT32 0": "123",
            "ANALOG:VALUE 0": "2.5",
        }

    def query(self, message):
        if message == "*IDN?":
            return self.identity + "\n"
        if message == "*OPC?":
            return "1\n"
        if message == "SYST:ERR?":
            return '0,"No error"\n'
        if message.endswith("? 0"):
            return self.values[message[:-3] + " 0"] + "\n"
        raise AssertionError(f"Unexpected query: {message}")

    def write(self, message):
        command, value = message.rsplit(",", 1)
        self.values[command] = value


class VisaSmokeTests(unittest.TestCase):
    def test_read_only_smoke(self):
        result = run_smoke(FakeInstrument())
        self.assertEqual("pass", result["status"])
        self.assertEqual("CII-ESP32", result["identity"][1])
        self.assertEqual(3, len(result["checks"]))

    def test_write_checks_restore_previous_values(self):
        instrument = FakeInstrument()
        before = dict(instrument.values)
        result = run_smoke(instrument, include_write_checks=True)
        self.assertEqual("pass", result["status"])
        self.assertEqual(before, instrument.values)
        self.assertEqual(7, len(result["checks"]))

    def test_identity_requires_four_non_empty_fields(self):
        with self.assertRaises(SmokeFailure):
            run_smoke(FakeInstrument("Vendor,Model,,Revision"))


if __name__ == "__main__":
    unittest.main()
