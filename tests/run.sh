#!/bin/sh
# svs test suite. Run through `make check`, or: SVS=build/svs sh tests/run.sh

. "$(dirname "$0")/lib.sh"

# --- check mode: exit codes ------------------------------------------------

d=$(newdir q-ok)
mksv "$d" one
mksv "$d" two state=down want=d down=1
mksv "$d" three state=run paused=1
mksv "$d" four state=finish
expect_exit "-q: all services healthy or stopped on purpose" 0 "$SVS" -q -d "$d"
expect_out "-q prints nothing" ""

d=$(newdir q-empty)
expect_exit "-q: empty service directory" 1 "$SVS" -q -d "$d"

d=$(newdir q-fail)
mksv "$d" good
mksv "$d" bad state=down want=u
expect_exit "-q: a service is down but wants up" 2 "$SVS" -q -d "$d"

d=$(newdir q-unknown)
mksv "$d" good
mkdir "$d/notaservice"
expect_exit "-q: a service cannot be checked" 3 "$SVS" -q -d "$d"

d=$(newdir q-dangling)
mksv "$d" good
ln -s /nonexistent/target "$d/dangling"
expect_exit "-q: dangling symlink cannot be checked" 3 "$SVS" -q -d "$d"

d=$(newdir q-precedence)
mksv "$d" bad state=down want=u
mkdir "$d/notaservice"
expect_exit "-q: failure takes precedence over unknown" 2 "$SVS" -q -d "$d"

d=$(newdir q-env)
mksv "$d" bad state=down want=u
expect_exit "-q: directory taken from SVDIR" 2 env SVDIR="$d" "$SVS" -q

# --- scanning the service directory ------------------------------------------

d=$(newdir scan-skip)
mksv "$d" real
mkdir "$d/.hidden"
: >"$d/README"
ln -s README "$d/link-to-file"
expect_exit "dot-directories and non-directories are not services" 0 "$SVS" -q -d "$d"
expect_exit "table with skipped entries" 0 "$SVS" -d "$d"
expect_lines "only the real service is listed" 2
expect_nomatch "dot-directory is not listed" plain 'hidden'

d=$(newdir scan-symlink)
avail=$(newdir scan-symlink-avail)
mksv "$avail" linked state=down want=u
ln -s "$avail/linked" "$d/linked"
expect_exit "a symlink to a service directory is followed" 2 "$SVS" -q -d "$d"

d=$(newdir scan-dangling)
ln -s /nonexistent/target "$d/dangling"
expect_exit "table with a dangling symlink" 0 "$SVS" -d "$d"
expect_match "dangling symlink is listed as unknown" plain '^ \? dangling +\? +--- '

d=$(newdir scan-sorted)
for n in delta alpha charlie bravo; do mksv "$d" "$n"; done
expect_exit "table of four services" 0 "$SVS" -d "$d"
expect_out_names() {
	_names=$(sed 1d "$TMP/plain" | awk '{print $2}' | tr '\n' ' ')
	if [ "$_names" = "$2" ]; then pass; else fail "$1" "got: $_names"; fi
}
expect_out_names "services are sorted by name" "alpha bravo charlie delta "

# The old code copied whole `struct dirent`s out of the directory stream and
# read past its buffer; it takes a large directory (and `make SAN=1 check`)
# to see it.
d=$(newdir scan-many)
awk 'BEGIN { for (i = 0; i < 3000; i++) printf "s%04d\n", i }' | (cd "$d" && xargs mkdir)
expect_exit "3000 entries" 0 "$SVS" -d "$d"
expect_lines "3000 entries are all listed" 3001
expect_exit "3000 entries, -q" 3 "$SVS" -q -d "$d"

# Paths used to be built in 256-byte buffers and were silently cut short.
long=$(awk 'BEGIN { for (i = 0; i < 250; i++) printf "a" }')
d=$(newdir "$long")
mksv "$d" svc
mksv "$d/svc" log
expect_exit "long service directory path" 0 "$SVS" -d "$d"
expect_match "log service is read under a long path" plain '^ ✓ svc .* ✓$'

