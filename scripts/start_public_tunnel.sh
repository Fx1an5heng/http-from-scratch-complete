#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/tools/cloudflared"
LOG="$ROOT/build/tools/cloudflared.log"
ENV_FILE="$ROOT/config/study.env"
RUNTIME_ENV="$ROOT/build/finish-compose/runtime.env"

if [ ! -x "$BIN" ]; then
  mkdir -p "$ROOT/build/tools"
  curl -fsSL --retry 3 \
    "https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-linux-amd64" \
    -o "$BIN"
  chmod +x "$BIN"
fi

pkill -f "$BIN tunnel" 2>/dev/null || true
rm -f "$LOG"

nohup "$BIN" tunnel --no-autoupdate --protocol http2 \
  --url https://127.0.0.1:18443 --no-tls-verify \
  --origin-server-name localhost --http-host-header localhost:8443 \
  >"$LOG" 2>&1 </dev/null &

URL=""
for _ in $(seq 1 30); do
  URL="$(grep -Eo 'https://[a-z0-9-]+\.trycloudflare\.com' "$LOG" | head -n 1 || true)"
  if [ -n "$URL" ]; then
    break
  fi
  sleep 1
done

if [ -z "$URL" ]; then
  echo "Failed to obtain Cloudflare Quick Tunnel URL. See $LOG" >&2
  exit 1
fi

python3 - "$ENV_FILE" "$URL" <<'PY'
import os, pathlib, sys
p = pathlib.Path(sys.argv[1])
url = sys.argv[2]
lines = p.read_text().splitlines() if p.exists() else []
out, replaced = [], False
for line in lines:
    if line.strip().startswith("HTTP_CORS_ORIGINS="):
        out.append(f"HTTP_CORS_ORIGINS={url}")
        replaced = True
    else:
        out.append(line)
if not replaced:
    out.append(f"HTTP_CORS_ORIGINS={url}")
p.write_text("\n".join(out) + "\n")
os.chmod(p, 0o600)
PY

docker compose -p study-finish-audit --env-file "$RUNTIME_ENV" -f "$ROOT/compose.yaml" \
  up -d --no-deps --no-build --force-recreate --wait app caddy

echo "Public HTTPS URL ready: $URL"
