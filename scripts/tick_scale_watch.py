import argparse
import ctypes
import json
import time
from pathlib import Path

import pymem.memory
import pymem.process


ROOT = Path(__file__).resolve().parents[1]
LOG = ROOT / "output" / "tick-scale-watch.log"
CONFIG = ROOT / "MonarkUW32.ini"


def log(message):
    LOG.parent.mkdir(parents=True, exist_ok=True)
    with LOG.open("a", encoding="utf-8") as stream:
        stream.write(message + "\n")


def read_selected_scale():
    try:
        for line in CONFIG.read_text(encoding="utf-8").splitlines():
            if line.startswith("MovementScale="):
                value = float(line.split("=", 1)[1])
                if value in (0.5, 1.0):
                    return value
    except (OSError, ValueError):
        pass
    return 0.5


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("pid", type=int)
    args = parser.parse_args()
    animation = json.loads((ROOT / "output" / "animation-delta-hook-state.json").read_text(encoding="utf-8"))
    movement = json.loads((ROOT / "output" / "movement-scale-hook-state.json").read_text(encoding="utf-8"))
    if animation["pid"] != args.pid or movement["pid"] != args.pid:
        raise SystemExit("Hook state belongs to a different MONARK process")
    animation_cave = int(animation["cave"], 0)
    movement_cave = int(movement["cave"], 0)
    animation_factor = animation_cave + 0x15
    movement_factor = movement_cave + 0x41

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    kernel32.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
    kernel32.WaitForSingleObject.restype = ctypes.c_uint32
    access = 0x0008 | 0x0010 | 0x0020 | 0x0400 | 0x00100000
    handle = kernel32.OpenProcess(access, False, args.pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())

    def write_float(address, target):
        if pymem.memory.read_float(handle, address) != target:
            pymem.memory.write_float(handle, address, target)
            actual = pymem.memory.read_float(handle, address)
            if actual != target:
                raise RuntimeError(f"factor verify failed at 0x{address:X}: {actual} != {target}")

    try:
        module = pymem.process.module_from_name(handle, "MONARK.exe")
        base = module.lpBaseOfDll
        animation_code = bytes.fromhex(animation["code"])
        movement_code = bytes.fromhex(movement["code"])
        if pymem.memory.read_bytes(handle, animation_cave, 0x15) != animation_code[:0x15]:
            raise RuntimeError("Animation cave code does not match its saved state")
        if pymem.memory.read_bytes(handle, movement_cave, 0x41) != movement_code[:0x41]:
            raise RuntimeError("Movement cave code does not match its saved state")
        log(f"TICK_WATCH_START pid={args.pid} animation_factor=0x{animation_factor:X} movement_factor=0x{movement_factor:X}")
        selected = read_selected_scale()
        last_report = None
        next_config = 0.0
        while kernel32.WaitForSingleObject(handle, 0) != 0:
            now = time.monotonic()
            if now >= next_config:
                selected = read_selected_scale()
                next_config = now + 0.25
            tick_object = pymem.memory.read_ulonglong(handle, base + 0x11DDA90)
            if tick_object == 0:
                time.sleep(0.05)
                continue
            tick = pymem.memory.read_float(handle, tick_object + 0x16C)
            if tick not in (60.0, 120.0):
                report = (tick_object, tick, selected)
                if report != last_report:
                    log(f"UNSUPPORTED_TICK value={tick} selected={selected:.1f}; factors left unchanged")
                    last_report = report
                time.sleep(0.1)
                continue
            animation_target = 60.0 / tick
            movement_target = selected * 120.0 / tick
            write_float(animation_factor, animation_target)
            write_float(movement_factor, movement_target)
            report = (tick_object, tick, selected)
            if report != last_report:
                log(f"TICK_SCALE tick={tick:.0f} selected={selected:.1f} animation={animation_target:.1f} movement={movement_target:.1f}")
                last_report = report
            time.sleep(0.05)
        log("MONARK_EXITED_TICK_WATCH_STOPPED")
    except Exception as error:
        log(f"TICK_WATCH_ERROR {type(error).__name__}: {error}")
        raise
    finally:
        kernel32.CloseHandle(handle)


if __name__ == "__main__":
    main()
