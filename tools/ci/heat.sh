#!/bin/bash
# In a container on the build server: hold everything in it while a processor is hotter than EEP_CI_HOT degrees (78),
# and go on when both are at EEP_CI_COOL (70) or below. It reads the server's own sensors, so it needs no connection.
hot=${EEP_CI_HOT:-78} cool=${EEP_CI_COOL:-70} held=
sensors=()
for d in /sys/class/hwmon/hwmon*; do
    [ "$(cat "$d/name" 2>/dev/null)" != coretemp ] || sensors+=("$d/temp1_input")
done
[ ${#sensors[@]} -gt 0 ] || { echo "heat.sh: no processor sensors here" >&2; exit 0; }
while true; do
    top=0
    for f in "${sensors[@]}"; do
        read -r t < "$f" && [ "$t" -gt "$top" ] && top=$t
    done
    if [ -z "$held" ] && [ "$top" -gt $((hot * 1000)) ]; then
        held=1; echo "heat.sh: $(date +%T) held at $((top / 1000)) degrees" >&2
    elif [ -n "$held" ] && [ "$top" -le $((cool * 1000)) ]; then
        held=; kill -CONT -1; echo "heat.sh: $(date +%T) goes on at $((top / 1000)) degrees" >&2
    fi
    [ -z "$held" ] || kill -STOP -1                 # each time: also what was started meanwhile; not this script itself
    sleep 2
done
