#!/bin/sh
# Run nightly.py with a fixed CPU frequency, to cut benchmark noise.
#
# Runs as root (to set the governor and turn boost off), restores both on
# exit, and runs the benchmark itself as the owner of this file.
# Example, once tomorrow at 3h:
#   sudo systemd-run --unit=fred-bench --on-calendar='2026-12-12 03:00' \
#       /home/chips/git/lang/fred/fred-rs/bench/pinned.sh
# Output: journalctl -u fred-bench; report in .r2/reports/.
set -u

cpu=/sys/devices/system/cpu
gov=$(cat $cpu/cpu0/cpufreq/scaling_governor)
boost=$(cat $cpu/cpufreq/boost)

restore() {
    echo "$boost" > $cpu/cpufreq/boost
    cpupower frequency-set -g "$gov" > /dev/null
}
trap restore EXIT
trap 'exit 1' INT TERM

cpupower frequency-set -g performance > /dev/null
echo 0 > $cpu/cpufreq/boost

here=$(cd "$(dirname "$0")" && pwd)
owner=$(stat -c %U "$0")
home=$(getent passwd "$owner" | cut -d: -f6)
runuser -u "$owner" -- env HOME="$home" PATH="$home/.cargo/bin:/usr/local/bin:/usr/bin:/bin" \
    python3 "$here/nightly.py" --rounds 7 "$@"
