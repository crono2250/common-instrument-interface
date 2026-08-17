#!/usr/bin/env python3
"""Run a repeatable VISA smoke test against the CII VXI-11 endpoint.

PyVISA is imported only by the command-line entry point.  This keeps the test
logic unit-testable on CI without installing a VISA implementation.
"""

from __future__ import annotations

import argparse
import json
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Protocol


DEFAULT_RESOURCE = "TCPIP0::cii-esp32.local::inst0::INSTR"


class VisaInstrument(Protocol):
    timeout: int
    read_termination: str
    write_termination: str

    def query(self, message: str) -> str: ...

    def write(self, message: str) -> Any: ...


class SmokeFailure(RuntimeError):
    """A response did not meet the interoperability contract."""


def _clean(value: str) -> str:
    return value.strip(" \t\r\n")


def _check_idn(value: str) -> list[str]:
    fields = [_clean(field) for field in value.split(",")]
    if len(fields) != 4 or any(not field for field in fields):
        raise SmokeFailure("*IDN? must return four non-empty comma-separated fields")
    return fields


def _query(instrument: VisaInstrument, command: str) -> str:
    return _clean(instrument.query(command))


def _expect(instrument: VisaInstrument, command: str, expected: str) -> str:
    actual = _query(instrument, command)
    if actual != expected:
        raise SmokeFailure(f"{command} returned {actual!r}; expected {expected!r}")
    return actual


def _error_code(response: str) -> int:
    try:
        return int(response.split(",", 1)[0].strip())
    except ValueError as exc:
        raise SmokeFailure(f"Malformed SYST:ERR? response: {response!r}") from exc


def run_smoke(instrument: VisaInstrument, include_write_checks: bool = False) -> dict[str, Any]:
    """Exercise read-only queries and optional self-restoring data-register writes."""

    checks: list[dict[str, Any]] = []
    idn = _check_idn(_query(instrument, "*IDN?"))
    checks.append({"name": "identity", "status": "pass", "fields": idn})

    opc = _expect(instrument, "*OPC?", "1")
    checks.append({"name": "operation-complete", "status": "pass", "response": opc})

    initial_error = _query(instrument, "SYST:ERR?")
    if _error_code(initial_error) != 0:
        raise SmokeFailure(f"Instrument reported an initial SCPI error: {initial_error}")
    checks.append({"name": "initial-error-queue", "status": "pass", "response": initial_error})

    if include_write_checks:
        registers = [
            ("DATA:INT32", "0", "-2147483648"),
            ("DATA:UINT32", "0", "4294967295"),
            ("ANALOG:VALUE", "0", "1.25"),
        ]
        for command, channel, test_value in registers:
            query = f"{command}? {channel}"
            previous = _query(instrument, query)
            try:
                instrument.write(f"{command} {channel},{test_value}")
                actual = _query(instrument, query)
                if actual != test_value:
                    raise SmokeFailure(
                        f"{query} returned {actual!r} after writing {test_value!r}"
                    )
            finally:
                instrument.write(f"{command} {channel},{previous}")
            checks.append(
                {
                    "name": command.lower().replace(":", "-"),
                    "status": "pass",
                    "written": test_value,
                    "restored": previous,
                }
            )

        final_error = _query(instrument, "SYST:ERR?")
        if _error_code(final_error) != 0:
            raise SmokeFailure(f"Instrument reported a final SCPI error: {final_error}")
        checks.append({"name": "final-error-queue", "status": "pass", "response": final_error})

    return {"status": "pass", "identity": idn, "checks": checks}


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Run NI-VISA, Keysight VISA, or another PyVISA-backed VXI-11 smoke test."
    )
    parser.add_argument("--resource", default=DEFAULT_RESOURCE, help="VISA resource descriptor")
    parser.add_argument(
        "--backend",
        default=None,
        help="Optional PyVISA backend, for example @py. Omit for installed NI/Keysight VISA.",
    )
    parser.add_argument("--timeout-ms", type=int, default=5000)
    parser.add_argument(
        "--write-checks",
        action="store_true",
        help="Temporarily exercise and restore DATA/ANALOG sample registers.",
    )
    parser.add_argument("--json-out", type=Path, help="Write machine-readable evidence to this path")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    evidence: dict[str, Any] = {
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "resource": args.resource,
        "backend": args.backend or "system VISA",
        "write_checks": args.write_checks,
    }

    try:
        import pyvisa  # type: ignore[import-not-found]

        manager = pyvisa.ResourceManager(args.backend) if args.backend else pyvisa.ResourceManager()
        evidence["pyvisa_version"] = pyvisa.__version__
        evidence["visa_library"] = str(manager.visalib)
        with manager.open_resource(args.resource) as instrument:
            instrument.timeout = args.timeout_ms
            instrument.read_termination = "\n"
            instrument.write_termination = "\n"
            evidence.update(run_smoke(instrument, args.write_checks))
    except Exception as exc:  # The CLI must preserve vendor/backend errors as evidence.
        evidence.update({"status": "fail", "error": f"{type(exc).__name__}: {exc}"})

    rendered = json.dumps(evidence, ensure_ascii=False, indent=2)
    print(rendered)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered + "\n", encoding="utf-8")
    return 0 if evidence["status"] == "pass" else 1


if __name__ == "__main__":
    sys.exit(main())
