#!/bin/sh
# Opens every page of Mittari without a screen, against a fake /sys, and fails if one
# crashes, hangs or prints a QML error.
#   tools/check_pages.sh [path to mittari]
bin=${1:-build/mittari}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
sh "$(dirname "$0")/fake_sysfs.sh" "$tmp/sys" >/dev/null || exit 1

export MITTARI_SYSFS="$tmp/sys" HOME="$tmp" XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" XDG_RUNTIME_DIR="$tmp/run"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software LC_ALL=C.UTF-8
export MITTARI_SNAPSHOT="$tmp/page.png" MITTARI_SNAPSHOT_DELAY=2500
mkdir -m 700 "$XDG_RUNTIME_DIR"

check() {
    page=$1
    rm -f "$tmp/page.png"
    timeout 60 "$bin" "--$page" >"$tmp/log" 2>&1
    code=$?
    if [ $code -ne 0 ] || [ ! -s "$tmp/page.png" ] || grep -qE 'qrc:/|QQmlApplicationEngine|is not installed' "$tmp/log"; then
        echo "FAILED  $page$2 (exit code $code)"
        sed 's/^/        /' "$tmp/log"
        failed=1
    else
        echo "ok      $page$2"
    fi
}

failed=0
for page in overview processes cpu memory disks network gpu sensors power services startup settings; do
    check $page
done
# The same graphs over a week, from the history on disk
mkdir -p "$tmp/config/mittari"
printf '[General]\nrange=604800\n' > "$tmp/config/mittari/mittari.conf"
for page in cpu network sensors power; do
    check $page ", 7 days"
done
exit $failed
