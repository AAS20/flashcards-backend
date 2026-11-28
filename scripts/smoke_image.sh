#!/usr/bin/env bash
set -euo pipefail

image="${1:?Usage: bash scripts/smoke_image.sh IMAGE}"
volume="$(docker volume create)"
container=""

cleanup() {
    if [[ -n "$container" ]]; then
        docker rm -f "$container" >/dev/null 2>&1 || true
    fi
    docker volume rm "$volume" >/dev/null 2>&1 || true
}
trap cleanup EXIT

start_container() {
    container="$(docker run --detach \
        --publish 127.0.0.1::8080 \
        --mount "type=volume,source=$volume,target=/data" "$image")"
    server="http://$(docker port "$container" 8080/tcp)"
    for _ in {1..40}; do
        if curl --fail --silent --max-time 1 "$server/health" |
            python3 -c 'import json, sys; sys.exit(json.load(sys.stdin)["status"] != "ok")' 2>/dev/null; then
            return
        fi
        sleep 0.25
    done
    docker logs "$container" >&2
    return 1
}

start_container
curl --fail-with-body --silent --show-error --max-time 5 "$server/api/decks" |
    python3 -c 'import json, sys; sys.exit(json.load(sys.stdin) != [])'
created="$(curl --fail-with-body --silent --show-error --max-time 5 \
    -H 'Content-Type: application/json' \
    --data '{"name":"Volume smoke test","description":"Сохраняется между запусками"}' \
    "$server/api/decks")"
deck_id="$(python3 -c 'import json, sys; print(json.load(sys.stdin)["id"])' <<<"$created")"

docker rm -f "$container" >/dev/null
container=""
start_container
curl --fail-with-body --silent --show-error --max-time 5 "$server/api/decks/$deck_id" |
    python3 -c 'import json, sys; sys.exit(json.load(sys.stdin)["name"] != "Volume smoke test")'
echo "Image startup and volume persistence verified"
