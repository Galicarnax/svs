# Helpers for the svs test suite. POSIX sh; sourced by run.sh.
#
# The tests do not need runit. They build service directories by hand,
# writing the 20-byte supervise/status file that runsv would write:
#
#   bytes 0-7    time of last state change, TAI64 seconds, big-endian
#   bytes 8-11   nanoseconds (unused here)
#   bytes 12-15  pid, little-endian
#   byte  16     paused (0/1)
#   byte  17     want ('u' or 'd')
#   byte  18     TERM sent (0/1)
#   byte  19     state (0 down, 1 run, 2 finish)

: "${SVS:?SVS must point to the svs binary}"

# A fixed environment: no colour or directory settings leaking in from the
# caller. The locale is chosen further down.
unset NO_COLOR LANG LANGUAGE LC_ALL LC_CTYPE SVDIR
TERM=xterm
export TERM

TMP=$(mktemp -d "${TMPDIR:-/tmp}/svs-test.XXXXXX") || exit 1
trap 'rm -rf "$TMP"' EXIT
trap 'exit 1' INT TERM HUP

# runsv keeps supervise/ok open for reading; that is how sv (and svs) can
# tell that a supervisor is alive. One FIFO, held open here and hard-linked
# into every fake service, plays that part.
mkfifo "$TMP/ok.fifo"
exec 9<>"$TMP/ok.fifo"

passed=0
failed=0

# byte N: write one byte with value N to stdout
byte() {
	# shellcheck disable=SC2059
	printf "\\$(printf '%03o' "$1")"
}

# mksv DIR NAME [key=value ...]
#
#   state=run|down|finish   default run
#   want=u|d                default u
#   pid=N                   default: pid of the test shell (0 when down)
#   paused=0|1  term=0|1    default 0
#   age=SECONDS             time since last state change, default 100
#   down=1                  create the `down` file
#   ok=0                    no live supervisor (stale status)
#   status=0                supervise/ exists but has no status file
mksv() {
	_dir=$1/$2
	shift 2
	_state=run _want=u _pid= _paused=0 _term=0 _age=100 _down=0 _ok=1 _status=1
	for _kv in "$@"; do
		case $_kv in
		state=* | want=* | pid=* | paused=* | term=* | age=* | down=* | ok=* | status=*)
			eval "_${_kv%%=*}=\${_kv#*=}"
			;;
		*)
			echo "mksv: bad argument: $_kv" >&2
			exit 1
			;;
		esac
	done

	case $_state in
	down) _st=0 ;;
	run) _st=1 ;;
	finish) _st=2 ;;
	*) _st=$_state ;;
	esac
	if [ -z "$_pid" ]; then
		if [ "$_st" = 0 ]; then _pid=0; else _pid=$$; fi
	fi
	case $_want in
	u) _w=117 ;;
	d) _w=100 ;;
	esac

	mkdir -p "$_dir/supervise"
	if [ "$_status" = 1 ]; then
		# TAI64 label: 2^62 + 10 + unix time
		_t=$(($(date +%s) - _age + 10))
		{
			byte 64
			byte 0
			byte 0
			byte 0
			byte $(((_t >> 24) & 255))
			byte $(((_t >> 16) & 255))
			byte $(((_t >> 8) & 255))
			byte $((_t & 255))
			byte 0
			byte 0
			byte 0
			byte 0
			byte $((_pid & 255))
			byte $(((_pid >> 8) & 255))
			byte $(((_pid >> 16) & 255))
			byte $(((_pid >> 24) & 255))
			byte "$_paused"
			byte "$_w"
			byte "$_term"
			byte "$_st"
		} >"$_dir/supervise/status"
	fi
	if [ "$_ok" = 1 ]; then
		ln "$TMP/ok.fifo" "$_dir/supervise/ok"
	fi
	if [ "$_down" = 1 ]; then
		: >"$_dir/down"
	fi
}

# The tests expect UTF-8 output unless they say otherwise, so they need a
# UTF-8 locale. Which names exist depends on the C library; svs itself is
# asked, since not every system has locale(1).
mksv "$TMP/locale-probe" svc
for _loc in C.UTF-8 C.utf8 en_US.UTF-8; do
	if LC_ALL=$_loc "$SVS" -d "$TMP/locale-probe" 2>/dev/null | grep -q '✔'; then
		LC_ALL=$_loc
		export LC_ALL
		break
	fi
done
if [ -z "${LC_ALL:-}" ]; then
	echo "tests: no UTF-8 locale found (tried C.UTF-8 and en_US.UTF-8)" >&2
	exit 1
fi

# newdir NAME: create an empty service directory and print its path
newdir() {
	rm -rf "${TMP:?}/$1"
	mkdir -p "$TMP/$1"
	printf '%s\n' "$TMP/$1"
}

pass() {
	passed=$((passed + 1))
}

fail() {
	failed=$((failed + 1))
	printf 'FAIL: %s\n' "$1"
	shift
	for _l in "$@"; do
		printf '      %s\n' "$_l"
	done
}

ESC=$(printf '\033')

# expect_exit DESCRIPTION CODE COMMAND...
# Runs the command with stdout and stderr captured in $TMP/out and $TMP/err.
# $TMP/plain is stdout with colour escapes removed.
expect_exit() {
	_desc=$1 _code=$2
	shift 2
	"$@" >"$TMP/out" 2>"$TMP/err"
	_got=$?
	sed "s/$ESC\\[[0-9;]*m//g" "$TMP/out" >"$TMP/plain"
	if [ "$_got" = "$_code" ]; then
		pass
	else
		fail "$_desc" "expected exit $_code, got $_got" "stderr: $(head -n 3 "$TMP/err")"
	fi
}

# expect_out DESCRIPTION EXPECTED: compare stdout of the last expect_exit
expect_out() {
	if [ "$(cat "$TMP/out")" = "$2" ]; then
		pass
	else
		fail "$1" "expected stdout:" "$2" "got:" "$(cat "$TMP/out")"
	fi
}

# expect_err_lines DESCRIPTION N: stderr of the last expect_exit has N lines
expect_err_lines() {
	_n=$(($(wc -l <"$TMP/err")))
	if [ "$_n" = "$2" ]; then
		pass
	else
		fail "$1" "expected $2 line(s) on stderr, got $_n:" "$(cat "$TMP/err")"
	fi
}

# expect_lines DESCRIPTION N: stdout of the last expect_exit has N lines
expect_lines() {
	_n=$(($(wc -l <"$TMP/out")))
	if [ "$_n" = "$2" ]; then
		pass
	else
		fail "$1" "expected $2 line(s) on stdout, got $_n"
	fi
}

# expect_match DESCRIPTION FILE ERE / expect_nomatch: grep -E on out, plain
# or err
expect_match() {
	if grep -Eq -- "$3" "$TMP/$2"; then
		pass
	else
		fail "$1" "no match for /$3/ in $2:" "$(cat "$TMP/$2")"
	fi
}

expect_nomatch() {
	if grep -Eq -- "$3" "$TMP/$2"; then
		fail "$1" "unexpected match for /$3/ in $2:" "$(cat "$TMP/$2")"
	else
		pass
	fi
}

summary() {
	printf '%d passed, %d failed\n' "$passed" "$failed"
	[ "$failed" = 0 ]
}
