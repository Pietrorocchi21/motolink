"""Exercise the native debug APK on a disposable Android emulator."""

import json
import os
from pathlib import Path
import re
import signal
import socket
import subprocess
import time
from contextlib import contextmanager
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


def screen_with(name, *labels, package=PACKAGE):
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
                if node.get("package") == package:
                    for attr in ("text", "content-desc"):
                        by_label[node.get(attr, "").casefold()] = node
            if all(label.casefold() in by_label for label in labels):
                (OUT / f"{name}.xml").write_bytes(xml)
                (OUT / f"{name}.png").write_bytes(adb("exec-out", "screencap", "-p"))
                print(f"{name}: {', '.join(labels)}", flush=True)
                return by_label[labels[0].casefold()]
        time.sleep(1)
    raise TimeoutError(f"{name}: {labels}")


def api_service(log_name):
    return service("api", [], log_name, "http://127.0.0.1:3000/health", b'{"status":"ok"}')


def require_api_offline():
    try:
        with socket.create_connection(("127.0.0.1", 3000), timeout=2):
            raise RuntimeError("API port still accepts connections")
    except ConnectionRefusedError:
        print("API offline: loopback connection refused", flush=True)


def tap(node):
    left, top, right, bottom = map(int, re.findall(r"\d+", node.attrib["bounds"]))
    adb("shell", "input", "tap", str((left + right) // 2), str((top + bottom) // 2))


def check_api_log(log_name, offset=0):
    # Fastify may flush the completion record just after the client receives the body.
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        with (OUT / log_name).open("rb") as log:
            log.seek(offset)
            events = [json.loads(line) for line in log if line.startswith(b"{") and line.endswith(b"\n")]
        requests = [e["reqId"] for e in events if e.get("req", {}).get("method") == "GET"
                    and e["req"].get("url") == "/features/catalog"]
        if len(requests) > 1:
            raise RuntimeError(f"{log_name}: expected one catalog GET, found {len(requests)}")
        for event in events:
            if requests and event.get("reqId") == requests[0] and "res" in event:
                status = event["res"]["statusCode"]
                if status != 200:
                    raise RuntimeError(f"{log_name}: catalog returned HTTP {status}")
                print(f"{log_name}: GET /features/catalog 200 ({requests[0]})", flush=True)
                return
        time.sleep(0.1)
    raise TimeoutError(f"{log_name}: missing completed catalog GET after offset {offset}")


def main():
    if not re.fullmatch(r"emulator-\d+", SERIAL) or adb("shell", "getprop", "ro.kernel.qemu").strip() != b"1":
        raise RuntimeError("Select a disposable Android emulator via ANDROID_SERIAL")
    OUT.mkdir(parents=True, exist_ok=True)
    try:
        with service("app", ["--", "--host", "127.0.0.1", "--max-workers", "2"],
                     "metro.log", "http://127.0.0.1:8081/status", b"packager-status:running"):
            with api_service("api.log"):
                print(adb("install", "-r", str(APK), timeout=90).decode(), flush=True)
                adb("reverse", "tcp:8081", "tcp:8081")
                launch = adb("shell", "am", "start", "-W", "-a", "android.intent.action.MAIN",
                             "-c", "android.intent.category.LAUNCHER", "-n", f"{PACKAGE}/.MainActivity")
                (OUT / "launch.txt").write_bytes(launch)
                print(launch.decode(), flush=True)
                tap(screen_with("dashboard", "Catalogo funzioni"))
                back = screen_with("catalog", "Torna alla dashboard", "Turn-by-Turn", "Pianificata")
                check_api_log("api.log")
                app_pid = adb("shell", "pidof", "-s", PACKAGE).strip()
                tap(back)

            require_api_offline()
            tap(screen_with("dashboard-offline", "Catalogo funzioni"))
            screen_with("catalog-error", "Riprova", "Impossibile caricare il catalogo.")

            with api_service("api-restarted.log"):
                retry = screen_with("before-retry", "Riprova", "Impossibile caricare il catalogo.")
                before_tap = (OUT / "api-restarted.log").stat().st_size
                tap(retry)
                screen_with("catalog-recovered", "Turn-by-Turn", "Pianificata")
                check_api_log("api-restarted.log", offset=before_tap)
                if not app_pid or adb("shell", "pidof", "-s", PACKAGE).strip() != app_pid:
                    raise RuntimeError("MotoLink process changed during recovery")
                print(f"Same MotoLink process throughout recovery: PID {app_pid.decode()}", flush=True)
    finally:
        (OUT / "logcat.txt").write_bytes(adb("logcat", "-d", "-t", "800", "-s",
                                             "ReactNativeJS", "ReactNative", "AndroidRuntime", "ActivityTaskManager"))


if __name__ == "__main__":
    main()
