#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Frida client for the Windows Bangla-typing diagnostic (CI only).

Connects to a localhost frida-server, spawns the target app suspended,
loads agent.js, resumes, signals readiness via a file, then logs every
agent message as JSON lines until the timeout expires.
"""
import argparse
import json
import sys
import time

import frida


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--host", default="127.0.0.1:27042")
    p.add_argument("--token", default="suborno-diag-ci")
    p.add_argument("--exe", required=True)
    p.add_argument("--agent", required=True)
    p.add_argument("--ready-file", required=True)
    p.add_argument("--seconds", type=float, default=25.0)
    args = p.parse_args()

    with open(args.agent, encoding="utf-8") as f:
        source = f.read()

    manager = frida.get_device_manager()
    device = manager.add_remote_device(args.host, token=args.token)
    print(json.dumps({"event": "client-connected", "host": args.host}), flush=True)

    pid = device.spawn([args.exe])
    print(json.dumps({"event": "spawned", "exe": args.exe, "pid": pid}), flush=True)
    session = device.attach(pid)
    script = session.create_script(source)

    def on_message(message, data):
        print(json.dumps({"event": "agent-message", "message": message}), flush=True)

    script.on("message", on_message)
    script.load()
    device.resume(pid)
    with open(args.ready_file, "w", encoding="utf-8") as f:
        f.write(str(pid))
    print(json.dumps({"event": "resumed", "pid": pid}), flush=True)

    deadline = time.time() + args.seconds
    while time.time() < deadline:
        time.sleep(0.25)
    try:
        session.detach()
    except Exception as exc:  # diagnostic only
        print(json.dumps({"event": "detach-error", "error": str(exc)}), flush=True)
    print(json.dumps({"event": "client-done", "pid": pid}), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
