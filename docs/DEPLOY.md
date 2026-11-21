# Hosting the CouchSync room server for free

This guide puts the room server on an Oracle Cloud Always Free VM with a free DuckDNS name and automatic HTTPS. No Linux experience needed; you copy and paste. Allow about 45 minutes.

The server only relays small sync messages (play, pause, seek), never video, so a tiny VM is plenty.

## 1. Sign up for Oracle Cloud

1. Go to <https://www.oracle.com/cloud/free/> and click **Start for free**.
2. A credit/debit card is needed for identity verification. It is not charged, and Always Free resources stay free.
3. **Choose your home region carefully.** It is picked at signup and **cannot be changed later**. Pick the region with the lowest latency to you and your friends, not the closest on the map. Measured from Pakistan (Nov 2026): **UAE East (Dubai) ~54 ms**, Singapore ~121 ms, Abu Dhabi ~135 ms, London ~151 ms, Mumbai ~239 ms, Hyderabad ~248 ms. To measure from your own PC: `curl -s -o /dev/null -w "%{time_connect}
" https://objectstorage.<region-id>.oraclecloud.com` (e.g. `me-dubai-1`, `ap-singapore-1`).

## 2. Create the VM

1. Generate an SSH key on Windows (PowerShell):
   ```
   ssh-keygen -t ed25519 -f $HOME\.ssh\couch_key
   ```
   Press Enter for no passphrase (or set one). This makes `couch_key` (private, keep secret) and `couch_key.pub` (public).
2. In the Oracle console: **Compute > Instances > Create instance**.
3. **Image:** Canonical **Ubuntu 24.04**.
4. **Shape:** Change shape > Ampere > **VM.Standard.A1.Flex**, 1 OCPU, 6 GB memory (plenty).
   - If you get "Out of capacity", see Troubleshooting. Fallback shape: **VM.Standard.E2.1.Micro** (x86, 1 GB). The kit works on both.
5. **Networking:** keep the defaults and make sure a **public IPv4 address** is assigned.
6. **Add SSH keys:** choose "Paste public keys" and paste the contents of `couch_key.pub` (`type $HOME\.ssh\couch_key.pub`).
7. Click **Create**. When it shows Running, copy the **Public IP address**.

## 3. Open ports 80 and 443 in Oracle's network (Security List)

Oracle has two firewalls; this is the cloud one (the install script handles the one inside the VM).

1. On the instance page click the **subnet** link, then the **default Security List**.
2. **Add Ingress Rules** (add two): Source CIDR `0.0.0.0/0`, IP Protocol **TCP**, Destination Port **80**; then again with port **443**.

## 4. Get a DuckDNS name

1. Sign in at <https://www.duckdns.org> (Google/GitHub login works).
2. Type a subdomain (e.g. `mycouch`), click **add domain**.
3. In the **current ip** box enter the VM's public IP and click **update ip**.
4. Copy your **token** from the top of the page. Keep it secret.

## 5. Install on the VM

On Windows PowerShell (replace the IP):
```
ssh ubuntu@YOUR_VM_IP -i $HOME\.ssh\couch_key
```
Answer `yes` to the fingerprint question. Then on the VM:
```
git clone https://github.com/Cleverdee/CouchSync.git
cd CouchSync
cp deploy/.env.example deploy/.env
nano deploy/.env
```
Fill in `DOMAIN` (e.g. `mycouch.duckdns.org`), `DUCKDNS_SUBDOMAIN` (`mycouch`) and `DUCKDNS_TOKEN`. Save with Ctrl+O, Enter, Ctrl+X. Then:
```
sudo bash deploy/install.sh
```
It installs Docker, opens the VM firewall, sets up a DuckDNS refresh every 5 minutes, builds and starts the server, and waits for HTTPS. At the end it prints your address.

## 6. Check it

Open `https://YOUR_DOMAIN/healthz` in a browser. You should see `ok` and a padlock.

## 7. Use it in CouchSync

Enter the server address as:
```
wss://YOUR_DOMAIN/ws
```

## Updating

```
cd ~/CouchSync
sudo bash deploy/update.sh
```

## Troubleshooting

- **Logs:** `cd ~/CouchSync/deploy && sudo docker compose logs -f` (add `caddy` or `server` to see one service; Ctrl+C to stop).
- **Certificate fails / install times out:** almost always closed ports. Recheck step 3 (Security List, both 80 and 443, TCP, 0.0.0.0/0) and that the DuckDNS IP matches the VM's public IP (`nslookup YOUR_DOMAIN`). Then re-run `sudo bash deploy/install.sh`. Let's Encrypt limits repeated failures, so fix the cause before retrying many times.
- **"Out of capacity for shape VM.Standard.A1.Flex":** Oracle's free ARM machines are sometimes full. Try again later (mornings or late night often work), try a different availability domain if your region has several, or use the fallback **VM.Standard.E2.1.Micro**.
- **VM idle reclaim:** Oracle may reclaim Always Free instances that sit almost completely idle for a long time. Normal use of the server avoids this; just don't delete the VM.

## Costs and limits

Always Free costs nothing and the server uses very little CPU, RAM and bandwidth. Do not upgrade to a paid account unless you intend to. Only small text messages pass through it; video never does.

## Alternative free hosts

**Google Cloud e2-micro** is also Always Free, in some US regions only (e.g. `us-west1`, `us-central1`, `us-east1`), so latency from Pakistan is higher. Create an Ubuntu 24.04 e2-micro VM, allow HTTP and HTTPS traffic in its firewall settings, SSH in, and follow steps 4 to 7 above with the same `install.sh`.