# --- log services ------------------------------------------------------------

d=$(newdir log-states)
mksv "$d" haslog
mksv "$d/haslog" log
mksv "$d" logdown
mksv "$d/logdown" log state=run down=1
mksv "$d" nolog
mksv "$d" newlog
mkdir "$d/newlog/log"
mksv "$d" badlog
mksv "$d/badlog" log
printf 'garbage' >"$d/badlog/log/supervise/status"
mksv "$d" badlogdown
mksv "$d/badlogdown" log down=1
printf 'garbage' >"$d/badlogdown/log/supervise/status"
expect_exit "table with log services" 0 "$SVS" -d "$d"
expect_match "running log service" plain '^ ✓ haslog .* ✓$'
expect_match "log service with a down file is marked" plain '^ ✓ logdown .* ✓ -$'
expect_match "no log service" plain '^ ✓ nolog .* -$'
expect_match "log directory without a supervisor" plain '^ ✓ newlog .* ○$'
expect_match "unreadable log service has no stray mark" plain '^ ✓ badlog .* \?$'
expect_match "unreadable log service with a down file is marked" plain '^ ✓ badlogdown .* \? -$'

# --- states --------------------------------------------------------------------

# A status file says "run", but no runsv holds supervise/ok: the supervisor
# is gone and the file is stale.
d=$(newdir st-stale)
mksv "$d" stale ok=0
expect_exit "stale status: -q" 3 "$SVS" -q -d "$d"
expect_exit "stale status: table" 0 "$SVS" -d "$d"
expect_match "stale status is shown as unsupervised" plain '^ ○ stale '

d=$(newdir st-new)
mkdir "$d/fresh"
expect_exit "directory runsv has not picked up yet: table" 0 "$SVS" -d "$d"
expect_match "directory without supervise/ is unsupervised" plain '^ ○ fresh '

d=$(newdir st-want)
mksv "$d" once state=run want=d
mksv "$d" stopping state=run want=d term=1
mksv "$d" restarting state=run want=u term=1
mksv "$d" finishdown state=finish want=d
mksv "$d" finishing state=finish want=u
mksv "$d" paused state=run paused=1 want=d term=1
expect_exit "want/TERM combinations: table" 0 "$SVS" -d "$d"
expect_match "sv once: running, not stopping" plain '^ ✓ once '
expect_match "want down and TERM sent: stopping" plain '^ ▼ stopping '
expect_match "TERM sent but wants up (restart): running" plain '^ ✓ restarting '
expect_match "finish script with want down: stopping" plain '^ ▼ finishdown '
expect_match "finish script: finishing" plain '^ ▽ finishing '
expect_match "paused wins over stopping" plain '^ ◷ paused '
expect_exit "none of these is a failure" 0 "$SVS" -q -d "$d"

d=$(newdir st-garbage)
mksv "$d" short
printf 'x' >"$d/short/supervise/status"
mksv "$d" long
printf 'xxxxxxxxxxxxxxxxxxxxxxxxx' >"$d/long/supervise/status"
mksv "$d" badstate state=7
mksv "$d" nostatus status=0
expect_exit "malformed status files: table" 0 "$SVS" -d "$d"
expect_match "short status file" plain '^ \? short '
expect_match "long status file" plain '^ \? long '
expect_match "state byte out of range" plain '^ \? badstate '
expect_match "supervised but no status file" plain '^ \? nostatus '
expect_exit "malformed status files: -q" 3 "$SVS" -q -d "$d"

if [ "$(id -u)" != 0 ]; then
	d=$(newdir st-perm)
	mksv "$d" locked
	chmod 000 "$d/locked/supervise"
	expect_exit "no permission: table" 0 "$SVS" -d "$d"
	expect_match "unreadable supervise/ is unknown" plain '^ \? locked '
	expect_exit "no permission: -q" 3 "$SVS" -q -d "$d"
	chmod 700 "$d/locked/supervise"
