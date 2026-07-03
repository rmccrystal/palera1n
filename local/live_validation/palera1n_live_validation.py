#!/usr/bin/env python3
"""Local operator harness for staged palera1n live validation."""

from __future__ import annotations

import argparse
import json
import os
import signal
import subprocess
import sys
from dataclasses import dataclass
from typing import Any


EVENT_TYPES = {
    "confirm_ready",
    "unplug_replug_target",
    "press_button_sequence",
    "waiting_for_device",
    "progress",
    "error",
    "abort",
}


@dataclass(frozen=True)
class Target:
    udid: str
    ecid: str

    @property
    def label(self) -> str:
        return f"JB/test target UDID {self.udid}, ECID {self.ecid}"


class AbortRequested(Exception):
    pass


class OperatorAdapter:
    def ask(self, event: dict[str, Any]) -> dict[str, Any]:
        raise NotImplementedError


class StdioAdapter(OperatorAdapter):
    def ask(self, event: dict[str, Any]) -> dict[str, Any]:
        print(event["prompt"], file=sys.stderr)
        answer = input("Type continue or abort: ").strip().lower()
        if answer == "continue":
            return {"status": "continue"}
        return {"status": "abort", "reason": "operator requested abort"}


class MacOSPopupAdapter(OperatorAdapter):
    def ask(self, event: dict[str, Any]) -> dict[str, Any]:
        script = """
        on run argv
          set promptText to item 1 of argv
          display dialog promptText buttons {"Abort", "Continue"} default button "Continue" cancel button "Abort" with title "palera1n live validation"
          return button returned of result
        end run
        """
        try:
            completed = subprocess.run(
                ["osascript", "-e", script, event["prompt"]],
                check=False,
                text=True,
                capture_output=True,
            )
        except OSError as exc:
            return {"status": "abort", "reason": f"popup adapter failed: {exc}"}
        if completed.returncode == 0 and completed.stdout.strip() == "Continue":
            return {"status": "continue"}
        reason = completed.stderr.strip() or "operator requested abort"
        return {"status": "abort", "reason": reason}


class Harness:
    def __init__(self, target: Target, protected_udid: str, adapter: OperatorAdapter) -> None:
        self.target = target
        self.protected_udid = protected_udid
        self.adapter = adapter
        self.child: subprocess.Popen[str] | None = None

    def emit(self, event_type: str, **payload: Any) -> dict[str, Any]:
        if event_type not in EVENT_TYPES:
            raise ValueError(f"unsupported event type: {event_type}")
        event = {
            "event": event_type,
            "target": {"udid": self.target.udid, "ecid": self.target.ecid},
            "protected_phone": {"udid": self.protected_udid, "instruction": "Do not touch this protected SMServer phone."},
            **payload,
        }
        print(json.dumps(event, sort_keys=True), flush=True)
        return event

    def prompt(self, event_type: str, message: str, **payload: Any) -> None:
        prompt = (
            f"{message}\n\n"
            f"Target: {self.target.label}\n"
            f"Protected SMServer phone UDID: {self.protected_udid}\n"
            "Do not touch the protected SMServer phone."
        )
        event = self.emit(event_type, message=message, prompt=prompt, **payload)
        response = self.adapter.ask(event)
        print(json.dumps({"response_to": event_type, **response}, sort_keys=True), flush=True)
        if response.get("status") != "continue":
            self.emit("abort", reason=response.get("reason", "operator requested abort"))
            raise AbortRequested(response.get("reason", "operator requested abort"))

    def validate_command(self, command: list[str]) -> None:
        command_text = "\0".join(command)
        if self.protected_udid in command_text:
            raise ValueError("command references the protected SMServer phone UDID")
        executable = os.path.basename(command[0]) if command else ""
        if "palera1n" in executable:
            has_target_udid = self._validate_target_option(command, "--udid", self.target.udid)
            has_target_ecid = self._validate_target_ecid_option(command)
            if not has_target_udid and not has_target_ecid:
                raise ValueError("palera1n command is missing --udid or --ecid for the configured target")

    def _validate_target_ecid_option(self, command: list[str]) -> bool:
        try:
            target_ecid = int(self.target.ecid, 0)
        except ValueError as exc:
            raise ValueError("configured target ECID is not a valid integer") from exc
        matches = False
        for ecid in self._option_values(command, "--ecid"):
            try:
                parsed = int(ecid, 0)
            except ValueError as exc:
                raise ValueError(f"palera1n --ecid value is invalid: {ecid}") from exc
            if parsed != target_ecid:
                raise ValueError("palera1n --ecid does not match the configured target")
            matches = True
        return matches

    def _validate_target_option(self, command: list[str], option: str, expected: str) -> bool:
        matches = False
        for value in self._option_values(command, option):
            if value != expected:
                raise ValueError(f"palera1n {option} does not match the configured target")
            matches = True
        return matches

    def _option_values(self, command: list[str], option: str) -> list[str]:
        values: list[str] = []
        for index, arg in enumerate(command):
            if arg == option:
                if index + 1 >= len(command):
                    raise ValueError(f"palera1n {option} is missing a value")
                values.append(command[index + 1])
            elif arg.startswith(f"{option}="):
                values.append(arg.split("=", 1)[1])
        return values

    def run_child(self, command: list[str]) -> int:
        self.validate_command(command)
        self.emit("progress", message="starting subprocess", command=command)
        self.child = subprocess.Popen(command, text=True)
        try:
            return self.child.wait()
        except KeyboardInterrupt as exc:
            self.terminate_child("operator interrupted subprocess")
            raise AbortRequested("operator interrupted subprocess") from exc
        finally:
            self.child = None

    def terminate_child(self, reason: str) -> None:
        child = self.child
        if child is None or child.poll() is not None:
            return
        child.terminate()
        try:
            child.wait(timeout=5)
            outcome = "terminated"
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
            outcome = "killed after terminate timeout"
        self.emit("abort", reason=reason, child_pid=child.pid, child_outcome=outcome)

    def run_plan(self, plan: list[dict[str, Any]]) -> int:
        for step in plan:
            event_type = step.get("event")
            message = step.get("message", event_type)
            command = step.get("command")
            if event_type not in EVENT_TYPES:
                self.emit("error", message=f"unsupported event type: {event_type}")
                return 2
            if event_type in {"confirm_ready", "unplug_replug_target", "press_button_sequence"}:
                payload = {key: value for key, value in step.items() if key not in {"event", "message", "command"}}
                self.prompt(event_type, message, **payload)
            else:
                self.emit(event_type, message=message)
            if command is not None:
                self.prompt("confirm_ready", f"Continue before running subprocess: {command}")
                rc = self.run_child(list(command))
                if rc != 0:
                    self.emit("error", message="subprocess failed", command=command, returncode=rc)
                    return rc
        return 0


