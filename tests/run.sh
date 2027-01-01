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

summary
