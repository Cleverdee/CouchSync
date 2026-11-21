#!/usr/bin/env bash
# CouchSync deploy: run on a fresh Ubuntu VM (arm64 or amd64) after cloning the repo:
#   sudo bash deploy/install.sh
# Safe to re-run.
set -euo pipefail

if [[ $EUID -ne 0 ]]; then echo "Run with sudo: sudo bash deploy/install.sh"; exit 1; fi

DEPLOY_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ENV_FILE="$DEPLOY_DIR/.env"
RUN_USER="${SUDO_USER:-root}"

# ---- 1. Docker Engine + compose plugin (Docker's official apt repo) ----------
if ! command -v docker >/dev/null || ! docker compose version >/dev/null 2>&1; then
  echo "==> Installing Docker"
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -y
  apt-get install -y ca-certificates curl
  install -m 0755 -d /etc/apt/keyrings
  curl -fsSL https://download.docker.com/linux/ubuntu/gpg -o /etc/apt/keyrings/docker.asc
  chmod a+r /etc/apt/keyrings/docker.asc
  . /etc/os-release
  echo "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.asc] https://download.docker.com/linux/ubuntu ${UBUNTU_CODENAME:-$VERSION_CODENAME} stable" \
    > /etc/apt/sources.list.d/docker.list
  apt-get update -y
  apt-get install -y docker-ce docker-ce-cli containerd.io docker-buildx-plugin docker-compose-plugin
  systemctl enable --now docker
fi
if [[ "$RUN_USER" != "root" ]]; then usermod -aG docker "$RUN_USER" || true; fi

# ---- 2. Open ports 80/443 in the VM firewall (iptables) ----------------------
# Oracle's Ubuntu images end the INPUT chain with a REJECT rule, so our ACCEPT
# rules must go BEFORE it. (The cloud-side Security List is a separate step.)
echo "==> Opening ports 80 and 443 in iptables"
export DEBIAN_FRONTEND=noninteractive
apt-get install -y iptables-persistent netfilter-persistent >/dev/null
for port in 80 443; do
  if ! iptables -C INPUT -p tcp --dport "$port" -j ACCEPT 2>/dev/null; then
    reject_line="$(iptables -L INPUT --line-numbers -n | awk '$2=="REJECT"{print $1; exit}')"
    iptables -I INPUT "${reject_line:-1}" -p tcp --dport "$port" -j ACCEPT
  fi
done
netfilter-persistent save >/dev/null

# ---- 3. Settings (.env) -------------------------------------------------------
if [[ ! -f "$ENV_FILE" ]]; then
  echo "==> No deploy/.env found; let's create it."
  read -rp "Full DuckDNS name (e.g. mycouch.duckdns.org): " DOMAIN
  read -rp "DuckDNS token: " DUCKDNS_TOKEN
  DUCKDNS_SUBDOMAIN="${DOMAIN%.duckdns.org}"
  printf 'DOMAIN=%s\nDUCKDNS_SUBDOMAIN=%s\nDUCKDNS_TOKEN=%s\n' \
    "$DOMAIN" "$DUCKDNS_SUBDOMAIN" "$DUCKDNS_TOKEN" > "$ENV_FILE"
fi
chmod 600 "$ENV_FILE"
set -a; . "$ENV_FILE"; set +a
: "${DOMAIN:?DOMAIN missing in deploy/.env}"
: "${DUCKDNS_SUBDOMAIN:?DUCKDNS_SUBDOMAIN missing in deploy/.env}"
: "${DUCKDNS_TOKEN:?DUCKDNS_TOKEN missing in deploy/.env}"

# ---- 4. DuckDNS updater (now, and every 5 minutes via cron) -------------------
echo "==> Setting up DuckDNS updater"
cat > /usr/local/bin/duckdns-update.sh <<UPD
#!/usr/bin/env bash
# Tells DuckDNS this VM's current public IP (empty ip= means "detect it").
curl -fsS "https://www.duckdns.org/update?domains=${DUCKDNS_SUBDOMAIN}&token=${DUCKDNS_TOKEN}&ip=" \
  >> /var/log/duckdns.log 2>&1 || true
echo >> /var/log/duckdns.log
UPD
chmod 700 /usr/local/bin/duckdns-update.sh
echo '*/5 * * * * root /usr/local/bin/duckdns-update.sh' > /etc/cron.d/duckdns
chmod 644 /etc/cron.d/duckdns
/usr/local/bin/duckdns-update.sh
echo "DuckDNS says: $(tail -n 2 /var/log/duckdns.log | tr -d '\n')"

# ---- 5. Start the stack ------------------------------------------------------
echo "==> Building and starting (first build can take a few minutes)"
cd "$DEPLOY_DIR"
docker compose up -d --build

# ---- 6. Wait for HTTPS to come up --------------------------------------------
echo "==> Waiting for https://$DOMAIN/healthz (certificate issuance can take ~1 minute)"
for i in $(seq 1 36); do
  if [[ "$(curl -fsS --max-time 5 "https://$DOMAIN/healthz" 2>/dev/null || true)" == "ok" ]]; then
    echo
    echo "SUCCESS. Put this address in CouchSync:"
    echo "    wss://$DOMAIN/ws"
    exit 0
  fi
  sleep 5
done
echo
echo "Timed out. Check: ports 80/443 open in the Oracle Security List, DuckDNS points at this VM,"
echo "then look at logs: cd $DEPLOY_DIR && docker compose logs caddy"
exit 1
