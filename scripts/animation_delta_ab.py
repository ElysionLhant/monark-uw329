import argparse
import ctypes
import json
import struct
from pathlib import Path

import pymem.memory
import pymem.process


RVA = 0x2E1830
RETURN_RVA = 0x2E1838
ORIGINAL = bytes.fromhex("405556574883ec40")
STATE = Path(__file__).resolve().parents[1] / "output" / "animation-delta-hook-state.json"
PROCESS_VM_OPERATION = 0x0008
PROCESS_VM_READ = 0x0010
PROCESS_VM_WRITE = 0x0020
PROCESS_QUERY_INFORMATION = 0x0400
PAGE_EXECUTE_READWRITE = 0x40


def rel32(source, target):
    value = target - (source + 5)
    if not -(1 << 31) <= value < (1 << 31):
        raise ValueError("rel32 out of range")
    return struct.pack("<i", value)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("status", "halve", "restore"))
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
    handle = kernel32.OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_QUERY_INFORMATION, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())

    def write_exact(address, data, protect=True):
        old = ctypes.c_uint32()
        if protect and not kernel32.VirtualProtectEx(handle, ctypes.c_void_p(address), len(data), PAGE_EXECUTE_READWRITE, ctypes.byref(old)):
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
        current = pymem.memory.read_bytes(handle, address, 8)
        print(json.dumps({"action": args.action, "pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "current": current.hex(), "original": ORIGINAL.hex()}, indent=2))
        if args.action == "status":
            return
        if args.action == "halve":
            if current != ORIGINAL:
                raise SystemExit(f"Refusing halve: unexpected bytes {current.hex()}")
            cave = 0
            first_candidate = base + 0x1000000
            try:
                mbi = pymem.memory.virtual_query(handle, first_candidate)
                if mbi.BaseAddress == first_candidate and mbi.RegionSize == 0x1000 and mbi.Protect == PAGE_EXECUTE_READWRITE and pymem.memory.read_bytes(handle, first_candidate, 64) == bytes(64):
                    kernel32.VirtualFreeEx(handle, ctypes.c_void_p(first_candidate), 0, 0x8000)
                    print("STALE_EMPTY_CAVE_FREED")
            except Exception:
                pass
            for candidate in range(base + 0x1000000, base + 0x70000000, 0x1000000):
                cave = kernel32.VirtualAllocEx(handle, ctypes.c_void_p(candidate), 0x1000, 0x3000, PAGE_EXECUTE_READWRITE)
                if cave:
                    break
            if not cave:
                raise SystemExit("No nearby code cave")
            try:
                code = bytes.fromhex("f30f590d0d000000") + ORIGINAL
                code += b"\xe9" + rel32(cave + len(code), base + RETURN_RVA)
                code += bytes.fromhex("0000003f")
                assert len(code) == 25
                patch = b"\xe9" + rel32(address, cave) + b"\x90\x90\x90"
                write_exact(cave, code, protect=False)
                write_exact(address, patch)
                STATE.write_text(json.dumps({"pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "cave": f"0x{cave:X}", "original": ORIGINAL.hex(), "patch": patch.hex(), "code": code.hex()}, indent=2), encoding="utf-8")
                print(f"ANIMATION_DELTA_HALVED cave=0x{cave:X}")
            except Exception:
                kernel32.VirtualFreeEx(handle, ctypes.c_void_p(cave), 0, 0x8000)
                raise
        else:
            state = json.loads(STATE.read_text(encoding="utf-8"))
            if state["pid"] != pid or int(state["base"], 0) != base:
                raise SystemExit("Process/base differs from saved animation hook")
            patch = bytes.fromhex(state["patch"])
            if current != patch:
                raise SystemExit(f"Refusing restore: current {current.hex()} != saved patch {patch.hex()}")
            write_exact(address, ORIGINAL)
            cave = int(state["cave"], 0)
            if not kernel32.VirtualFreeEx(handle, ctypes.c_void_p(cave), 0, 0x8000):
                raise ctypes.WinError(ctypes.get_last_error())
            print("ANIMATION_DELTA_RESTORED")
    finally:
        kernel32.CloseHandle(handle)


if __name__ == "__main__":
    main()
