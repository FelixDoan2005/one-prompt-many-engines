#!/bin/bash
# kbnk.sh NODES "OPTS" ... : wins out of 120 and mean length for bishop and knight mates with these weights
cd "<REPO>"
N=$1; shift
for o in "$@"; do
  A=""; B=""; for x in $o; do A="$A --opt-a $x"; B="$B --opt-b $x"; done
  rm -f work/kbnk.pgn; timeout 60 ./work/bin/arena3.exe match --a work/bin/kbn.exe --b work/bin/kbn.exe $A $B --book work/book_kbnk.epd --nodes $N --hash 32 --pairs 60 --concurrency 8 --cpus 0-7 --no-adjudication --pgn work/kbnk.pgn --report 1000 > work/kbnk.log 2>&1
  python - "$o" <<'PY'
import sys,re
t=open("work/kbnk.pgn").read().split("[Event ")[1:]; w=0; n=[]
for g in t:
    m=re.search(r"(\d+)\.[^.]*$",g.strip()); r=re.search(r'Result "([^"]+)"',g)[1]; w+=r=="1-0"; k=int(re.findall(r"(\d+)\. ",g)[-1]); n.append(k)
print(sys.argv[1],"wins",w,"of",len(t),"mean moves",round(sum(n)/len(n),1),flush=True)
PY
done
