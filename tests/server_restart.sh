#!/usr/bin/env bash
# Check acknowledged writes across an abrupt server exit with the OS still running.
set -euo pipefail
server="$1"
client="$2"
root="$(mktemp -d)"
pid=
cleanup() {
  if [[ -n "$pid" ]]; then
    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" || true
  fi
  rm -rf -- "$root"
}
trap cleanup EXIT

start_server() {
  # Truncate before spawning so an earlier run cannot satisfy the readiness check.
  : > "$root/server.log"
  "$server" --bind 127.0.0.1 --port 0 --dir "$root/data" > "$root/server.log" &
  pid=$!
  for ((i = 0; i < 500; ++i)); do
    if read -r line < "$root/server.log" && [[ "$line" =~ port\ ([0-9]+), ]]; then
      port="${BASH_REMATCH[1]}"
      return
    fi
    kill -0 "$pid" || return 1
    sleep 0.02
  done
  echo "Server failed to report a port" >&2
  return 1
}

start_server
result="$(printf 'SET p:1 red\nSET p:2 blue\nDEL p:1\nSCAN p:1 p:3\n' | "$client" --port "$port")"
[[ "$result" == $'OK\nOK\nOK\np:2 blue\nEND' ]]

kill -KILL "$pid"
status=0
wait "$pid" || status=$?
pid=
[[ "$status" == 137 ]]

start_server
[[ "$("$client" --port "$port" GET p:2)" == 'VALUE blue' ]]
[[ "$("$client" --port "$port" GET p:1)" == 'NOT_FOUND' ]]
