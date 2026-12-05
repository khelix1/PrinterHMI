#!/usr/bin/env python3
"""Run a named PrinterHMI check with its command, output and exit status."""

import argparse
from pathlib import Path
import shlex
import subprocess
import sys


def run(command, root):
    print(f"\n$ {shlex.join(command)}", flush=True)
    try:
        result = subprocess.run(command, cwd=root)
        status = result.returncode
        if status < 0:
            print(f"Terminated by signal {-status}", flush=True)
            status = 128 - status
    except OSError as error:
        print(error, file=sys.stderr)
        status = 127 if isinstance(error, FileNotFoundError) else 126
    print(f"Exit status: {status}", flush=True)
    return status


def main():
    host_audits = {
        "files": "files_load_worker_test.py",
        "devices": "devices_text_layout_test.py",
        "popup": "shared_popup_safety_test.py",
    }
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=[*host_audits, "version", "build"])
    parser.add_argument("--sanitize", action="store_true",
                        help="enable ASan/UBSan for a host audit")
    parser.add_argument("--lvgl-dir", type=Path, help="override LVGL sources for a host audit")
    args = parser.parse_args()

    root = Path(__file__).resolve().parents[2]
    if args.action in host_audits:
        command = [sys.executable, f"tools/audit/{host_audits[args.action]}"]
        if args.sanitize:
            command.append("--sanitize")
        if args.lvgl_dir is not None:
            command.extend(["--lvgl-dir", str(args.lvgl_dir.resolve())])
    else:
        if args.sanitize or args.lvgl_dir is not None:
            parser.error("--sanitize and --lvgl-dir require a host audit")
        script = "tools/audit/version_audit.sh" if args.action == "version" else "tools/build_idf6_hosted3.sh"
        command = ["bash", script]

    print(f"Checkout: {root}", flush=True)
    check_status = run(command, root)
    whitespace_status = run(["git", "diff", "--check"], root)
    return check_status or whitespace_status


if __name__ == "__main__":
    sys.exit(main())
