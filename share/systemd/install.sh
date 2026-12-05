#!/usr/bin/env bash
# Installs compass as a systemd user service and starts it.
set -euo pipefail

usage() {
    echo "usage: install.sh --checkout <dir> [--listen <host:port>]" >&2
    echo "  --checkout  a worktree of the repository to serve" >&2
    echo "  --listen    the address to listen on (default: 127.0.0.1:21080)" >&2
}

checkout=""
listen="127.0.0.1:21080"
while [ $# -gt 0 ]; do
    case "$1" in
    --checkout) checkout="${2:-}"; shift 2 ;;
    --listen) listen="${2:-}"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) usage; exit 2 ;;
    esac
done
[ -n "$checkout" ] || { usage; exit 2; }
[ -e "$checkout/.git" ] || {
    echo "install.sh: $checkout is not a git checkout" >&2; exit 1; }
[ -x "${HOME}/.local/bin/compass-ng" ] || {
    echo "install.sh: ${HOME}/.local/bin/compass-ng is missing; install" \
        "compass first" >&2; exit 1; }

config="${XDG_CONFIG_HOME:-$HOME/.config}"
mkdir -p "$config/compass" "$config/systemd/user/compass.service.d"
printf 'COMPASS_CHECKOUT=%s\nCOMPASS_LISTEN=%s\n' "$checkout" "$listen" \
    > "$config/compass/service.env"
install -m 644 "$(dirname "$0")/compass.service" \
    "$config/systemd/user/compass.service"
if [ -f "$checkout/.env" ]; then
    printf '[Service]\nEnvironmentFile=-%s/.env\n' "$checkout" \
        > "$config/systemd/user/compass.service.d/50-checkout-env.conf"
fi
systemctl --user daemon-reload
systemctl --user enable --now compass.service
systemctl --user --no-pager --lines=0 status compass.service
