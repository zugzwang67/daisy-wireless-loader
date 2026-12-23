#!/bin/bash
set -euo pipefail

cd "$(dirname "$0")/app"
address=http://localhost:3001

if ! command -v node >/dev/null || ! command -v npm >/dev/null; then
    printf '%s\n' 'Install Node.js LTS from https://nodejs.org/en/download, then run this launcher again.'
    exit 1
fi

if [[ ! -f .env.local ]]; then
    printf 'In TONE3000 Settings > API Keys, register %s as the redirect URI.\n' "$address"
    while true; do
        IFS= read -r -p 'TONE3000 publishable key: ' publishable_key
        if [[ $publishable_key =~ ^t3k_pub_[a-zA-Z0-9_-]+$ ]]; then
            break
        fi
        printf '%s\n' 'Paste the publishable key that starts with t3k_pub_.'
    done
    while true; do
        IFS= read -r -s -p 'Companion pairing code from the pedal setup page: ' pairing_code
        printf '\n'
        if [[ $pairing_code =~ ^[0-9a-f]{32}$ ]]; then
            break
        fi
        printf '%s\n' 'Copy the 32-character code labeled Companion pairing code.'
    done
    (
        umask 077
        printf 'VITE_PUBLISHABLE_KEY=%s\nDAISY_PEDAL_PAIRING=%s\n' "$publishable_key" "$pairing_code" > .env.local
    )
    unset publishable_key pairing_code
fi

if [[ ! -f node_modules/vite/bin/vite.js ]]; then
    printf '%s\n' 'Installing the Companion. This step runs the first time you open it.'
    npm ci --include=dev --no-audit --no-fund
fi

if curl -fsS --max-time 1 "$address/" >/dev/null 2>&1; then
    printf 'A server is already running at %s. Close it before starting another copy.\n' "$address"
    exit 1
fi

node node_modules/vite/bin/vite.js --host localhost --port 3001 --strictPort &
companion_pid=$!
trap 'kill "$companion_pid" 2>/dev/null || true' EXIT
trap 'exit 0' INT TERM

for ((attempt=0; attempt<30; attempt++)); do
    if ! kill -0 "$companion_pid" 2>/dev/null; then
        wait "$companion_pid"
        exit 1
    fi
    if curl -fsS --max-time 1 "$address/" >/dev/null 2>&1; then
        printf 'Companion is running at %s. Keep this window open while you use it.\n' "$address"
        open "$address/" || true
        wait "$companion_pid"
        exit
    fi
    sleep 1
done

printf '%s\n' 'The Companion did not start. Check the message above for details.'
exit 1
