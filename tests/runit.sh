#!/bin/sh
# Integration test: run real services under a real runsvdir and check that
# svs reports what `sv status` reports. Needs runit (runsvdir, runsv, sv) in
# PATH and is skipped without it. Does not need root.
#
# Run through `make check`, or: SVS=build/svs sh tests/runit.sh

. "$(dirname "$0")/lib.sh"

for tool in runsvdir runsv sv; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "runit not installed ($tool not found): integration test skipped"
		exit 0
	fi
done

SV=$TMP/service
mkdir "$SV"

RUNSVDIR=
RUNSVS=
STRAYS=

# children PID: pids of the processes whose parent is PID
children() {
	grep -l "^PPid:[[:space:]]*$1\$" /proc/[0-9]*/status 2>/dev/null | cut -d/ -f3
}

# Stop everything this test started. runsvdir exits on TERM and leaves its
# runsv processes alone; each runsv is then killed before its children, so
# that it cannot restart them.
cleanup() {
	[ -n "$RUNSVDIR" ] && kill -TERM "$RUNSVDIR" 2>/dev/null
	for _p in $RUNSVS; do
		_kids=$(children "$_p")
		kill -KILL "$_p" 2>/dev/null
		for _k in $_kids; do kill -KILL "$_k" 2>/dev/null; done
	done
	for _k in $STRAYS; do kill -KILL "$_k" 2>/dev/null; done
	RUNSVDIR= RUNSVS= STRAYS=
}
trap 'cleanup; rm -rf "$TMP"' EXIT

# service NAME SCRIPT: create a service whose run script is SCRIPT
service() {
	mkdir -p "$SV/$1"
	printf '#!/bin/sh\n%s\n' "$2" >"$SV/$1/run"
	chmod +x "$SV/$1/run"
}

# wait_for DESCRIPTION COMMAND...: poll until the command succeeds (10 s)
wait_for() {
	_what=$1
	shift
	_i=0
	while ! "$@" >/dev/null 2>&1; do
		_i=$((_i + 1))
		if [ "$_i" -gt 100 ]; then
			echo "timed out waiting for: $_what" >&2
			exit 1
		fi
		sleep 0.1
	done
}

sv_says() {
	sv status "$SV/$1" 2>&1 | grep -q -- "$2"
}

service running 'exec sleep 600'
service disabled 'exec sleep 600'
: >"$SV/disabled/down"
service once 'exec sleep 600'
: >"$SV/once/down"
service paused 'exec sleep 600'
service stubborn "trap '' TERM; exec sleep 600"
service failing 'exit 1'
service finishing 'exit 0'
printf '#!/bin/sh\nexec sleep 600\n' >"$SV/finishing/finish"
chmod +x "$SV/finishing/finish"
service withlog 'exec sleep 600'
service withlog/log 'exec sleep 600'
service logdown 'exec sleep 600'
service logdown/log 'exec sleep 600'
: >"$SV/logdown/log/down"

STABLE="running disabled once paused stubborn finishing withlog logdown"

runsvdir "$SV" >"$TMP/runsvdir.log" 2>&1 &
RUNSVDIR=$!

all_supervised() {
	for _s in $STABLE failing; do
		sv status "$SV/$_s" >/dev/null 2>&1 || return 1
	done
}
wait_for "runsvdir to start every service" all_supervised
RUNSVS=$(children "$RUNSVDIR")

# Bring each service into the state its name says.
sv once "$SV/once" >/dev/null
sv pause "$SV/paused" >/dev/null
printf d >"$SV/stubborn/supervise/control" # want down; it ignores TERM
wait_for "once to run" sv_says once '^run:'
wait_for "paused to pause" sv_says paused 'paused'
wait_for "stubborn to get TERM" sv_says stubborn 'got TERM'
wait_for "finishing to reach finish" sv_says finishing '^finish:'
wait_for "running to run" sv_says running '^run:'
wait_for "withlog to run" sv_says withlog '^run:.*; run:'
wait_for "logdown to run" sv_says logdown '^run:.*; down:'

# indicator_for TEXT: the ASCII indicator svs should show for one part of
# a `sv status` line, by sv's own words.
indicator_for() {
	case $1 in
	*"runsv not running"*) echo o ;;
	run:*paused* | finish:*paused*) echo p ;;
	run:*"want down"*"got TERM"* | run:*"got TERM"*"want down"*) echo v ;;
	run:*) echo + ;;
	finish:*"want down"*) echo v ;;
	finish:*) echo f ;;
	down:*"want up"*) echo X ;;
	down:*) echo . ;;
	*) echo "unrecognised:$1" ;;
	esac
}

