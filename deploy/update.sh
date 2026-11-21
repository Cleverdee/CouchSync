#!/usr/bin/env bash
# Update CouchSync to the latest version: bash deploy/update.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
git pull
cd deploy
docker compose up -d --build
docker image prune -f >/dev/null
echo "Updated."
