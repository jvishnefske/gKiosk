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

# event VALUE TYPE NUMBER: one js_event (linux/joystick.h), that is time
# (u32), value (s16), type (u8) and number (u8), little-endian.
event() {
    local value=$(( $1 & 0xffff ))
    local type="$2"
    local number="$3"
    printf '%b' "$(printf '\\x%02x' 0 0 0 0 $(( value & 0xff )) $(( value >> 8 )) "$type" "$number")"
}
readonly button=1 axis=2

# start [env assignments...]: start the kiosk in the background, with its
# messages in $work/log. It gets no copy of the test's FIFO descriptor.
kiosk_pid=""
start() {
    env "$@" KIOSK_URL="$page" "$kiosk" 3>&- 2>"$work/log" &
    kiosk_pid=$!
}

# wait_for WHAT COMMAND...: poll COMMAND until it succeeds (WebKit can take
# many seconds to start on a busy CI runner), failing after 120 s.
wait_for() {
    local what="$1"
    shift
    local tries=0
    until "$@"; do
        tries=$(( tries + 1 ))
        if [[ "$tries" -gt 240 ]]; then
            echo "FAIL: timed out waiting for $what" >&2
            cat "$work/log" >&2
            return 1
        fi
        sleep 0.5
    done
}

# Whether the kiosk has the file $1 open.
kiosk_has_open() {
    local fd
    for fd in /proc/"$kiosk_pid"/fd/*; do
        if [[ "$(readlink "$fd")" == "$1" ]]; then
            return 0
        fi
    done
    return 1
}

# Whether the kiosk does not have the file $1 open.
kiosk_has_closed() {
    ! kiosk_has_open "$1"
}

# Whether the kiosk's messages include $1.
kiosk_logged() {
    grep -qF -- "$1" "$work/log"
}

# stop NAME: check that the kiosk is still running, end it with SIGTERM and
# check that it exits with status 0.
stop() {
    local name="$1"
    if ! kill -0 "$kiosk_pid" 2>/dev/null; then
        echo "FAIL: $name: the kiosk exited before it was stopped" >&2
        return 1
    fi
    kill -TERM "$kiosk_pid"
    local status=0
    wait "$kiosk_pid" || status=$?
    if [[ "$status" -ne 0 ]]; then
        echo "FAIL: $name: exit status $status after SIGTERM, wanted 0" >&2
        return 1
    fi
    echo "ok: $name"
}

# 1. Start with a controller: every mapped button and stick direction
#    reaches the web view, then the controller is unplugged. The test keeps
#    the FIFO open for writing until then, so the kiosk sees no end of file
#    before the events, however slowly it starts.
mkfifo "$work/js0"
exec 3<>"$work/js0"
start XDG_DATA_HOME="$work/data" KIOSK_JOYSTICK="$work/js0"
wait_for "the kiosk to open the controller" kiosk_has_open "$work/js0"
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
} >&3
sleep 2
exec 3>&-                      # unplug: the kiosk now reads end of file
wait_for "the kiosk to close the controller" kiosk_has_closed "$work/js0"
stop "controller"
if [[ ! -d "$work/data/gkiosk" ]]; then
    echo "FAIL: controller: no cookie directory under XDG_DATA_HOME" >&2
    exit 1
fi

# 2. No KIOSK_JOYSTICK (so /dev/input is scanned) and no place for
#    cookies: the kiosk still runs.
start -u HOME -u XDG_DATA_HOME -u KIOSK_JOYSTICK
wait_for "the no-cookies warning" kiosk_logged "neither XDG_DATA_HOME nor HOME is set"
sleep 1
stop "no HOME"

# 3. A cookie directory that cannot be created: the kiosk still runs.
touch "$work/file"
start XDG_DATA_HOME="$work/file" KIOSK_JOYSTICK="$work/absent"
wait_for "the cookie directory warning" kiosk_logged "cannot create $work/file/gkiosk"
sleep 1
stop "cookie dir not creatable"

# 4. A KIOSK_JOYSTICK with a .. component names no controller: the kiosk
#    runs but does not open the FIFO that the path leads to.
start XDG_DATA_HOME="$work/file" KIOSK_JOYSTICK="$work/../${work##*/}/js0"
wait_for "the cookie directory warning" kiosk_logged "cannot create $work/file/gkiosk"
sleep 2
if kiosk_has_open "$work/js0"; then
    echo "FAIL: a KIOSK_JOYSTICK path with a .. component was opened" >&2
    exit 1
fi
stop "joystick path with .."

echo "smoke test passed"
