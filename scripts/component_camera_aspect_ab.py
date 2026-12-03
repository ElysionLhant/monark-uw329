import argparse
import ctypes
import json
import struct
from pathlib import Path

import pymem.memory
import pymem.process


RVA = 0x42A5FE
GLOBAL_ASPECT_RVA = 0x11D3510 + 0x170
ORIGINAL = bytes.fromhex(
    "48 8b 0d 5b 7b da 00 33 d2 48 8b 01 ff 90 90 00 00 00 "
    "ba 38 04 00 00 41 b8 80 07 00 00 44 0f 28 c8"
)
MOVSS_GLOBAL_ASPECT = bytes.fromhex("f3 44 0f 10 0d") + struct.pack("<i", GLOBAL_ASPECT_RVA - (RVA + 9))
PATCH = (
    MOVSS_GLOBAL_ASPECT
    + bytes.fromhex("ba 70 08 00 00")
    + bytes.fromhex("41 b8 00 1e 00 00")
)
PATCH += b"\x90" * (len(ORIGINAL) - len(PATCH))
STATE = Path(__file__).resolve().parents[1] / "output" / "component-camera-aspect-state.json"


def main():
    assert len(ORIGINAL) == 33
    assert len(PATCH) == len(ORIGINAL)

    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("status", "apply", "restore"))
    args = parser.parse_args()
    entry = None
    for candidate in pymem.process.list_processes():
        name = candidate.szExeFile.decode("utf-8", "replace") if isinstance(candidate.szExeFile, bytes) else candidate.szExeFile
        if name.lower() == "monark.exe":
            entry = candidate
            break
    if entry is None:
        raise SystemExit("MONARK.exe not found")
    pid = entry.th32ProcessID

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    handle = kernel32.OpenProcess(0x0008 | 0x0010 | 0x0020 | 0x0400, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())

    def write_exact(address, data):
        old = ctypes.c_uint32()
        if not kernel32.VirtualProtectEx(handle, ctypes.c_void_p(address), len(data), 0x40, ctypes.byref(old)):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            written = ctypes.c_size_t()
            if not kernel32.WriteProcessMemory(handle, ctypes.c_void_p(address), data, len(data), ctypes.byref(written)) or written.value != len(data):
                raise ctypes.WinError(ctypes.get_last_error())
            kernel32.FlushInstructionCache(handle, ctypes.c_void_p(address), len(data))
        finally:
            ignored = ctypes.c_uint32()
            kernel32.VirtualProtectEx(handle, ctypes.c_void_p(address), len(data), old.value, ctypes.byref(ignored))
        actual = pymem.memory.read_bytes(handle, address, len(data))
        if actual != data:
            raise RuntimeError(f"verify failed: wanted={data.hex()} actual={actual.hex()}")

    try:
        module = pymem.process.module_from_name(handle, "MONARK.exe")
        base = module.lpBaseOfDll
        address = base + RVA
        current = pymem.memory.read_bytes(handle, address, len(ORIGINAL))
        state = "original" if current == ORIGINAL else "patched" if current == PATCH else "unknown"
        print(json.dumps({
            "action": args.action,
            "pid": pid,
            "base": f"0x{base:X}",
            "rva": f"0x{RVA:X}",
            "global_aspect": pymem.memory.read_float(handle, base + GLOBAL_ASPECT_RVA),
            "state": state,
            "current": current.hex(),
            "expected_original": ORIGINAL.hex(),
            "expected_patch": PATCH.hex(),
        }, indent=2))
        if args.action == "status":
            return
        if args.action == "apply":
            if current == PATCH:
                print("COMPONENT_CAMERA_ASPECT_ALREADY_APPLIED")
                return
            if current != ORIGINAL:
                raise SystemExit(f"Refusing apply: unexpected bytes {current.hex()}")
            STATE.parent.mkdir(parents=True, exist_ok=True)
            STATE.write_text(json.dumps({
                "pid": pid,
                "base": f"0x{base:X}",
                "rva": f"0x{RVA:X}",
                "original": ORIGINAL.hex(),
                "patch": PATCH.hex(),
            }, indent=2), encoding="utf-8")
            write_exact(address, PATCH)
            print("COMPONENT_CAMERA_ASPECT_APPLIED")
            return

        saved = json.loads(STATE.read_text(encoding="utf-8"))
        if saved["pid"] != pid or int(saved["base"], 0) != base:
            raise SystemExit("Process/base differs from saved component-camera state")
        if current != PATCH:
            raise SystemExit(f"Refusing restore: current {current.hex()} != expected patch {PATCH.hex()}")
        write_exact(address, ORIGINAL)
        STATE.unlink()
        print("COMPONENT_CAMERA_ASPECT_RESTORED")
    finally:
        kernel32.CloseHandle(handle)


if __name__ == "__main__":
    main()