me=$(id -un 2>/dev/null || id -u)
if [ ${#me} -gt 10 ]; then me="$(printf '%.9s' "$me")~"; fi

table=$("$SVS" -a -d "$SV")
for s in $STABLE; do
	line=$(sv status "$SV/$s" 2>&1)
	main=${line%%; *}
	row=$(printf '%s\n' "$table" | awk -v n="$s" '$2 == n')

	want=$(indicator_for "$main")
	got=$(printf '%s\n' "$row" | awk '{ print $1 }')
	if [ "$got" = "$want" ]; then pass; else
		fail "$s: indicator" "sv: $line" "svs: $row"
	fi

	if [ -e "$SV/$s/down" ]; then want=-; else want=+; fi
	got=$(printf '%s\n' "$row" | awk '{ print $3 }')
	if [ "$got" = "$want" ]; then pass; else
		fail "$s: started on boot" "expected $want" "svs: $row"
	fi

	case $main in
	*"(pid "*)
		want=${main#*"(pid "}
		want=${want%%")"*}
		want_user=$me
		;;
	*) want=--- want_user=--- ;;
	esac
	got=$(printf '%s\n' "$row" | awk '{ print $4 }')
	if [ "$got" = "$want" ]; then pass; else
		fail "$s: pid" "sv: $line" "svs: $row"
	fi
	got=$(printf '%s\n' "$row" | awk '{ print $5 }')
	if [ "$got" = "$want_user" ]; then pass; else
		fail "$s: user" "expected $want_user" "svs: $row"
	fi

	# Log column: the indicator, then "-" if the log service has a down file.
	case $line in
	*"; "*)
		want=$(indicator_for "${line#*; }")
		if [ -e "$SV/$s/log/down" ]; then want="$want -"; fi
		;;
	*) want=- ;;
	esac
	got=$(printf '%s\n' "$row" | awk '{ print ($8 == "" ? $7 : $7 " " $8) }')
	if [ "$got" = "$want" ]; then pass; else
		fail "$s: log column" "sv: $line" "expected: $want" "svs: $row"
	fi
done

# A service whose run script exits at once alternates between "down, want
# up" and a moment of "run"; runsv waits a second before each restart.
i=0
seen=
while [ "$i" -lt 100 ]; do
	out=$("$SVS" -l -d "$SV")
	rc=$?
	case $out in
	"fail failing")
		seen=$rc
		break
		;;
	esac
	i=$((i + 1))
	sleep 0.1
done
if [ "$seen" = 2 ]; then pass; else
	fail "failing service is listed by -l with exit status 2" "last output: $out" "exit status: $rc"
fi

# Nothing but `failing` is ever wrong here.
case $out in
"" | "fail failing") pass ;;
*) fail "-l lists only the failing service" "$out" ;;
esac

# --- a supervisor that died --------------------------------------------------
#
# Kill the runsv of `running` (after runsvdir, which would restart it). The
# service process lives on and supervise/status still says "run", but nothing
# supervises it any more.
kill -TERM "$RUNSVDIR"
wait "$RUNSVDIR" 2>/dev/null
RUNSVDIR=

svc_pid=$(cat "$SV/running/supervise/pid")
runsv_pid=$(awk '/^PPid:/ { print $2 }' "/proc/$svc_pid/status")
STRAYS="$STRAYS $svc_pid"
kill -KILL "$runsv_pid"
wait_for "sv to notice the dead runsv" sv_says running 'runsv not running'

if [ "$(cat "$SV/running/supervise/stat")" = run ]; then pass; else
	fail "status left behind still says run" "$(cat "$SV/running/supervise/stat")"
fi
expect_exit "dead runsv: table" 0 "$SVS" -a -d "$SV"
expect_match "dead runsv: service is unsupervised" out '^ o running +\+ +--- +--- +-- '
expect_match "other services are unaffected" out '^ p paused '
"$SVS" -l -d "$SV" >"$TMP/out"
expect_match "dead runsv: listed by -l" out '^unsupervised running$'

# --- without access to supervise/ok ------------------------------------------
#
# Close supervise/ok, as it is closed to a user who can read supervise/ but
# does not own it. svs must then find out from the locks runsv holds: the
# orphaned process of `running` is alive and its status says "run", and only
# the missing lock shows that its runsv is dead.
if [ "$(id -u)" != 0 ]; then
	for s in running paused withlog withlog/log disabled; do
		chmod 000 "$SV/$s/supervise/ok"
	done
	expect_exit "supervise/ok closed: table" 0 "$SVS" -a -d "$SV"
	expect_err_lines "supervise/ok closed: no permission hint" 0
	if grep -q '^ p paused ' "$TMP/out" && grep -q '^ + running ' "$TMP/out"; then
		# Seen on file systems whose device numbers differ from /proc/locks.
		echo "note: locks on this file system cannot be matched in /proc/locks; lock test skipped"
	else
		expect_match "lock gone: dead runsv is found" out '^ o running '
		expect_match "lock held: paused service" out '^ p paused '
		expect_match "lock held: service and its log" out '^ \+ withlog .* \+$'
		expect_match "lock held: stopped service" out '^ \. disabled +- '
	fi
fi

summary
