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
expect_match "dangling symlink is listed as unknown" plain '^ \? dangling '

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
expect_match "log service is read under a long path" plain '^ ✔ svc .* ✔$'

# --- log services ------------------------------------------------------------

d=$(newdir log-states)
mksv "$d" haslog
mksv "$d/haslog" log
mksv "$d" logdown
mksv "$d/logdown" log state=run down=1
mksv "$d" nolog
mksv "$d" badlog
mkdir "$d/badlog/log"
expect_exit "table with log services" 0 "$SVS" -d "$d"
expect_match "running log service" plain '^ ✔ haslog .* ✔$'
expect_match "log service with a down file is marked" plain '^ ✔ logdown .* ✔ -$'
expect_match "no log service" plain '^ ✔ nolog .* -$'
expect_match "unreadable log service has no stray mark" plain '^ ✔ badlog .* \?$'

summary
