#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Frida TSF diagnostic runner -- CI E2E ONLY, never part of the product.

Attaches to an already-started Notepad/WordPad test process and traces TSF
activation / key dispatch inside that PID (see frida_tsf_trace.js). Fail-open:
any error is logged and exits non-zero; the E2E script treats that as a
diagnostic warning, never as a typing PASS/FAIL.
"""
import argparse
import os
import datetime
import pathlib
import sys
import threading


def stamp() -> str:
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--log", required=True)
    parser.add_argument("--seconds", type=int, default=180)
    args = parser.parse_args()

    log_path = pathlib.Path(args.log)
    lock = threading.Lock()

    def write(line: str) -> None:
        with lock:
            with log_path.open("a", encoding="utf-8") as handle:
                handle.write(f"{stamp()} {line}\n")

    try:
        import frida
    except Exception as exc:  # noqa: BLE001 - diagnostic must fail open
        write(f"FRIDA-UNAVAILABLE import failed: {exc}")
        return 2

    js_path = pathlib.Path(__file__).with_name("frida_tsf_trace.js")
    try:
        token = os.environ.get("SUBORNO_FRIDA_TOKEN", "")
        if token:
            # Server+client mode: frida-server on localhost only, token
            # auth, started by the E2E script. Token is never logged.
            device = frida.get_device_manager().add_remote_device(
                "127.0.0.1:27042", token=token)
            session = device.attach(args.pid)
            write("FRIDA-MODE server+client 127.0.0.1:27042 token-auth")
        else:
            session = frida.attach(args.pid)
            write("FRIDA-MODE local-attach (no server token)")
        script = session.create_script(js_path.read_text(encoding="utf-8"))

        def on_message(message, _data):
            if message.get("type") == "send":
                payload = message.get("payload", {})
                write(f"tid={payload.get('tid')} {payload.get('msg')}")
            else:
                write(f"FRIDA-MESSAGE {message}")

        script.on("message", on_message)
        script.load()
        write(f"FRIDA-ATTACHED pid={args.pid}")
    except Exception as exc:  # noqa: BLE001
        write(f"FRIDA-UNAVAILABLE attach pid={args.pid} failed: {exc}")
        return 2

    done = threading.Event()
    session.on("detached", lambda *_a: done.set())
    done.wait(timeout=args.seconds)
    write(f"FRIDA-DONE pid={args.pid}")
    try:
        session.detach()
    except Exception:  # noqa: BLE001
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