fi

# --- check mode: log services -------------------------------------------------

d=$(newdir ql-fail)
mksv "$d" svc
mksv "$d/svc" log state=down want=u
expect_exit "-q: failed log service is a failure" 2 "$SVS" -q -d "$d"

d=$(newdir ql-stale)
mksv "$d" svc
mksv "$d/svc" log ok=0
expect_exit "-q: unsupervised log service" 3 "$SVS" -q -d "$d"

d=$(newdir ql-stopped)
mksv "$d" svc
mksv "$d/svc" log state=down want=d down=1
expect_exit "-q: log service stopped on purpose is fine" 0 "$SVS" -q -d "$d"

d=$(newdir ql-parent)
mksv "$d" svc ok=0
mksv "$d/svc" log state=down want=u
expect_exit "-q: log of an unsupervised service is not judged" 3 "$SVS" -q -d "$d"

# --- table ---------------------------------------------------------------------

# The log column used to be assembled in a 22-byte buffer that an orange
# indicator plus " -" overran by one byte; a hardened build aborted here.
d=$(newdir tb-logmark)
mksv "$d" stopped
mksv "$d/stopped" log state=down want=d down=1
mksv "$d" paused
mksv "$d/paused" log state=run paused=1 down=1
mksv "$d" stopping
mksv "$d/stopping" log state=run want=d term=1 down=1
expect_exit "log service down, with a down file" 0 "$SVS" -d "$d"
expect_match "stopped log service, not started on boot" plain '^ ✓ stopped .* ■ -$'
expect_match "paused log service, not started on boot" plain '^ ✓ paused .* ◷ -$'
expect_match "stopping log service, not started on boot" plain '^ ✓ stopping .* ▼ -$'

d=$(newdir tb-bigpid)
mksv "$d" big pid=4194303
mksv "$d" small
expect_exit "seven-digit pid" 0 "$SVS" -d "$d"
expect_match "pid is printed in full" plain '^ ✓ big +\+  4194303  '
expect_match "header widens with the pid column" plain '^   SERVICE  A  PID      USER '

d=$(newdir tb-elapsed)
mksv "$d" a-minutes age=100
mksv "$d" b-hours age=$((5 * 3600 + 100))
mksv "$d" c-days age=$((2 * 86400 + 100))
mksv "$d" d-weeks age=$((29 * 86400))
mksv "$d" e-months age=$((45 * 86400))
mksv "$d" f-months age=$((360 * 86400))
mksv "$d" g-years age=$((400 * 86400))
mksv "$d" h-future age=-1000
expect_exit "elapsed time" 0 "$SVS" -d "$d"
expect_match "minutes" plain '^ ✓ a-minutes .* 1m +-$'
expect_match "hours" plain '^ ✓ b-hours .* 5h +-$'
expect_match "days" plain '^ ✓ c-days .* 2d +-$'
expect_match "29 days is 4 weeks" plain '^ ✓ d-weeks .* 4w +-$'
expect_match "45 days is 1 month" plain '^ ✓ e-months .* 1M +-$'
expect_match "360 days is 12 months, not a year" plain '^ ✓ f-months .* 12M +-$'
expect_match "400 days is 1 year" plain '^ ✓ g-years .* 1y +-$'
expect_match "a time in the future counts as now" plain '^ ✓ h-future .* 0s +-$'

d=$(newdir tb-names)
mksv "$d" "$(printf 'ev\033[31mil')"
mksv "$d" uber
mksv "$d" über
expect_exit "odd service names" 0 "$SVS" -d "$d"
expect_match "control characters in a name are replaced" out 'ev\?\[31mil'
# ü is two bytes but one column: the rows must differ by exactly one byte.
ascii_len=$(grep ' uber ' "$TMP/plain" | wc -c)
utf8_len=$(grep ' über ' "$TMP/plain" | wc -c)
if [ $((utf8_len - ascii_len)) = 1 ]; then pass; else
	fail "non-ASCII name keeps the columns aligned" "row lengths: $ascii_len and $utf8_len bytes"
