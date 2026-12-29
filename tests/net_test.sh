#!/usr/bin/env bash
# Loopback tests: login, prediction under delay and loss, security rejections, relay.
# usage: tests/net_test.sh <build-dir> [sitl-path]
B=$(cd "$1" && pwd); R=$(cd "$(dirname "$0")/.." && pwd); SITL=${2:-$R/build/betaflight_sitl}
W=$(mktemp -d); cd "$W"; fail=0; P=${PORT:-27770}; pids=()
trap 'kill ${pids[@]} 2>/dev/null; wait 2>/dev/null; rm -rf "$W"' EXIT
ck() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
cat > server.json <<J
{"port":$P,"data_dir":"$R/data","web_dir":"$R/web","sitl_path":"$SITL","map":"open","realtime_priority":false}
J
"$B/fpv_server" --config server.json 2>srv.log & pids+=($!)
for i in $(seq 50); do [ -s owner.token ] && grep -q "certificate" srv.log && break; sleep 0.1; done
[ "$(stat -c %a owner.token server.key tokens.json | sort -u)" = 600 ]; ck $? "secrets are created with mode 0600"
! grep -q "$(cat owner.token)" tokens.json srv.log; ck $? "plain token is neither stored nor logged"
bot() { "$B/fpv_bot" --data "$R/data" --token-file owner.token --port $P --quiet 1 "$@"; }
for c in "0 0 0" "10 2 0" "25 5 1" "75 10 3"; do set -- $c; o=$(bot --seconds 8 --delay $1 --jitter $2 --loss $3 2>&1); r=$?; echo "     one-way ${1}ms jitter ${2}ms loss ${3}%: $o"; ck $r "flies with ${1} ms delay each way"; done
bot --seconds 6 >a.txt 2>&1 & b1=$!; bot --seconds 6 --quad air75 >b.txt 2>&1 & b2=$!; wait $b1; r=$?; wait $b2; r=$((r+$?)); grep -q "others=1" a.txt; ck $((r+$?)) "two players see each other"
# A pause of the game, jitter and a sudden longer way: the clock must find back, and no picture may take long for it.
i=0; while read -r c; do i=$((i+1)); bot --seconds 14 --frame 16 $c >l$i.txt 2>&1 & l[$i]=$!; done <<L
--stall 3000
--delay 5 --jitter 100
--delay 5 --step 500
--delay 25 --burst 100 --stall 1500 --stall-at 0.3
L
for k in 1 2 3 4; do wait ${l[$k]}; r=$?; o=$(grep controller= l$k.txt); echo "     $o"
  echo "$o" | awk '{for(i=1;i<=NF;i++){split($i,a,"=");v[a[1]]=a[2]+0}} END{exit !(v["input_margin"]>-30&&v["input_margin"]<150&&v["update_max"]>0&&v["update_max"]<100000&&v["jumps"]<10)}'; ck $((r+$?)) "recovers from trouble $k on the way"; done
# Throttle up at once, as pilots do, with fast and slow pictures and over a bad link. Every reset has to arrive as well.
i=0; while read -r c; do i=$((i+1)); bot --takeoffs 6 $c >s$i.txt 2>&1 & t[$i]=$!; done <<L
--frame 2
--frame 7
--frame 7 --delay 60 --burst 200
L
for k in 1 2 3; do wait ${t[$k]}; r=$?; echo "     $(tail -1 s$k.txt)"; ck $r "takes off after every reset $k"; done
bot --seconds 2 --pin 00ff >p.txt 2>&1; grep -q "identity changed" p.txt; ck $? "wrong certificate is refused before the token is sent"
echo bad > bad.token; "$B/fpv_bot" --data "$R/data" --token-file bad.token --port $P --seconds 1 >d.txt 2>&1; grep -q "does not know this token" d.txt; ck $? "wrong token is denied"
grep -q "result=denied" srv.log; ck $? "denied login is logged"
for i in 1 2 3 4 5 6; do "$B/fpv_bot" --data "$R/data" --token-file bad.token --port $P --seconds 1 >/dev/null 2>&1; done; grep -q "auth block" srv.log; ck $? "repeated failures are noticed"
"$B/fpv_bot" --data "$R/data" --token-file owner.token --port $P --seconds 1 2>&1 | grep -q "in lobby"; ck $? "the right token still gets in from that address"
grep -q "token_length=3 " srv.log; ck $? "the log tells the length of a wrong token, not the token"
bot --seconds 8 > up.txt 2>&1 & u=$!; sleep 3; kill -USR1 ${pids[0]}; sleep 1; grep -q "update announced to 1 pilots" srv.log; ck $? "an update is announced"
kill -0 ${pids[0]}; ck $? "server still running"; kill -TERM ${pids[0]}; wait ${pids[0]}; ck $? "clean shutdown"; wait $u; grep -q "(update)" up.txt; ck $? "pilots know why the connection ended"
# Relay: fresh server that is reachable only through the relay port
"$B/fpv_relay" --public-port $((P+1)) --tunnel-port $((P+2)) --secret-file relay.secret 2>relay.log & pids+=($!); sleep 0.5
sed -i "s/{/{\"relay\":{\"host\":\"127.0.0.1\",\"port\":$((P+2)),\"secret_file\":\"relay.secret\"},/" server.json
"$B/fpv_server" --config server.json 2>srv2.log & pids+=($!); sleep 2
o=$(bot --seconds 6 --port $((P+1)) 2>&1); r=$?; echo "     via relay: $o"; ck $r "flies through the relay"
echo wrongwrongwrongwrongwrongwrongwrongwrongwrongwrong > w.secret; sed "s/relay.secret/w.secret/;s/$P/$((P+5))/" server.json > s3.json; "$B/fpv_server" --config s3.json 2>srv3.log & x=$!; sleep 2; kill $x; wait $x 2>/dev/null; grep -q "tunnel_auth_failed" relay.log; ck $? "relay rejects a wrong secret"
[ $fail = 0 ] || { echo "--- server log"; tail -30 srv.log; echo "--- relay"; tail relay.log srv2.log; }
exit $fail
