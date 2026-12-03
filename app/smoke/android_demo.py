"""Install the standalone APK and open its launcher with Metro and the API offline."""

import os
import re
import socket
from pathlib import Path

from android_catalog import OUT, SERIAL, adb, screen_with

PACKAGE = "com.motolink.demo"


def main():
    if not re.fullmatch(r"emulator-\d+", SERIAL) or adb("shell", "getprop", "ro.kernel.qemu").strip() != b"1":
        raise RuntimeError("Select a disposable Android emulator via ANDROID_SERIAL")
    OUT.mkdir(parents=True, exist_ok=True)
    try:
        # The real-API smoke runs first and closes its own services.
        for port in (3000, 8081):
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=2):
                    raise RuntimeError(f"Port {port} must be offline")
            except ConnectionRefusedError:
                print(f"Runner loopback port {port} offline", flush=True)
        adb("reverse", "--remove-all")
        adb("shell", "svc", "wifi", "disable")
        adb("shell", "svc", "data", "disable")
        apk = Path(os.environ["RUNNER_TEMP"]) / "MotoLink-Demo.apk"
        print(adb("install", "-r", str(apk), timeout=90).decode(), flush=True)
        intent = ["-a", "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER"]
        listing = adb("shell", "cmd", "package", "query-activities", "--components",
                      *intent, "-p", PACKAGE).decode()
        components = [line.strip() for line in listing.splitlines()
                      if line.strip().startswith(PACKAGE + "/")]
        if len(components) != 1:
            raise RuntimeError(f"Expected one demo launcher activity: {listing}")
        # Android launchers select a component from MAIN/LAUNCHER results and start it explicitly.
        launch = adb("shell", "am", "start", "-W", *intent, "-n", components[0])
        (OUT / "demo-launch.txt").write_bytes(launch)
        print(launch.decode(), flush=True)
        if b"Status: ok" not in launch:
            raise RuntimeError(f"Demo launcher failed: {launch!r}")
        screen_with("demo-offline", "Catalogo demo", "Dati locali · 26 funzioni pianificate",
                    "Turn-by-Turn", "Pianificata", package=PACKAGE)
    finally:
        (OUT / "demo-logcat.txt").write_bytes(adb("logcat", "-d", "-t", "800", "-s",
                                                  "ReactNativeJS", "ReactNative", "AndroidRuntime", "ActivityTaskManager"))


if __name__ == "__main__":
    main()
