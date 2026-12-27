import sys, time, ctypes, torch, os
sys.path.insert(0,"tools")
import train as T
from ctypes import wintypes
class C(ctypes.Structure):
    _fields_=[("cb",wintypes.DWORD),("f",wintypes.DWORD)]+[(n,ctypes.c_size_t) for n in ("a","ws","b","c","d","e","g","h","priv")]
def priv():
    k=ctypes.windll.kernel32; k.GetCurrentProcess.restype=ctypes.c_void_p
    c=C(); c.cb=ctypes.sizeof(C); ctypes.windll.psapi.GetProcessMemoryInfo(ctypes.c_void_p(k.GetCurrentProcess()),ctypes.byref(c),c.cb); return c.priv>>20
d=T.Dataset(["work/data/g4a"]); it=d.stream(256,1); seen=set()
for i in range(40):
    x=next(it)
    if i%8==0: print(i,x.shape,"private MB",priv(),"checksum",int(x.sum()))
