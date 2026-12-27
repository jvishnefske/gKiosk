#!/usr/bin/env bash
# End-to-end smoke test of the kiosk binary: start it on a display, drive it
# with a fake controller (a FIFO given as KIOSK_JOYSTICK), then stop it with
# SIGTERM as systemd does and check that it exits cleanly. Run it under a
# display server, e.g. `xvfb-run -a ./smoke_test.sh cmake-build/gKiosk`.
set -euo pipefail

readonly kiosk="${1:?usage: smoke_test.sh path/to/gKiosk}"
work="$(mktemp -d)"
readonly work
trap 'rm -rf "$work"' EXIT

# A local page, so the test needs no network.
readonly page="data:text/html,<a href='#next'>next</a>"

# One js_event (linux/joystick.h): time (u32), value (s16), type, number.
event() {
    local value=$(( $1 & 0xffff ))
    printf '%b' "$(printf '\\x%02x' 0 0 0 0 $(( value & 0xff )) $(( value >> 8 )) "$2" "$3")"
}
readonly button=1 axis=2

# run NAME SECONDS [env assignments...]: start the kiosk, let it run, stop it.
run() {
    local name="$1" seconds="$2"
    shift 2
    env "$@" KIOSK_URL="$page" "$kiosk" &
    local pid=$!
    sleep "$seconds"
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "FAIL: $name: the kiosk exited before it was stopped" >&2
        return 1
    fi
    kill -TERM "$pid"
    local status=0
    wait "$pid" || status=$?
    if [ "$status" -ne 0 ]; then
        echo "FAIL: $name: exit status $status after SIGTERM, wanted 0" >&2
        return 1
    fi
    echo "ok: $name"
}

# 1. Normal start with a controller: every mapped button and stick
#    direction reaches the web view, then the controller is unplugged.
mkfifo "$work/js0"
(
    {
        event 1 "$button" 0        # A: activate
        event 32767 "$axis" 0      # stick right
        event 0 "$axis" 0
        event -32767 "$axis" 0     # stick left
        event 0 "$axis" 0
        event -1 "$axis" 7         # d-pad up
        event 1 "$axis" 7          # d-pad down
        event 1 "$button" 1        # B: back
        event 1 "$button" 6        # Select: home
    } > "$work/js0"
) &
writer=$!
run "controller" 5 XDG_DATA_HOME="$work/data" KIOSK_JOYSTICK="$work/js0"
wait "$writer"
if [ ! -d "$work/data/gkiosk" ]; then
    echo "FAIL: controller: no cookie directory under XDG_DATA_HOME" >&2
    exit 1
fi

# 2. No KIOSK_JOYSTICK (so /dev/input is scanned) and no place for
#    cookies: the kiosk still runs.
run "no HOME" 3 -u HOME -u XDG_DATA_HOME -u KIOSK_JOYSTICK

# 3. A cookie directory that cannot be created: the kiosk still runs.
touch "$work/file"
run "cookie dir not creatable" 3 XDG_DATA_HOME="$work/file" KIOSK_JOYSTICK="$work/absent"

echo "smoke test passed"
