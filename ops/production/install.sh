#!/usr/bin/env bash
# Run on the production host as root with the archive, its local SHA256 and
# a fresh release name. Only the first install seeds the three test cars.
set -euo pipefail
archive=$(realpath "$1")
digest=$2
version=$3
[[ $version =~ ^[a-zA-Z0-9_-]+$ && $digest =~ ^[0-9a-f]{64}$ ]]
base=/opt/blokaroka
release=$base/releases/$version
state=/var/lib/blokaroka
db=$state/train.sqlite
user=blokaroka-prod
site=blokaroka.com
test ! -e "$release"
echo "$digest  $archive" | sha256sum -c -
if ! id "$user" >/dev/null 2>&1; then
    useradd --system --user-group --home-dir "$state" --shell /usr/sbin/nologin "$user"
fi
install -d -m 0755 "$base/releases" /var/www/blokaroka
install -d -m 0700 /var/backups/blokaroka
install -d -o "$user" -g "$user" -m 0700 "$state"
mkdir "$release"
tar -xzf "$archive" -C "$release" --no-same-owner --no-same-permissions
cd "$release"
chmod 755 Train
if [[ -e $db ]]; then
    TRAIN_SERVICE=blokaroka python3 ops/backup.py
else
    # One-time import of the three reviewed starter cars. This CLI mode never opens a listener.
    for sample in rocket duck overhang; do
        runuser -u "$user" -- ./Train --environment Staging --TrainDb "$db" --ImportCar "samples/$sample.json"
    done
fi
previous=$(readlink "$base/current" || true)
activate() {
    ln -s "$1" "$base/current.new"
    mv -Tf "$base/current.new" "$base/current"
}
for file in ops/*.service ops/*.timer; do
    install -m 0644 "$file" /etc/systemd/system/
done
systemctl daemon-reload
activate "$release"
if ! systemctl restart blokaroka || ! curl -fsS --retry 10 --retry-connrefused --retry-delay 1 http://127.0.0.1:5275/api/stats; then
    if [[ -n $previous ]]; then
        activate "$previous"
        systemctl restart blokaroka
    fi
    exit 1
fi
systemctl enable blokaroka
systemctl enable --now blokaroka-backup.timer
if [[ -s /etc/blokaroka/review.env ]]; then
    systemctl enable --now blokaroka-review.timer
fi
systemctl start blokaroka-backup.service

# Bootstrap just the challenge path. Keep the TLS site across future releases.
if [[ ! -e /etc/nginx/sites-available/$site ]]; then
    install -m 0644 ops/http.conf "/etc/nginx/sites-available/$site"
    ln -s "/etc/nginx/sites-available/$site" "/etc/nginx/sites-enabled/$site"
    nginx -t
    systemctl reload nginx
fi
echo "Active release $release. Previous release $previous"