fi

# The whole table, for one service in each state.
user=$(id -un 2>/dev/null || id -u)
if [ ${#user} -gt 10 ]; then user="$(printf '%.9s' "$user")~"; fi
self=$$
pidw=5
if [ ${#self} -gt 5 ]; then pidw=${#self}; fi
d=$(newdir tb-golden)
mksv "$d" alpha
mksv "$d/alpha" log
mksv "$d" bravo state=down want=u pid=0 age=100
mksv "$d" charlie state=down want=d down=1 age=4000
mksv "$d/charlie" log state=down want=d down=1
mksv "$d" delta state=finish down=1
mksv "$d" echo state=run paused=1
mksv "$d" foxtrot state=run want=d term=1
mksv "$d" golf ok=0
mksv "$d/golf" log ok=0 down=1
mksv "$d" hotel
printf 'garbage' >"$d/hotel/supervise/status"
expect_exit "table with every state" 0 "$SVS" -d "$d"
expected=$(
	printf "   SERVICE  A  %-${pidw}s  USER       TIME   LOG\n" PID
	printf " ✓ alpha    +  %-${pidw}s  %-10s 1m     ✓\n" $$ "$user"
	printf " ✗ bravo    +  %-${pidw}s  ---        1m     -\n" ---
	printf " ■ charlie  -  %-${pidw}s  ---        1h     ■ -\n" ---
	printf " ▽ delta    -  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " ◷ echo     +  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " ▼ foxtrot  +  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " ○ golf     +  %-${pidw}s  ---        --     ○ -\n" ---
	printf " ? hotel    +  %-${pidw}s  ---        --     -\n" ---
)
if [ "$(cat "$TMP/plain")" = "$expected" ]; then pass; else
	fail "table with every state" "expected:" "$expected" "got:" "$(cat "$TMP/plain")"
fi

# --- colour and character set ----------------------------------------------

# $d is the "every state" directory from above.
expect_exit "stdout is not a terminal: no colour" 0 "$SVS" -d "$d"
expect_nomatch "no escape sequences when piped" out "$ESC"

expect_exit "-c always" 0 "$SVS" -c always -d "$d"
expect_match "-c always colours the output" out "^ $ESC\\[0;32m✓$ESC\\[0m alpha "
expect_match "-c always: header is bold" out "^$ESC\\[1m   SERVICE .* LOG$ESC\\[0m\$"
if [ "$(cat "$TMP/plain")" = "$expected" ]; then pass; else
	fail "colour does not change the layout" "got:" "$(cat "$TMP/plain")"
fi

expect_exit "NO_COLOR with -c always" 0 env NO_COLOR=1 "$SVS" -c always -d "$d"
expect_match "an explicit -c always wins over NO_COLOR" out "$ESC"

expect_exit "-c never" 0 "$SVS" -c never -d "$d"
expect_nomatch "-c never" out "$ESC"


# With a terminal on stdout. script(1) provides one, where it is installed.
if script -qec true /dev/null >/dev/null 2>&1; then
	on_tty() {
		script -qec "$*" /dev/null
	}
	expect_exit "terminal: colour" 0 on_tty "$SVS" -d "$d"
	expect_match "colour on a terminal" out "$ESC\\[0;32m"
	expect_exit "terminal, NO_COLOR" 0 on_tty env NO_COLOR=1 "$SVS" -d "$d"
	expect_nomatch "NO_COLOR turns colour off" out "$ESC\\[0;32m"
	expect_exit "terminal, NO_COLOR empty" 0 on_tty env NO_COLOR= "$SVS" -d "$d"
	expect_match "an empty NO_COLOR is ignored" out "$ESC\\[0;32m"
	expect_exit "terminal, TERM=dumb" 0 on_tty env TERM=dumb "$SVS" -d "$d"
	expect_nomatch "TERM=dumb turns colour off" out "$ESC\\[0;32m"
	expect_exit "terminal, -c never" 0 on_tty "$SVS" -c never -d "$d"
	expect_nomatch "-c never on a terminal" out "$ESC\\[0;32m"
else
	echo "note: script(1) not available; colour-on-terminal tests skipped"
fi

ascii_expected=$(
	printf "   SERVICE  A  %-${pidw}s  USER       TIME   LOG\n" PID
	printf " + alpha    +  %-${pidw}s  %-10s 1m     +\n" $$ "$user"
	printf " X bravo    +  %-${pidw}s  ---        1m     -\n" ---
	printf " . charlie  -  %-${pidw}s  ---        1h     . -\n" ---
	printf " f delta    -  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " p echo     +  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " v foxtrot  +  %-${pidw}s  %-10s 1m     -\n" $$ "$user"
	printf " o golf     +  %-${pidw}s  ---        --     o -\n" ---
	printf " ? hotel    +  %-${pidw}s  ---        --     -\n" ---
)
expect_exit "-a" 0 "$SVS" -a -d "$d"
expect_out "-a: ASCII indicators" "$ascii_expected"
expect_exit "LC_ALL=C" 0 env LC_ALL=C "$SVS" -d "$d"
expect_out "no UTF-8 locale: ASCII indicators" "$ascii_expected"
expect_exit "TERM=linux" 0 env TERM=linux "$SVS" -d "$d"
expect_out "Linux console: ASCII indicators" "$ascii_expected"

d=$(newdir cs-names)
mksv "$d" über
mksv "$d" uber
expect_exit "non-ASCII name, ASCII output" 0 "$SVS" -a -d "$d"
expect_match "non-ASCII bytes in a name are replaced" out '^ \+ \?\?ber +\+ '
if LC_ALL=C grep -q '[^ -~]' "$TMP/out"; then
	fail "ASCII output is pure ASCII" "$(cat "$TMP/out")"
else
	pass
fi

# --- command line ----------------------------------------------------------

d=$(newdir cl-ok)
mksv "$d" one

# Usage errors: exit 100, one message and the usage line, nothing on stdout.
usage_error() {
	_what=$1
	shift
	expect_exit "$_what: exit status" 100 "$@"
	expect_out "$_what: nothing on stdout" ""
	expect_err_lines "$_what: one message and the usage line" 2
	expect_match "$_what: usage line" err '^usage: svs '
}
usage_error "-d without an argument" "$SVS" -d
usage_error "unknown option" "$SVS" -x -d "$d"
usage_error "unknown long option" "$SVS" --bogus -d "$d"
usage_error "stray operand" "$SVS" -d "$d" sshd
usage_error "-q with -l" "$SVS" -q -l -d "$d"
usage_error "bad -c value" "$SVS" -c sometimes -d "$d"
usage_error "empty -d" "$SVS" -d ""
usage_error "empty SVDIR" env SVDIR= "$SVS"

# Run-time errors: exit 111 and one message.
expect_exit "missing directory" 111 "$SVS" -d "$TMP/nonexistent"
expect_err_lines "missing directory: one message" 1
expect_match "missing directory: message names it" err "^svs: cannot read $TMP/nonexistent: "
expect_exit "missing directory, -q" 111 "$SVS" -q -d "$TMP/nonexistent"
expect_exit "not a directory" 111 "$SVS" -d "$d/one/supervise/status"
if [ -c /dev/full ]; then
	"$SVS" -d "$d" >/dev/full 2>"$TMP/err"
	if [ $? = 111 ]; then pass; else fail "write error on stdout is reported"; fi
fi

expect_exit "--help" 0 "$SVS" --help
expect_match "--help prints the usage" out '^Usage: svs '
expect_err_lines "--help: nothing on stderr" 0
expect_exit "-h" 0 "$SVS" -h
expect_match "-h prints the usage" out '^Usage: svs '
expect_exit "--version" 0 "$SVS" --version
expect_match "--version" out '^svs version [0-9]'
expect_exit "-v" 0 "$SVS" -v
expect_match "-v" out '^svs version [0-9]'

expect_exit "long options" 0 "$SVS" --dir="$d" --color=never --ascii
expect_match "long options give the table" out '^ \+ one '
expect_exit "--quiet" 0 "$SVS" --quiet --dir "$d"
expect_out "--quiet prints nothing" ""

# --- list mode -------------------------------------------------------------

expect_exit "-l: all well" 0 "$SVS" -l -d "$d"
expect_out "-l: nothing to list" ""

d=$(newdir ls-empty)
expect_exit "-l: empty directory" 1 "$SVS" -l -d "$d"
expect_out "-l: empty directory lists nothing" ""

d=$(newdir ls-mixed)
mksv "$d" alpha
mksv "$d" bravo state=down want=u
mksv "$d" charlie
mksv "$d/charlie" log state=down want=u
mksv "$d" delta ok=0
mksv "$d/delta" log state=down want=u
mksv "$d" echo
printf 'garbage' >"$d/echo/supervise/status"
mksv "$d" foxtrot state=down want=d down=1
mksv "$d" "$(printf 'go\nlf')" state=down want=u
expect_exit "-l: failures and unknowns" 2 "$SVS" -l -d "$d"
expect_out "-l: one line per problem" "fail bravo
fail charlie/log
unsupervised delta
unknown echo
fail go?lf"
expect_exit "--list" 2 "$SVS" --list -d "$d"
expect_lines "--list is -l" 5
expect_exit "-q agrees with -l" 2 "$SVS" -q -d "$d"

d=$(newdir ls-unknown)
mksv "$d" alpha ok=0
expect_exit "-l: only unknowns" 3 "$SVS" -l -d "$d"
expect_out "-l: unsupervised service" "unsupervised alpha"

# --- permission hint -------------------------------------------------------

if [ "$(id -u)" != 0 ]; then
	d=$(newdir perm-hint)
	mksv "$d" locked
	mksv "$d" lockeddown down=1
	mksv "$d/lockeddown" log down=1
	mksv "$d" open
	chmod 000 "$d/locked/supervise" "$d/lockeddown/supervise" "$d/lockeddown/log/supervise"
	expect_exit "unreadable service: table" 0 "$SVS" -d "$d"
	# The down file is outside supervise/, so column A is still known.
	expect_match "no permission, no down file: A is +" out '^ \? locked +\+ +--- +--- +-- +-$'
	expect_match "no permission, down file: A is -" out '^ \? lockeddown +- +--- +--- +-- +\? -$'
	expect_err_lines "one hint on stderr" 1
	expect_match "hint mentions permission" err '^svs: permission denied'
	expect_exit "unreadable service: -q" 3 "$SVS" -q -d "$d"
	expect_err_lines "-q stays silent" 0
	expect_exit "unreadable service: -l" 3 "$SVS" -l -d "$d"
	expect_out "-l names them" "unknown locked
unknown lockeddown"
	expect_err_lines "-l: no hint" 0
	chmod 700 "$d/locked/supervise" "$d/lockeddown/supervise" "$d/lockeddown/log/supervise"
fi
# supervise/ can be read, but supervise/ok cannot be opened: the position of
# a user who was given access to supervise/ through a group. The status is
# shown as recorded, since runsv cannot be checked.
if [ "$(id -u)" != 0 ]; then
	# closed_ok DIR: give the service a supervise/ok nobody may open
	closed_ok() {
		mkfifo -m 000 "$1/supervise/ok"
	}
	d=$(newdir perm-group)
	mksv "$d" running ok=0
	closed_ok "$d/running"
	mksv "$d" failed ok=0 state=down want=u
	closed_ok "$d/failed"
	mksv "$d" disabled ok=0 state=down want=d down=1
	closed_ok "$d/disabled"
	mksv "$d" withlog ok=0
	closed_ok "$d/withlog"
	mksv "$d/withlog" log ok=0 state=down want=u
	closed_ok "$d/withlog/log"
	mksv "$d" gone ok=0 pid=4194303
	closed_ok "$d/gone"
	expect_exit "supervise/ok closed, status readable: table" 0 "$SVS" -d "$d"
	expect_match "running service is shown from its status" out "^ ✓ running +\\+ +$$ "
	expect_match "failed service is shown from its status" out '^ ✗ failed '
	expect_match "stopped service is shown from its status" out '^ ■ disabled +- '
	expect_match "log service is shown from its status" out '^ ✓ withlog .* ✗$'
	expect_match "recorded process that does not exist: stale" out '^ ○ gone '
	expect_err_lines "no permission hint" 0
	expect_exit "supervise/ok closed: -l" 2 "$SVS" -l -d "$d"
	expect_out "-l judges the recorded status" "fail failed
unsupervised gone
fail withlog/log"
fi

# The same position, with lock files as runsv keeps them. runsv holds a lock
# on supervise/lock while it lives, and /proc/locks shows it, so svs can tell
# a live supervisor from a dead one after all. flock(1) plays runsv here.
#
# lock_key FILE: the file as /proc/locks names it, major:minor:inode
lock_key() {
	_dev=$(stat -c %d "$1") _ino=$(stat -c %i "$1")
	printf '%02x:%02x:%s\n' $(((_dev >> 8) & 0xfff)) $(((_dev & 0xff) | ((_dev >> 12) & 0xfff00))) "$_ino"
}
if [ "$(id -u)" = 0 ]; then
	: # root may open supervise/ok whatever its mode
elif ! command -v flock >/dev/null 2>&1; then
	echo "note: flock(1) not available; lock tests skipped"
else
	d=$(newdir perm-locks)
	mksv "$d" alive ok=0
	mksv "$d" dead ok=0
	mksv "$d" exited ok=0 pid=4194303
	mksv "$d" nolock ok=0
	for n in alive dead exited nolock; do closed_ok "$d/$n"; done
	for n in alive dead exited; do : >"$d/$n/supervise/lock"; done
	exec 7>"$d/alive/supervise/lock" 8>"$d/exited/supervise/lock"
	flock -x 7
	flock -x 8
	if ! grep -q " $(lock_key "$d/alive/supervise/lock") " /proc/locks 2>/dev/null; then
		# Some file systems report another device number than /proc/locks.
		echo "note: locks on this file system cannot be matched in /proc/locks; lock tests skipped"
	else
		expect_exit "lock files: table" 0 "$SVS" -d "$d"
		expect_match "lock held: supervisor is alive" out '^ ✓ alive '
		expect_match "lock not held: supervisor is dead" out '^ ○ dead '
		expect_match "lock held: a missing process is not held against it" out '^ ✓ exited +\+ +4194303 '
		expect_match "no lock file: status as recorded" out '^ ✓ nolock '
		expect_exit "lock files: -l" 3 "$SVS" -l -d "$d"
		expect_out "-l names the dead one" "unsupervised dead"

		# With no lock held anywhere there is nothing to show that lookups
		# work on this file system, so nothing is concluded from them.
		exec 7>&- 8>&-
		expect_exit "no locks held: table" 0 "$SVS" -d "$d"
		expect_match "no reference lock: status as recorded" out '^ ✓ dead '
		expect_match "no reference lock: missing process gives it away" out '^ ○ exited '
	fi
	exec 7>&- 8>&-
fi

expect_exit "no hint when everything is readable" 0 "$SVS" -d "$(newdir perm-none)"
expect_err_lines "no hint" 0

summary
