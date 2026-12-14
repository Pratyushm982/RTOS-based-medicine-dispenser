#!/usr/bin/env python3
"""Run every Wokwi scenario in sim/scenarios/ with wokwi-cli and check the results.

  python tools/run_scenarios.py              # build, then run all scenarios
  python tools/run_scenarios.py 02 05        # only scenarios whose name starts with 02 / 05
  python tools/run_scenarios.py --no-build   # skip `pio run -e esp32`

Needs:
  * wokwi-cli (installed to ~/.wokwi/bin by the official install script)
  * WOKWI_CLI_TOKEN in the environment (or the Windows user environment).
    It is passed to wokwi-cli and never printed.
  * include/secrets.h for the ntfy checks (scenarios 02, 04, 05).

For each scenario it keeps the serial log in captures/scenarios/<name>.log
(and a logic-analyzer capture for the stress run), then runs extra checks the
YAML can't express: the alert really reached ntfy.sh within 10 s, the resumed
dose kept its window, the phone's command was acknowledged. Results go to
captures/scenarios/results.json (read by tools/stress_report.py).
Exit code 0 only if every scenario and every check passed.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCEN_DIR = ROOT / "sim" / "scenarios"
OUT_DIR = ROOT / "captures" / "scenarios"

# Simulated-time limit per scenario (ms). Missed doses need the 30 s window.
TIMEOUTS = {"01": 40000, "02": 80000, "03": 60000, "04": 90000, "05": 90000, "06": 120000}
VCD_FOR = {"06"}  # also save a logic-analyzer capture


# ---------------------------------------------------------------- helpers ---
def token() -> str | None:
    t = os.environ.get("WOKWI_CLI_TOKEN")
    if t:
        return t
    if sys.platform == "win32":  # set with setx: lives in the user environment
        import winreg

        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment") as k:
                return winreg.QueryValueEx(k, "WOKWI_CLI_TOKEN")[0]
        except OSError:
            return None
    return None


def cli_path() -> str:
    found = shutil.which("wokwi-cli")
    if found:
        return found
    p = Path.home() / ".wokwi" / "bin" / ("wokwi-cli.exe" if sys.platform == "win32" else "wokwi-cli")
    if p.exists():
        return str(p)
    sys.exit("error: wokwi-cli not found (install: iwr https://wokwi.com/ci/install.ps1 -useb | iex)")


def secrets() -> dict[str, str]:
    p = ROOT / "include" / "secrets.h"
    if not p.exists():
        return {}
    return dict(re.findall(r'#define\s+(NTFY_\w+)\s+"([^"]*)"', p.read_text(encoding="utf-8")))


def ntfy_post(server: str, topic: str, text: str) -> None:
    req = urllib.request.Request(f"{server}/{topic}", data=text.encode(), method="POST")
    urllib.request.urlopen(req, timeout=15).read()


def ntfy_messages(server: str, topic: str, since: int) -> list[dict]:
    url = f"{server}/{topic}/json?poll=1&since={since}"
    body = urllib.request.urlopen(url, timeout=15).read().decode()
    msgs = [json.loads(line) for line in body.splitlines() if line.strip()]
    return [m for m in msgs if m.get("event") == "message"]


# ------------------------------------------------------------- one scenario ---
def run_one(path: Path, cli: str, env: dict, sec: dict) -> dict:
    key = path.name[:2]
    name = path.name.replace(".test.yaml", "")
    log = OUT_DIR / f"{name}.log"
    cmd = [cli, ".", "--scenario", str(path.relative_to(ROOT)).replace("\\", "/"),
           "--timeout", str(TIMEOUTS.get(key, 60000)), "--serial-log-file", str(log)]
    if key in VCD_FOR:
        cmd += ["--vcd-file", str(OUT_DIR / f"{name}.vcd")]

    seen: dict[str, float] = {}  # first wall-clock time each marker was printed
    markers = ["DOSE_MISSED", "NTFY_SENT", "WIFI_UP", "DOSE_RESUMED"]
    posted = False
    start_wall = time.time()
    print(f"\n=== {name} ===", flush=True)
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    assert proc.stdout is not None
    for line in proc.stdout:
        sys.stdout.write("  " + line)
        for m in markers:
            if m in line and m not in seen:
                seen[m] = time.time()
        # Scenario 05: play the family member's phone once WiFi is up.
        if key == "05" and not posted and "WIFI_UP" in line and sec:
            posted = True
            threading.Thread(target=ntfy_post, daemon=True,
                             args=(sec["NTFY_SERVER"], sec["NTFY_CMD_TOPIC"], "disable MON_PM")).start()
            print("  [runner] posted 'disable MON_PM' to the command topic", flush=True)
    code = proc.wait()
    res = {"name": name, "exit": code, "checks": [], "log": str(log.relative_to(ROOT)),
           "wall_s": round(time.time() - start_wall, 1)}

    def check(label: str, ok: bool, detail: str = "") -> None:
        res["checks"].append({"check": label, "ok": bool(ok), "detail": detail})

    text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""

    if key in ("02", "04") and sec:
        time.sleep(2)
        msgs = ntfy_messages(sec["NTFY_SERVER"], sec["NTFY_ALERT_TOPIC"], int(start_wall) - 5)
        hit = [m for m in msgs if "MON_AM" in m.get("title", "")]
        check("alert reached ntfy.sh", bool(hit), f"{len(hit)} message(s) titled 'Missed dose: MON_AM'")
        if hit and key == "02" and "DOSE_MISSED" in seen:
            delay = hit[0]["time"] - seen["DOSE_MISSED"]  # ntfy time is whole seconds
            res["phone_delay_s"] = round(delay, 1)
            check("alert on ntfy within 10 s of the miss", delay <= 10, f"{delay:.1f} s")
    if key == "03":
        # The window must end at the same RTC time as before the reboot.
        # Wokwi's DS1307 follows the PC's wall clock while the simulated CPU may
        # run slower than real time, so compare against the RTC readings, not
        # simulated time: expected = 30 s - (RTC time at resume - RTC time at alarm).
        boots = re.findall(r"BOOT rtc=ok epoch_s=(\d+).*?BOOT_TIMING start_ms=(\d+) rtc_ms=(\d+)", text, re.S)
        alarm = re.search(r"\[t=(\d+)\] \[pill\] ALARM_ON slot=0", text)
        m = re.search(r"\[t=(\d+)\] \[pill\] DOSE_RESUMED slot=0 name=MON_AM remaining_ms=(\d+) silenced=(\d)", text)
        rem = int(m.group(2)) if m else -1
        res["resumed_remaining_ms"] = rem
        if m and alarm and len(boots) >= 2:
            (e1, s1, r1), (e2, s2, r2) = boots[0], boots[-1]
            at_alarm = int(e1) * 1000 + int(alarm.group(1)) - (int(s1) + int(r1))
            at_resume = int(e2) * 1000 + int(m.group(1)) - (int(s2) + int(r2))
            expect = 30000 - (at_resume - at_alarm)
            res["resumed_expected_ms"] = expect
            check("window kept (same end time, not restarted)",
                  0 < rem < 30000 and abs(rem - expect) <= 1500,
                  f"remaining_ms={rem}, expected ~{expect} from the RTC readings")
        else:
            check("window kept (same end time, not restarted)", False, "DOSE_RESUMED / BOOT lines missing")
        check("still silenced after reboot", m is not None and m.group(3) == "1")
        after = text[text.rfind("resume_dose=1"):] if "resume_dose=1" in text else ""
        check("clock and tray restored after reboot",
              "CLOCK_RESTORED" in after and "TRAY_RESTORED step=0" in after)
    if key == "05" and sec:
        time.sleep(2)
        msgs = ntfy_messages(sec["NTFY_SERVER"], sec["NTFY_ALERT_TOPIC"], int(start_wall) - 5)
        ack = [m for m in msgs if m.get("message", "").startswith("OK: disable MON_PM")]
        check("phone got the acknowledgement", bool(ack), f"{len(ack)} 'OK:' reply")
    if key == "06":
        lat = [int(x) for x in re.findall(r"ALARM_ON .*?latency_ms=(\d+)", text)]
        check("6 doses under stress", len(lat) == 6, f"{len(lat)} alarms")
        check("max alarm latency under stress <= 1000 ms", bool(lat) and max(lat) <= 1000,
              f"max {max(lat) if lat else '-'} ms")

    res["ok"] = code == 0 and all(c["ok"] for c in res["checks"])
    return res


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("only", nargs="*", help="scenario number prefixes to run (default: all)")
    p.add_argument("--no-build", action="store_true")
    a = p.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # wokwi-cli prints emoji

    tok = token()
    if not tok:
        print("error: WOKWI_CLI_TOKEN is not set. Create one at https://wokwi.com/dashboard/ci and run:\n"
              '  setx WOKWI_CLI_TOKEN "<your token>"', file=sys.stderr)
        return 2
    env = dict(os.environ, WOKWI_CLI_TOKEN=tok)
    cli = cli_path()
    sec = secrets()
    if not sec or sec.get("NTFY_ENABLED", "1") == "0":
        print("note: no include/secrets.h: ntfy checks are skipped and scenarios 02/04/05 will fail")

    if not a.no_build:
        print("building firmware (pio run -e esp32) ...", flush=True)
        subprocess.run(["python", str(ROOT / "tools" / "capture.py"), "reset"], cwd=ROOT, check=True)
        if subprocess.run(["pio", "run", "-e", "esp32"], cwd=ROOT).returncode != 0:
            return 1

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    paths = sorted(SCEN_DIR.glob("*.test.yaml"))
    if a.only:
        paths = [x for x in paths if any(x.name.startswith(o) for o in a.only)]
    results = [run_one(x, cli, env, sec) for x in paths]

    old = {}
    rp = OUT_DIR / "results.json"
    if rp.exists():  # keep earlier results of scenarios not run this time
        old = {r["name"]: r for r in json.loads(rp.read_text(encoding="utf-8"))}
    old.update({r["name"]: r for r in results})
    rp.write_text(json.dumps(sorted(old.values(), key=lambda r: r["name"]), indent=2), encoding="utf-8")

    print("\n" + "=" * 72)
    for r in results:
        print(f"{'PASS' if r['ok'] else 'FAIL'}  {r['name']:<32} wokwi-cli exit {r['exit']}  ({r['wall_s']} s)")
        for c in r["checks"]:
            print(f"        {'ok ' if c['ok'] else 'BAD'} {c['check']}: {c['detail']}")
    failed = [r for r in results if not r["ok"]]
    print(f"{len(results) - len(failed)}/{len(results)} scenarios passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
