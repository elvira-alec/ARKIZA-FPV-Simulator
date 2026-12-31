#!/usr/bin/env bash
# The own quad flies as offline whatever the network does, cheats are sent back, and hits and laps work with a long ping.
# usage: tests/flight_test.sh <build-dir>
B=$(cd "$1" && pwd); R=$(cd "$(dirname "$0")/.." && pwd); W=$(mktemp -d); cd "$W"; fail=0; pids=(); P=${PORT:-27850}
trap 'kill ${pids[@]} 2>/dev/null; wait 2>/dev/null; rm -rf "$W"' EXIT
ck() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
serve() { mkdir -p $1; (cd $1; echo "{\"port\":$2,\"data_dir\":\"$R/data\",\"flight_controller\":\"builtin\",\"map\":\"open\",\"realtime_priority\":false,\"max_lobbies\":20}" > server.json
  exec "$B/fpv_server" --config server.json 2>srv.log) & pids+=($!); for i in $(seq 50); do grep -qs certificate $1/srv.log && break; sleep 0.1; done; }
bot() { local d=$1 p=$2; shift 2; "$B/fpv_bot" --data "$R/data" --token-file $d/owner.token --port $p --quiet 1 "$@"; }
serve a $P; serve b $((P+1))
# Hard acro in every kind of weather. The pilot compares each picture with the same sticks flown without a network.
i=0; while read -r c; do i=$((i+1)); w[$i]=$c; bot a $P --frame 4 --acro 14 --name f$i --lobby "f$i:open2" $c > a/$i.txt 2>&1 & f[$i]=$!; done <<L
--delay 0
--delay 100
--delay 150
--delay 50 --jitter 100
--delay 50 --loss 2
--delay 50 --burst 150
--delay 50 --stalls 700
--delay 50 --cut 5000
L
for c in speed teleport wall fast slow lap; do bot b $((P+1)) --seconds 16 --name $c --lobby "$c:race" --cheat $c > b/$c.txt 2>&1 & c1[${#c1[@]}]=$!; done
bot b $((P+1)) --seconds 75 --delay 100 --name lapper --lobby Laps:race --track 1 --lap 1 > b/lap200.txt 2>&1 & lap=$!
bot b $((P+1)) --seconds 16 --delay 100 --name m1 --lobby "meet:race" --meet 1 > b/m1.txt 2>&1 & m1=$!; sleep 2
bot b $((P+1)) --seconds 13 --delay 100 --name m2 --lobby $(bot b $((P+1)) --list 1 | sed -n 's/lobby \([0-9]*\) "meet".*/\1/p') --meet 1 > b/m2.txt 2>&1 & m2=$!
for k in 1 2 3 4 5 6 7 8; do wait ${f[$k]}; r=$?; echo "     $(tail -1 a/$k.txt)"; ck $r "flies as offline with ${w[$k]}"; done
grep -q refused a/srv.log; [ $? = 1 ]; ck $? "no honest flight was refused"
wait ${c1[@]} $m1 $m2
for c in speed teleport wall lap fast; do grep -q "sent back [1-9]" b/$c.txt; ck $? "refuses the cheat: $c"; done
grep -h closest b/m1.txt b/m2.txt; grep -hq "closest=0.0[3-9].*bumps=[1-9]" b/m1.txt && grep -q "bumps=[1-9]" b/m2.txt; ck $? "drones push each other away with 200 ms of ping"
wait $lap; grep -q "^all lapper [0-9]" b/lap200.txt; ck $? "a lap flown with 200 ms of ping is on the list"; grep "^all\|^cheat" b/lap200.txt
! grep -q '"\(lap\|fast\|speed\|slow\|teleport\|wall\)"' b/records.json; ck $? "no cheat is on a list"
exit $fail
