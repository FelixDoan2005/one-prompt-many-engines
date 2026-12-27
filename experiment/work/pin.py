"""pin.py MASKHEX CMD... : runs a command with its children on the given CPUs"""
import subprocess, sys, ctypes
k = ctypes.WinDLL("kernel32"); k.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]; k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetProcessAffinityMask(k.GetCurrentProcess(), int(sys.argv[1], 16))
sys.exit(subprocess.call(sys.argv[2:]))
