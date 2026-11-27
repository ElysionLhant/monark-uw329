import argparse
import ctypes
import json
from pathlib import Path

import pymem.memory
import pymem.process


RVA = 0x2F8751
ORIGINAL = bytes.fromhex("f30f5eae50050000")
STATE = Path(__file__).resolve().parents[1] / "output" / "chain-hook-state.json"
parser = argparse.ArgumentParser()
parser.add_argument("action", choices=("status", "disable", "restore"))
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
    current = pymem.memory.read_bytes(handle, address, 8)
    print(json.dumps({"action": args.action, "pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "current": current.hex(), "original_divss": ORIGINAL.hex()}, indent=2))
    if args.action == "status":
        raise SystemExit(0)
    if args.action == "disable":
        if current == ORIGINAL:
            print("ALREADY_DISABLED")
            raise SystemExit(0)
        if current[0] != 0xE9 or current[5:] != b"\x90\x90\x90":
            raise SystemExit(f"Refusing disable: expected JMP+3 NOP, found {current.hex()}")
        STATE.write_text(json.dumps({"pid": pid, "base": f"0x{base:X}", "rva": f"0x{RVA:X}", "hook": current.hex(), "original": ORIGINAL.hex()}, indent=2), encoding="utf-8")
        write_exact(address, ORIGINAL)
        print("CHAIN_EXTRA_DOUBLE_DISABLED")
    else:
        state = json.loads(STATE.read_text(encoding="utf-8"))
        if state["pid"] != pid or int(state["base"], 0) != base:
            raise SystemExit("Process/base differs from saved chain state")
        if current != ORIGINAL:
            raise SystemExit(f"Refusing restore: current is not original divss: {current.hex()}")
        write_exact(address, bytes.fromhex(state["hook"]))
        print("CHAIN_HOOK_RESTORED")
finally:
    kernel32.CloseHandle(handle)
