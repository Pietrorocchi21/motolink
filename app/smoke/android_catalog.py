"""Exercise the native debug APK on a disposable Android emulator."""

import json
import os
from pathlib import Path
import re
import signal
import subprocess
import time
from contextlib import ExitStack, contextmanager
from urllib.error import URLError
from urllib.request import urlopen
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[2]
APK = ROOT / "app/android/app/build/outputs/apk/debug/app-debug.apk"
OUT = Path(os.environ["RUNNER_TEMP"]) / "android-smoke"
SERIAL = os.environ["ANDROID_SERIAL"]
PACKAGE = "com.motolink"


def adb(*args, timeout=30):
    return subprocess.check_output(["adb", "-s", SERIAL, *args], timeout=timeout)


@contextmanager
def service(directory, args, log_name, url, expected):
    with (OUT / log_name).open("w") as log:
        proc = subprocess.Popen(["npm", "start", *args], cwd=ROOT / directory,
                                stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline:
                if proc.poll() is not None:
                    raise RuntimeError(f"{directory} exited with {proc.returncode}")
                try:
                    with urlopen(url, timeout=2) as response:
                        if response.read().strip() == expected:
                            break
                except (OSError, URLError):
                    pass
                time.sleep(1)
            else:
                raise TimeoutError(url)
            yield
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                proc.wait(timeout=10)


def screen_with(name, *labels):
    deadline = time.monotonic() + 120
    dump = "/data/local/tmp/motolink-window.xml"
    while time.monotonic() < deadline:
        adb("shell", "rm", "-f", dump)
        message = adb("shell", "uiautomator", "dump", dump)
        if b"dumped to" in message:
            xml = adb("exec-out", "cat", dump)
            (OUT / "last-window.xml").write_bytes(xml)
            nodes = ElementTree.fromstring(xml).iter("node")
            by_label = {}
            for node in nodes:
                if node.get("package") == PACKAGE:
                    for attr in ("text", "content-desc"):
                        by_label[node.get(attr, "").casefold()] = node
            if all(label.casefold() in by_label for label in labels):
                (OUT / f"{name}.xml").write_bytes(xml)
                (OUT / f"{name}.png").write_bytes(adb("exec-out", "screencap", "-p"))
                print(f"{name}: {', '.join(labels)}", flush=True)
                return by_label[labels[0].casefold()]
        time.sleep(1)
    raise TimeoutError(f"{name}: {labels}")


def check_api_log():
    events = [json.loads(line) for line in (OUT / "api.log").read_text().splitlines()
              if line.startswith("{")]
    ids = {e["reqId"] for e in events if e.get("req", {}).get("method") == "GET"
           and e["req"].get("url") == "/features/catalog"}
    if not any(e.get("reqId") in ids and e.get("res", {}).get("statusCode") == 200 for e in events):
        raise RuntimeError("Missing completed GET /features/catalog (200) in API log")
    print("API confirmed GET /features/catalog 200", flush=True)


def main():
    if not re.fullmatch(r"emulator-\d+", SERIAL) or adb("shell", "getprop", "ro.kernel.qemu").strip() != b"1":
        raise RuntimeError("Select a disposable Android emulator via ANDROID_SERIAL")
    OUT.mkdir(parents=True, exist_ok=True)
    try:
        with ExitStack() as stack:
            stack.enter_context(service("api", [], "api.log", "http://127.0.0.1:3000/health",
                                        b'{"status":"ok"}'))
            stack.enter_context(service("app", ["--", "--host", "127.0.0.1", "--max-workers", "2"],
                                        "metro.log", "http://127.0.0.1:8081/status", b"packager-status:running"))
            print(adb("install", "-r", str(APK), timeout=90).decode(), flush=True)
            adb("reverse", "tcp:8081", "tcp:8081")
            launch = adb("shell", "am", "start", "-W", "-a", "android.intent.action.MAIN",
                         "-c", "android.intent.category.LAUNCHER", "-n", f"{PACKAGE}/.MainActivity")
            (OUT / "launch.txt").write_bytes(launch)
            print(launch.decode(), flush=True)
            button = screen_with("dashboard", "Catalogo funzioni")
            left, top, right, bottom = map(int, re.findall(r"\d+", button.attrib["bounds"]))
            adb("shell", "input", "tap", str((left + right) // 2), str((top + bottom) // 2))
            screen_with("catalog", "Turn-by-Turn", "Pianificata")
            check_api_log()
    finally:
        (OUT / "logcat.txt").write_bytes(adb("logcat", "-d", "-t", "800", "-s",
                                             "ReactNativeJS", "ReactNative", "AndroidRuntime", "ActivityTaskManager"))


if __name__ == "__main__":
    main()
