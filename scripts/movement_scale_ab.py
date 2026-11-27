import argparse
import ctypes
import json
import struct
from pathlib import Path

import pymem.memory
import pymem.process


RVA = 0x3E406D
RETURN_RVA = 0x3E4083
ORIGINAL = bytes.fromhex("f30f10833c010000f30f5800f30f584804f30f585008")
STATE = Path(__file__).resolve().parents[1] / "output" / "movement-scale-hook-state.json"


def rel32(source, target):
    value = target - (source + 5)
    if not -(1 << 31) <= value < (1 << 31):
        raise ValueError("rel32 out of range")
    return struct.pack("<i", value)


def main():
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
    kernel32.VirtualAllocEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
    kernel32.VirtualAllocEx.restype = ctypes.c_void_p
    kernel32.VirtualFreeEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32]
    kernel32.VirtualFreeEx.restype = ctypes.c_int
    handle = kernel32.OpenProcess(0x0008 | 0x0010 | 0x0020 | 0x0400, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())

    def write_exact(address, data, protect=True):
        old = ctypes.c_uint32()
        if protect and not kernel32.VirtualProtectEx(handle, ctypes.c_void_p(address), len(data), 0x40, ctypes.byref(old)):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            written = ctypes.c_size_t()
            if not kernel32.WriteProcessMemory(handle, ctypes.c_void_p(address), data, len(data), ctypes.byref(written)) or written.value != len(data):
                raise ctypes.WinError(ctypes.get_last_error())
            kernel32.FlushInstructionCache(handle, ctypes.c_void_p(address), len(data))
        finally:
            if protect:
                ignored = ctypes.c_uint32()
                kernel32.VirtualProtectEx(handle, ctypes.c_void_p(address), len(data), old.value, ctypes.byref(ignored))
        actual = pymem.memory.read_bytes(handle, address, len(data))
        if actual != data:
            raise RuntimeError(f"verify failed at 0x{address:X}: wanted={data.hex()} actual={actual.hex()}")

    try:
        module = pymem.process.module_from_name(handle, "MONARK.exe")
        base = module.lpBaseOfDll
        address = base + RVA
        current = pymem.memory.read_bytes(handle, address, len(ORIGINAL))
        print(json.dumps({"action": args.action, "pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "current": current.hex(), "original": ORIGINAL.hex()}, indent=2))
        if args.action == "status":
            return
        if args.action == "apply":
            if current != ORIGINAL:
                raise SystemExit(f"Refusing apply: unexpected bytes {current.hex()}")
            cave = 0
            for candidate in range(base + 0x1000000, base + 0x70000000, 0x1000000):
                cave = kernel32.VirtualAllocEx(handle, ctypes.c_void_p(candidate), 0x1000, 0x3000, 0x40)
                if cave:
                    break
            if not cave:
                raise SystemExit("No nearby code cave")
            try:
                code = bytes.fromhex("f30f10833c010000f30f590531000000f30f590d29000000f30f591521000000f30f5800f30f584804f30f585008f30f1100f30f114804f30f115008")
                code += b"\xe9" + rel32(cave + len(code), base + RETURN_RVA) + bytes.fromhex("0000003f")
                assert len(code) == 69
                patch = b"\xe9" + rel32(address, cave) + bytes(17)
                write_exact(cave, code, protect=False)
                write_exact(address, patch)
                STATE.write_text(json.dumps({"pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "cave": f"0x{cave:X}", "original": ORIGINAL.hex(), "patch": patch.hex(), "code": code.hex()}, indent=2), encoding="utf-8")
                print(f"MOVEMENT_POSITION_SCALE_HALF_ENABLED cave=0x{cave:X}")
            except Exception:
                kernel32.VirtualFreeEx(handle, ctypes.c_void_p(cave), 0, 0x8000)
                raise
        else:
            state = json.loads(STATE.read_text(encoding="utf-8"))
            if state["pid"] != pid or int(state["base"], 0) != base:
                raise SystemExit("Process/base differs from saved movement scale hook")
            patch = bytes.fromhex(state["patch"])
            if current != patch:
                raise SystemExit(f"Refusing restore: current {current.hex()} != saved patch {patch.hex()}")
            write_exact(address, ORIGINAL)
            if not kernel32.VirtualFreeEx(handle, ctypes.c_void_p(int(state["cave"], 0)), 0, 0x8000):
                raise ctypes.WinError(ctypes.get_last_error())
            print("MOVEMENT_POSITION_SCALE_RESTORED")
    finally:
        kernel32.CloseHandle(handle)


if __name__ == "__main__":
    main()
