import argparse
import ctypes
import json
import struct
from pathlib import Path

import pymem.memory
import pymem.process


ROOT = Path(__file__).resolve().parents[1]
STATE = ROOT / "output" / "world-ui-projection-hook-state.json"
HOOK_RVA = 0x2CF51A
RETURN_RVA = 0x2CF51F
ORIGINAL = bytes.fromhex("488b5c2450")


def rel32(source, target):
    value = target - (source + 5)
    if not -(1 << 31) <= value < (1 << 31):
        raise ValueError("rel32 out of range")
    return struct.pack("<i", value)


def build_code(base, cave):
    code = bytearray()
    code += bytes.fromhex("8b4500")                    # mov eax, [rbp]
    code += bytes.fromhex("25ffffff7f")              # and eax, 0x7fffffff
    code += bytes.fromhex("8b5504")                    # mov edx, [rbp+4]
    code += bytes.fromhex("81e2ffffff7f")              # and edx, 0x7fffffff
    code += bytes.fromhex("0bc2")                        # or eax, edx
    code += bytes.fromhex("7416")                        # jz skip_x_correction
    code += bytes.fromhex("f30f104500")                # movss xmm0, [rbp]
    code += bytes.fromhex("f30f58c0")                    # addss xmm0, xmm0
    sub_position = len(code)
    code += bytes.fromhex("f30f5c05") + b"\0\0\0\0"  # subss xmm0, [rip+center]
    code += bytes.fromhex("f30f114500")                # movss [rbp], xmm0
    code += ORIGINAL
    code += b"\xe9" + rel32(cave + len(code), base + RETURN_RVA)
    center_position = len(code)
    code += struct.pack("<f", 960.0)
    displacement = center_position - (sub_position + 8)
    code[sub_position + 4:sub_position + 8] = struct.pack("<i", displacement)
    assert len(code) == 57
    return bytes(code)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("apply", "status", "restore"))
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
            raise RuntimeError(f"verify failed at 0x{address:X}")

    try:
        module = pymem.process.module_from_name(handle, "MONARK.exe")
        base = module.lpBaseOfDll
        address = base + HOOK_RVA
        current = pymem.memory.read_bytes(handle, address, len(ORIGINAL))
        if args.action == "status":
            print(json.dumps({"pid": pid, "base": f"0x{base:X}", "hook": current.hex(), "active": STATE.exists()}, indent=2))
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
            code = build_code(base, cave)
            patch = b"\xe9" + rel32(address, cave)
            try:
                write_exact(cave, code, protect=False)
                write_exact(address, patch)
            except Exception:
                kernel32.VirtualFreeEx(handle, ctypes.c_void_p(cave), 0, 0x8000)
                raise
            STATE.write_text(json.dumps({"pid": pid, "base": f"0x{base:X}", "rva": f"0x{HOOK_RVA:X}", "cave": f"0x{cave:X}", "original": ORIGINAL.hex(), "patch": patch.hex(), "code": code.hex()}, indent=2), encoding="utf-8")
            print(f"WORLD_UI_PROJECTION_CORRECTION_ENABLED cave=0x{cave:X}")
            return

        state = json.loads(STATE.read_text(encoding="utf-8"))
        if state["pid"] != pid or int(state["base"], 0) != base:
            raise SystemExit("Process/base differs from saved world UI state")
        patch = bytes.fromhex(state["patch"])
        if current != patch:
            raise SystemExit(f"Refusing restore: current {current.hex()} != saved patch {patch.hex()}")
        write_exact(address, ORIGINAL)
        if not kernel32.VirtualFreeEx(handle, ctypes.c_void_p(int(state["cave"], 0)), 0, 0x8000):
            raise ctypes.WinError(ctypes.get_last_error())
        STATE.unlink()
        print("WORLD_UI_PROJECTION_CORRECTION_REMOVED")
    finally:
        kernel32.CloseHandle(handle)


if __name__ == "__main__":
    main()
