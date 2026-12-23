#!/usr/bin/env bash
# After the staging A record resolves, issue only its certificate. Keep the
# HTTP challenge route intact for renewals and leave the main domain alone.
set -euo pipefail
site=staging.blokaroka.com
available=/etc/nginx/sites-available/$site
release=/opt/blokaroka-staging/current/ops
test -f "$available"
test -L "/etc/nginx/sites-enabled/$site"
certbot certonly --non-interactive --webroot -w /var/www/blokaroka-staging \
    --cert-name "$site" -d "$site" --keep-until-expiring \
    --deploy-hook "nginx -t && systemctl reload nginx"

# Validate first. The running workers still have the old config on failure.
backup=$(mktemp)
cp "$available" "$backup"
cat "$release/http.conf" "$release/https.conf" > "$available.new"
chmod 644 "$available.new"
mv -f "$available.new" "$available"
if ! nginx -t || ! systemctl reload nginx; then
    install -m 0644 "$backup" "$available"
    exit 1
fi
sleep 1
curl -fsS --resolve "$site:443:127.0.0.1" "https://$site/api/stats"
