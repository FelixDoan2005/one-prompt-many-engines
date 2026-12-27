#!/bin/bash
# spsa_stop.sh ENGINE : stops the tuner and its engines, by process id
P=$(timeout 40 wmic process where "name='arena3.exe' and commandline like '%spsa --a%'" get processid | grep -o '[0-9]\+' | head -1)
[ -n "$P" ] && taskkill //PID $P //T //F | tail -1
sleep 1
for q in $(timeout 40 wmic process where "name='$1.exe'" get processid | grep -o '[0-9]\+'); do taskkill //PID $q //F > /dev/null 2>&1; done
timeout 40 wmic process where "name='$1.exe'" get processid | grep -c '[0-9]'
