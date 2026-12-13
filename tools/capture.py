#!/usr/bin/env python3
"""Pick which firmware Wokwi runs, and where its logic-analyzer capture goes.

Rewrites wokwi.toml so the next "Wokwi: Start Simulator" runs the firmware of
one PlatformIO environment and saves the capture as captures/<env>.vcd.

  python tools/capture.py                 # list the environments
  python tools/capture.py exp_inversion   # select one (builds it if needed)
  python tools/capture.py esp32           # normal firmware, capture to captures/esp32.vcd
  python tools/capture.py reset           # restore the default wokwi.toml (normal, wokwi.vcd)
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# env -> (how many seconds to let the sim run, what to do while it runs)
ENVS = {
    "esp32": (8, "normal firmware: just watch the first dose (MON_AM at ~3.5 s)"),
    "exp_busy_motor": (8, "motor spins the CPU instead of sleeping"),
    "exp_bad_priorities": (8, "heavy report task above the clock"),
    "exp_inversion": (12, "priority inversion (plain semaphore); don't touch the switch"),
    "exp_inversion_fix": (12, "same with a mutex; don't touch the switch"),
    "exp_double_dose": (8, "learn note 03: two doses at once"),
    "exp_global_flag": (8, "learn note 03: shared variable loses a dose"),
}

TOML = """[wokwi]
version = 1
# Selected by tools/capture.py: {env}
firmware = '.pio/build/{env}/firmware.bin'
elf = '.pio/build/{env}/firmware.elf'
# Logic analyzer capture, written when the simulation is stopped.
vcdFile = '{vcd}'
"""


DEFAULT_TOML = TOML.replace("# Selected by tools/capture.py: {env}\n", "").format(
    env="esp32", vcd="wokwi.vcd")


def main() -> int:
    if len(sys.argv) == 2 and sys.argv[1] == "reset":
        (ROOT / "wokwi.toml").write_text(DEFAULT_TOML, encoding="utf-8")
        print("wokwi.toml reset: normal firmware, capture to wokwi.vcd")
        return 0
    if len(sys.argv) != 2 or sys.argv[1] not in ENVS:
        print(__doc__)
        print("Environments:")
        for env, (secs, what) in ENVS.items():
            print(f"  {env:<20} run ~{secs:>2} s  {what}")
        return 0 if len(sys.argv) == 1 else 2

    env = sys.argv[1]
    secs, what = ENVS[env]
    fw = ROOT / ".pio" / "build" / env / "firmware.bin"
    if not fw.exists():
        print(f"Building {env} (first time only)...")
        r = subprocess.run(["pio", "run", "-e", env], cwd=ROOT)
        if r.returncode != 0:
            print("Build failed.")
            return 1

    (ROOT / "captures").mkdir(exist_ok=True)
    vcd = f"captures/{env}.vcd"
    (ROOT / "wokwi.toml").write_text(TOML.format(env=env, vcd=vcd), encoding="utf-8")

    print(f"Selected: {env}  ({what})")
    print(f"Now: Ctrl+Shift+P -> 'Wokwi: Start Simulator', let it run ~{secs} s, then stop it.")
    print(f"The capture will be saved as {vcd}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
