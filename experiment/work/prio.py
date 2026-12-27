import subprocess, ctypes, re, os, sys
k = ctypes.WinDLL("kernel32"); k.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
exe=os.path.abspath("work/bin/var_base.exe")
class S(ctypes.Structure): _fields_=[("v",ctypes.c_ulong),("c",ctypes.c_ulong),("s",ctypes.c_ulong)]
k.SetProcessInformation.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_ulong]
for name,flag,un in (("high",0x80,0),("above",0x8000,0),("normal",0x20,0),("below",0x4000,0),("below+unthrottled",0x4000,1),("normal+unthrottled",0x20,1)):
    r=[]
    for i in range(3):
        p=subprocess.Popen([exe,"bench","10"],stdout=subprocess.PIPE,text=True,creationflags=flag)
        k.SetProcessAffinityMask(int(p._handle),1<<22)
        if un:
            s=S(1,1,0); ok=k.SetProcessInformation(int(p._handle),4,ctypes.byref(s),ctypes.sizeof(s))
        o=p.communicate()[0]; m=re.search(r"(\d+) nps",o); r.append(int(m[1])/1e6)
    print(name,[round(x,2) for x in r],("set ok" if un and ok else ""),flush=True)
