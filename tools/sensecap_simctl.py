#!/usr/bin/env python3
"""CLI controller for the standalone SenseCAP Watcher macOS simulator."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = ROOT / "build"
APP_PATH = BUILD_DIR / "SenseCAPWatcherSimulator.app"
PROJECT_DIR = ROOT.parent / "SenseCAP_WatcherAI应用开发" / "source"
IDF_PATH = Path(os.environ.get("IDF_PATH", ROOT.parent / "共享框架" / "esp-idf-v6.0.2"))
IDF_PY = IDF_PATH / "tools" / "idf.py"
IDF_PYTHON = next(
    iter(sorted(Path.home().glob(".espressif/python_env/idf*_env/bin/python"))),
    Path(sys.executable),
)
IDF_PYTHON_ENV = IDF_PYTHON.parent.parent
QEMU_TOOL_ROOT = Path.home() / ".espressif" / "tools" / "qemu-xtensa"
RUNTIME_DIR = Path.home() / "Library" / "Application Support" / "SenseCAP Watcher Simulator"
QEMU_PID = RUNTIME_DIR / "qemu.pid"
QEMU_LOG = RUNTIME_DIR / "qemu.log"
SOCKET_PATH = Path(f"/tmp/sensecap-watcher-simulator-{os.getuid()}.sock")


def send(command: str) -> dict:
    if not SOCKET_PATH.exists():
        raise RuntimeError("Simulator is not running. Start the .app first.")
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.settimeout(3)
        client.connect(str(SOCKET_PATH))
        client.sendall((command + "\n").encode())
        data = client.recv(8192).decode().strip()
    if not data:
        raise RuntimeError("Simulator returned no response.")
    return json.loads(data)


def wait_for_socket(timeout: float = 5.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if SOCKET_PATH.exists():
            try:
                if send("ping").get("ok"):
                    return
            except (OSError, RuntimeError, json.JSONDecodeError):
                pass
        time.sleep(0.1)
    raise RuntimeError("Timed out waiting for the simulator app.")


def start_app() -> None:
    if not APP_PATH.exists():
        raise RuntimeError(
            f"App not found: {APP_PATH}\n"
            "Build it first with: cmake -S . -B build -G Ninja && cmake --build build"
        )
    if SOCKET_PATH.exists():
        try:
            result = send("ping")
            if result.get("ok"):
                print(json.dumps({"ok": True, "started": False, "reused": True}))
                return
        except (OSError, RuntimeError, json.JSONDecodeError):
            SOCKET_PATH.unlink(missing_ok=True)
    subprocess.run(["open", "-n", str(APP_PATH)], check=True)
    wait_for_socket()
    print(json.dumps({"ok": True, "started": True}, ensure_ascii=False))


def stop_app() -> None:
    if not SOCKET_PATH.exists():
        print(json.dumps({"ok": True, "stopped": False}))
        return
    print(json.dumps(send("shutdown"), ensure_ascii=False))


def pid_is_running() -> int | None:
    if not QEMU_PID.exists():
        return None
    try:
        pid = int(QEMU_PID.read_text().strip())
        os.kill(pid, 0)
        return pid
    except (ValueError, OSError):
        QEMU_PID.unlink(missing_ok=True)
        return None


def stop_process_group(pid: int) -> None:
    try:
        os.killpg(pid, signal.SIGTERM)
    except ProcessLookupError:
        return
    for _ in range(30):
        try:
            os.killpg(pid, 0)
        except ProcessLookupError:
            return
        time.sleep(0.1)
    try:
        os.killpg(pid, signal.SIGKILL)
    except ProcessLookupError:
        pass


def firmware_image(path: Path) -> Path:
    path = path.expanduser().resolve()
    if path.is_dir():
        candidate = path / "merged-binary.bin"
    elif path.suffix.lower() == ".elf":
        candidate = path.parent / "merged-binary.bin"
    else:
        candidate = path
    if not candidate.exists():
        raise RuntimeError(
            f"No QEMU flash image found at {candidate}. "
            "Pass source/build/merged-binary.bin or a build directory."
        )
    return candidate


def prepare_qemu_flash_image(image: Path) -> Path:
    size = image.stat().st_size
    supported_sizes = (2, 4, 8, 16)
    size_mb = size / (1024 * 1024)
    if size_mb in supported_sizes:
        return image
    if size > 16 * 1024 * 1024:
        raise RuntimeError(
            f"QEMU supports at most a 16MB flash image, but {image} is "
            f"{size_mb:.2f}MB."
        )
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    padded = RUNTIME_DIR / f"{image.stem}-qemu-16mb.bin"
    with image.open("rb") as source, padded.open("wb") as destination:
        shutil.copyfileobj(source, destination)
        destination.truncate(16 * 1024 * 1024)
    return padded


def ensure_qemu() -> None:
    if shutil.which("qemu-system-xtensa") is not None:
        return
    if list(QEMU_TOOL_ROOT.glob("*/qemu/bin/qemu-system-xtensa")):
        return
    if shutil.which("qemu-system-xtensa") is None:
        raise RuntimeError(
            "ESP32-S3 QEMU is not installed. Run:\n"
            "source ../共享框架/esp-idf-v6.0.2/export.sh\n"
            "python \"$IDF_PATH/tools/idf_tools.py\" install qemu-xtensa"
        )


def firmware_stop() -> None:
    pid = pid_is_running()
    if pid is not None:
        stop_process_group(pid)
    QEMU_PID.unlink(missing_ok=True)
    print(json.dumps({"ok": True, "firmware_running": False}))


def firmware_start(path: Path) -> None:
    ensure_qemu()
    image = prepare_qemu_flash_image(firmware_image(path))
    firmware_stop()
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    log = QEMU_LOG.open("wb")
    command = [
        str(IDF_PYTHON),
        str(IDF_PY),
        "-C",
        str(PROJECT_DIR),
        "-B",
        str(PROJECT_DIR / "build"),
        "qemu",
        "--flash-file",
        str(image),
    ]
    qemu_bins = sorted(QEMU_TOOL_ROOT.glob("*/qemu/bin"))
    environment = os.environ.copy()
    environment["PATH"] = (
        f"{IDF_PYTHON.parent}{os.pathsep}{environment.get('PATH', '')}"
    )
    if qemu_bins:
        environment["PATH"] = f"{qemu_bins[-1]}{os.pathsep}{environment.get('PATH', '')}"
    environment["IDF_PATH"] = str(IDF_PATH)
    environment["IDF_PYTHON_ENV_PATH"] = str(IDF_PYTHON_ENV)
    environment["ESP_IDF_VERSION"] = "6.0"
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=log,
        stderr=subprocess.STDOUT,
        start_new_session=True,
        env=environment,
    )
    QEMU_PID.write_text(str(process.pid))
    time.sleep(0.5)
    if process.poll() is not None:
        QEMU_PID.unlink(missing_ok=True)
        raise RuntimeError(f"QEMU exited early. See {QEMU_LOG}")
    print(json.dumps({"ok": True, "firmware_running": True, "pid": process.pid,
                      "image": str(image)}, ensure_ascii=False))


def list_assets() -> None:
    scenarios = sorted((ROOT / "assets" / "scenarios").glob("*.json"))
    print(json.dumps({
        "ok": True,
        "scenarios": [str(path.relative_to(ROOT)) for path in scenarios],
        "manifest": str(ROOT / "assets" / "manifest.json"),
    }, ensure_ascii=False, indent=2))


def stage_scenario(path: Path) -> Path:
    source = path.expanduser().resolve()
    if not source.exists():
        raise RuntimeError(f"Scenario not found: {source}")
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    staged = RUNTIME_DIR / f"scenario-{source.name}"
    shutil.copy2(source, staged)
    return staged


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="sensecap-simctl")
    subparsers = parser.add_subparsers(dest="command", required=True)

    subparsers.add_parser("start")
    subparsers.add_parser("stop")
    subparsers.add_parser("restart")
    subparsers.add_parser("status")
    subparsers.add_parser("refresh")
    screenshot = subparsers.add_parser("screenshot")
    screenshot.add_argument("path", type=Path)
    scenario = subparsers.add_parser("scenario")
    scenario_sub = scenario.add_subparsers(dest="scenario_command", required=True)
    scenario_load = scenario_sub.add_parser("load")
    scenario_load.add_argument("path", type=Path)
    scenario_sub.add_parser("list")

    firmware = subparsers.add_parser("firmware")
    firmware_sub = firmware.add_subparsers(dest="firmware_command", required=True)
    firmware_load = firmware_sub.add_parser("load")
    firmware_load.add_argument("path", type=Path)
    firmware_sub.add_parser("stop")
    firmware_start_parser = firmware_sub.add_parser("start")
    firmware_start_parser.add_argument("path", type=Path)
    firmware_refresh = firmware_sub.add_parser("refresh")
    firmware_refresh.add_argument("path", type=Path)

    return parser


def main() -> int:
    args = build_parser().parse_args()
    try:
        if args.command == "start":
            start_app()
        elif args.command == "stop":
            stop_app()
        elif args.command == "restart":
            stop_app()
            start_app()
        elif args.command == "status":
            result = send("status")
            result["firmware_process"] = pid_is_running()
            print(json.dumps(result, ensure_ascii=False, indent=2))
        elif args.command == "refresh":
            print(json.dumps(send("refresh"), ensure_ascii=False))
        elif args.command == "screenshot":
            RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
            staged = RUNTIME_DIR / f"screenshot-{args.path.name}"
            result = send(f"screenshot {staged}")
            if result.get("ok"):
                args.path.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(staged, args.path)
                result["path"] = str(args.path.resolve())
            print(json.dumps(result, ensure_ascii=False))
        elif args.command == "scenario":
            if args.scenario_command == "list":
                list_assets()
            else:
                staged = stage_scenario(args.path)
                print(json.dumps(
                    send(f"scenario {staged}"),
                    ensure_ascii=False,
                ))
        elif args.command == "firmware":
            if args.firmware_command == "stop":
                firmware_stop()
            elif args.firmware_command in ("load", "start"):
                image = firmware_image(args.path)
                print(json.dumps(
                    send(f"firmware-load {image}"), ensure_ascii=False,
                ))
                firmware_start(image)
            else:
                firmware_stop()
                image = firmware_image(args.path)
                print(json.dumps(
                    send(f"firmware-load {image}"), ensure_ascii=False,
                ))
                firmware_start(image)
        return 0
    except (OSError, RuntimeError, json.JSONDecodeError) as error:
        print(f"sensecap-simctl: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
