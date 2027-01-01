#!/bin/sh
# Print an svs table that shows every indicator, for taking
# assets/screenshot.png.
#
#   sh assets/screenshot.sh [path/to/svs]      (default: build/svs)
#
# No service is started, stopped or changed, and /var/service is not
# touched. The script builds a throw-away service directory the way the
# test suite does: it writes the supervise/status files by hand, so that
# every state and any "time since" can be shown at once. It prints the
# table and removes the directory again. No root needed.
#
# To make the PID and USER columns look like a real system, a made-up
# service borrows the PID of a real process of that kind when one is
# running (sshd, dbus-daemon, ...). The process is only looked up, never
# touched. Without one, the PID of this script is used.

root=$(cd "$(dirname "$0")/.." && pwd)
SVS=${1:-$root/build/svs}
if [ ! -x "$SVS" ]; then
	echo "screenshot.sh: $SVS not found; run make first, or give the path to svs" >&2
	exit 1
fi

# lib.sh provides mksv and cleans up on exit. It also pins TERM for the
# tests; the real one is put back so that svs sees the actual terminal.
real_term=${TERM:-}
. "$root/tests/lib.sh"
TERM=$real_term
export TERM

d=$(newdir service)

MIN=60
HOUR=3600
DAY=86400

# pid_of PROCESS: PID of a running process with that name, or of this script
pid_of() {
	_found=$(pgrep -x "$1" 2>/dev/null | head -n 1)
	printf '%s\n' "${_found:-$$}"
}

# up NAME PROCESS AGE [LOG-ARGS...]: a running service. With LOG-ARGS it
# has a log service, created with those mksv arguments ("" for a plain
# running one).
up() {
	_name=$1 _proc=$2 _age=$3
	shift 3
	mksv "$d" "$_name" pid="$(pid_of "$_proc")" age="$_age"
	if [ $# -gt 0 ]; then
		# shellcheck disable=SC2086
		mksv "$d/$_name" log age="$_age" $*
	fi
}

up acpid acpid $((26 * HOUR))
up agetty-tty1 agetty $((26 * HOUR))
up bluetoothd bluetoothd $((26 * HOUR)) down=1
up cronie crond $((26 * HOUR)) state=down want=d
up dbus dbus-daemon $((26 * HOUR)) ""
up dhcpcd dhcpcd $((3 * MIN))
up nanoklogd nanoklogd $((26 * HOUR))
up ntpd chronyd $((40 * MIN)) paused=1
up socklog-unix socklog $((26 * HOUR)) ""
up sshd sshd $((26 * HOUR)) ""
up syncthing syncthing $((5 * HOUR)) ""
up udevd udevd $((26 * HOUR)) ""

# One service for each of the other indicators.
mksv "$d" bar state=down want=u age=$((18 * MIN))       # failed
mksv "$d" baz state=finish age=11                       # finish script running
mksv "$d" mpd state=down want=d down=1 age=$((3 * DAY)) # stopped, disabled
mksv "$d" qux state=run want=d term=1 age=33            # stopping
mksv "$d" quux ok=0                                     # no runsv
ln -s /nonexistent "$d/foo"                             # cannot be read
mksv "$d" transmission-daemon pid="$(pid_of transmission-da)" paused=1 age=$((2 * HOUR))
mksv "$d/transmission-daemon" log age=$((26 * HOUR))

"$SVS" -d "$d"
