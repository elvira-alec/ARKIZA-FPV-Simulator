#!/usr/bin/env bash
# Lobbies: filling up, overflow, opening one's own, moving the map, closing, and a full lobby of ten.
# usage: tests/lobby_test.sh <build-dir>
B=$(cd "$1" && pwd); R=$(cd "$(dirname "$0")/.." && pwd); W=$(mktemp -d); cd "$W"; fail=0; pids=(); A=${PORT:-27790}; C=$((A+1))
trap 'kill ${pids[@]} 2>/dev/null; wait 2>/dev/null; rm -rf "$W"' EXIT
ck() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
serve() { mkdir -p $1; (cd $1; cat > server.json <<J
{"port":$2,"data_dir":"$R/data","web_dir":"$R/web","flight_controller":"builtin","map":"open","realtime_priority":false,"lobby_size":$3,"max_lobbies":3}
J
  [ $1 = c ] && sed -i 's/"map":"open"/"map":"race","collisions":false/' server.json
  exec "$B/fpv_server" --config server.json 2>srv.log) & pids+=($!); for i in $(seq 50); do grep -qs certificate $1/srv.log && break; sleep 0.1; done; }
bot() { local d=$1 p=$2; shift 2; "$B/fpv_bot" --data "$R/data" --token-file $d/owner.token --port $p --quiet 1 "$@"; }
serve a $A 3; serve b $C 10; serve c $((A+2)) 10
E=$((A+2)); bot c $E --seconds 60 --name p1 --lobby Laps:race --track 1 --lap 1 > c/lap.txt 2>&1 & lap=$!
bot c $E --seconds 14 --name m1 --lobby "on:race" --meet 1 > c/on1.txt 2>&1 & bot c $E --seconds 14 --name n1 --lobby 1 --meet 2 > c/off1.txt 2>&1 &
sleep 1.5
bot c $E --seconds 11 --name m2 --lobby $(bot c $E --list 1 | sed -n 's/lobby \([0-9]*\) "on".*/\1/p') --meet 1 > c/on2.txt 2>&1 & bot c $E --seconds 11 --name n2 --lobby 1 --meet 2 > c/off2.txt 2>&1 &
for i in 1 2 3 4; do bot a $A --seconds 15 --name q$i > a/$i.txt 2>&1 & for k in $(seq 30); do grep -qs "in lobby" a/$i.txt && break; sleep 0.1; done; done
bot a $A --seconds 9 --name host --lobby "Night race:town" > a/own.txt 2>&1 & own=$!
for k in $(seq 50); do grep -qs "in lobby" a/own.txt && break; sleep 0.1; done
bot a $A --list 1 > a/list.txt; cat a/list.txt
[ "$(cat a/[123].txt | grep -c 'lobby 1 ')" = 3 ]; ck $? "the first three meet in one lobby"
grep -q 'lobby 2 "Lobby 2"' a/4.txt; ck $? "a full lobby opens a new one"
grep -q '"Night race" on town' a/own.txt && grep -q '"Night race" map=town players=1/3' a/list.txt; ck $? "a pilot opens a lobby on another map"
bot a $A --seconds 1 --lobby 1 2>&1 | grep -q "lobby is full"; ck $? "a full lobby refuses"
bot a $A --seconds 1 --lobby "x:town" 2>&1 | grep -q "too many lobbies"; ck $? "not more lobbies than allowed"
bot a $A --seconds 1 --lobby "x:../../etc" 2>&1 | grep -q "bad map name"; ck $? "bad map names are refused"
bot a $A --seconds 1 --lobby 77 2>&1 | grep -q "has closed"; ck $? "a lobby that is gone is refused"
wait $own; sleep 0.5; bot a $A --list 1 | grep -q "Night race"; [ $? = 1 ]; ck $? "an empty lobby closes"
for i in $(seq 10); do bot b $C --seconds 14 --others 9 --name p$i > b/$i.txt 2>&1 & bots[$i]=$!; done
for k in $(seq 50); do bot b $C --list 1 | grep -q "players=10/10" && break; sleep 0.2; done; [ $k -lt 50 ]; ck $? "ten pilots in one lobby"
r=0; for i in $(seq 10); do wait ${bots[$i]} || r=1; done
[ $r = 0 ] && [ "$(cat b/*.txt | grep -c 'others=9')" = 10 ]; ck $? "all ten fly and see the nine others"
[ $r = 0 ] && [ "$(cat b/*.txt | grep -c 'others=9')" = 10 ] || tail -n 2 b/[0-9]*.txt | cut -c1-400
grep "controller=" b/1.txt
[ "$(cat b/*.txt | grep -o 'colour [0-9]*' | sort -u | wc -l)" = 10 ]; ck $? "ten different colours"
bot b $C --seconds 7 --lobby "Start:town" --start 3 > b/start.txt 2>&1; ck $? "a reset leads to the platform of the track"; grep -h start= b/start.txt; sleep .5
for k in $(seq 50); do bot b $C --list 1 | grep -q "Start" || break; sleep 0.2; done  # its lobby has closed
bot b $C --seconds 28 --lobby "Tracks:site" --track 1 > b/track.txt 2>&1 & t1=$!; bot b $C --seconds 28 --lobby "More:race" --track 3 > b/track3.txt 2>&1; wait $t1
grep -h track= b/track.txt b/track3.txt
grep -q "track=1 next=1 timed=1" b/track.txt && grep -q "track=3 next=1 timed=1" b/track3.txt; ck $? "the start portal decides which track is timed"
wait $lap; grep -q "^day p[0-9]* [0-9]" c/lap.txt && grep -q "^all p[0-9]* [0-9]" c/lap.txt; ck $? "a whole lap is on the lists of the track"
grep -q '"race/arches/[0-9]*":\[\["p1",[0-9]*' c/records.json; ck $? "the lists are kept in a file"
grep -h closest c/on*.txt c/off*.txt
awk -F'[= ]' '/closest/{n++; if ($2 != 1 || $4 < 0.05 || $4 > 1) bad=1} END{exit bad || n != 2}' c/on1.txt c/on2.txt; ck $? "drones push each other away"
awk -F'[= ]' '/closest/{n++; if ($2 != 0 || $4 > 0.12) bad=1} END{exit bad || n != 2}' c/off1.txt c/off2.txt; ck $? "with collisions off they pass through each other"
exit $fail