def load_plan(path: str) -> list[dict[str, Any]]:
    with open(path, "r", encoding="utf-8") as plan_file:
        plan = json.load(plan_file)
    if not isinstance(plan, list):
        raise ValueError("plan must be a JSON array")
    return plan


def build_adapter(name: str) -> OperatorAdapter:
    if name == "macos-popup":
        return MacOSPopupAdapter()
    if name == "stdio":
        return StdioAdapter()
    raise ValueError(f"unknown adapter: {name}")


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target-udid", default=os.environ.get("PALERA1N_LIVE_TARGET_UDID"))
    parser.add_argument("--target-ecid", default=os.environ.get("PALERA1N_LIVE_TARGET_ECID"))
    parser.add_argument("--protected-udid", default=os.environ.get("PALERA1N_LIVE_PROTECTED_UDID"))
    parser.add_argument("--adapter", choices=["macos-popup", "stdio"], default="macos-popup")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--plan")
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    if not args.target_udid:
        print("--target-udid or PALERA1N_LIVE_TARGET_UDID is required", file=sys.stderr)
        return 2
    if not args.target_ecid:
        print("--target-ecid or PALERA1N_LIVE_TARGET_ECID is required", file=sys.stderr)
        return 2
    if not args.protected_udid:
        print("--protected-udid or PALERA1N_LIVE_PROTECTED_UDID is required", file=sys.stderr)
        return 2
    if args.target_udid == args.protected_udid:
        print("Refusing to target the protected SMServer phone UDID.", file=sys.stderr)
        return 2
    harness = Harness(Target(args.target_udid, args.target_ecid), args.protected_udid, build_adapter(args.adapter))

    def handle_signal(signum: int, _frame: Any) -> None:
        harness.terminate_child(f"received signal {signum}")
        raise AbortRequested(f"received signal {signum}")

    signal.signal(signal.SIGINT, handle_signal)
    signal.signal(signal.SIGTERM, handle_signal)
    try:
        if args.dry_run:
            return harness.run_plan(load_plan(os.path.join(os.path.dirname(__file__), "example_plan.json")))
        if not args.plan:
            print("--plan is required unless --dry-run is used", file=sys.stderr)
            return 2
        return harness.run_plan(load_plan(args.plan))
    except AbortRequested as exc:
        print(json.dumps({"event": "abort", "reason": str(exc)}, sort_keys=True), flush=True)
        return 130
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        harness.emit("error", message=str(exc))
        return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
