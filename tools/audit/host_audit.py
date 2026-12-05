"""Build support shared by the Files, Devices and popup host audits."""

import subprocess
import sys


def compile_lvgl_source(command):
    # LVGL's disabled shader backends emit lexical warnings in C11 mode.
    # Keep successful dependency compiles quiet, and show diagnostics if one fails.
    try:
        subprocess.run(command, check=True, capture_output=True, text=True)
    except subprocess.CalledProcessError as error:
        sys.stderr.write(error.stdout + error.stderr)
        raise


def sanitizer_flags(parser, args):
    if not args.sanitize:
        return []
    if args.lvgl_lib is not None:
        parser.error("--sanitize builds an instrumented LVGL archive; omit --lvgl-lib")
    return [
        "-g",
        "-fsanitize=address,undefined",
        "-fno-sanitize-recover=undefined",
        "-fno-omit-frame-pointer",
        "-fno-pie",
    ]
