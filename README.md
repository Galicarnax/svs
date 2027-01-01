# svs

View and check the status of `runit` services.

## Description

`svs` shows the status of all services in a `runit` service directory.
It reads the binary `supervise/status` of each service directly (so
it's not a wrapper around `sv`). The output format is inspired by
[`vsv`](https://github.com/bahamas10/vsv). Unlike `vsv`, the output is
more compact and more informative about statuses (not just
`run`/`down`/`finish`). It also has a check mode that reports through
the exit status (e.g., for periodic checks with cron).

## Usage

```
svs [-d dir] [-q | -l] [-c when] [-a]
```

See `svs(1)` for the full manual.

### View

Without options, `svs` pretty-prints the status of all services from
`$SVDIR` or, if not set, `/var/service`. Indicate a custom directory with
`-d <dir>`.

<img src="assets/screenshot.png" width="600" />

The status indicators are:

| | ASCII | State |
|---|---|---|
| `✓` | `+` | running (*sv*: `run`) |
| `✗` | `X` | failed (*sv*: `down`, but `want up`) |
| `■` | `.` | stopped (*sv*: `down`, no `want up`) |
| `▽` | `f` | finishing (*sv*: `finish`, no `want down`; the service restarts afterwards) |
| `◷` | `p` | paused (*sv*: `run` or `finish`, and `paused`) |
| `▼` | `v` | stopping (*sv*: `run` with `want down` and `got TERM`, or `finish` with `want down`; the service stays down afterwards) |
| `○` | `o` | unsupervised (*sv*: `runsv not running`) |
| `?` | `?` | cannot be read (dangling symlink, no permission, damaged status file) |

A service started with `sv once` is running with `want down`, but nothing
has told it to stop; it is shown as running.

A service is unsupervised when no `runsv` process is alive for it. The
status file such a service may have is left over from a supervisor that
is gone, so it is not shown.

The same indicators are used for the log service in the `LOG` column
(`-` if the service has none).

The `A` column indicates if the service autostarts on boot (`+`,
"enabled") or not (`-`, "disabled"), i.e. if the `down` file is absent or
present in the service directory. For log services, nothing is shown if
the log is "enabled", and `-` is shown after the indicator if it is
"disabled".

Similar to `vsv`, the time elapsed since the last state change is
highlighted differently for <1m, <5m, <1h ago.

Colour is used only when the output goes to a terminal; `NO_COLOR` and
`TERM=dumb` turn it off, and `-c always|never|auto` overrides. The ASCII
indicators are used when the locale is not UTF-8 and on the Linux
console, or with `-a`.

### Check

With `-q`, `svs` prints nothing and exits with a status code, in this
order:

- `1` - if there are no services in the service directory
- `2` - if at least one service (or log service) fails
- `3` - if at least one service (or log service) is unsupervised or cannot be read
- `0` - otherwise (each service is running, paused, stopping, finishing or stopped)

`-l` does the same, and also prints one line for each service that is
not well:

```
$ svs -l
fail sshd
fail nginx/log
unsupervised foo
```

Nothing is printed when all is well, which makes it suitable for cron:

```
*/10 * * * * svs -l
```

In any mode, `svs` exits with `100` on a usage error and with `111` if
the service directory cannot be read.

### Limitations

- `runsv` creates `supervise` directories that only their owner can
  enter, so by default system services can only be examined by root. For
  other users they show as `?`; only the `A` column is filled in, since
  the `down` file is outside `supervise`.
- If you open the `supervise` directories up to other users (a group with
  read and search permission, say), `svs` shows them the status too. It
  cannot use `supervise/ok` to check that `runsv` is alive, as that stays
  with the owner; instead it looks in `/proc/locks` for the lock `runsv`
  holds on `supervise/lock`. On file systems where that lookup cannot
  work (btrfs is one), the recorded status is taken at face value, unless
  it names a process that no longer exists.
- A check is a snapshot. A service that runs for a few seconds and then
  dies is "running" most of the time, so a single check can miss it. The
  `TIME` column gives it away: it never grows.
- The `USER` column is read from `/proc` and needs Linux.

## Installation

Use the `xbps` template: https://github.com/Galicarnax/void-packages/blob/custompack/srcpkgs/svs/template

Or, if you are happy with your package manager being unaware of `svs`:

```
make
sudo make install              # under /usr/local
sudo make install PREFIX=/usr  # or under /usr
```

`CC`, `CFLAGS`, `CPPFLAGS`, `LDFLAGS`, `PREFIX`, `BINDIR`, `MANDIR` and
`DESTDIR` are honoured.

## Tests

```
make check
```

The tests build service directories by hand and need neither `runit` nor
root. If `runit` is installed, a second set runs a private `runsvdir` and
compares `svs` against `sv status`. `make SAN=1 check` runs both with
AddressSanitizer and UBSan.
