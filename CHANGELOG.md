# Changelog

## 0.1.1 (2027-01-01)

### Fixed

- Services were shown as `?` to a user who can read `supervise/` but does
  not own it, for instance when the directories are opened up to a group.
  0.1.0 gave up when it could not open `supervise/ok` to check that
  `runsv` is alive. The status is now shown in that case, as 0.0.1 did.

### Added

- For such a user, a dead `runsv` is detected through `/proc/locks`:
  `runsv` holds a lock on `supervise/lock` for as long as it lives. Where
  the lock cannot be looked up (some file systems report device numbers
  that differ from those in `/proc/locks`), the recorded status is shown,
  unless it names a process that no longer exists.

## 0.1.0 (2027-01-01)

A rework of 0.0.1. Several things a script may rely on have changed; they
are listed first.

### Changed

- Exit status 1 now only means "the service directory is empty". Usage
  errors exit with 100; a directory that cannot be read, or a write
  error, with 111.
- A service whose `runsv` is not running is reported as unsupervised
  (`○`) instead of by its leftover status file, and `-q` exits 3 for it.
  A directory `runsvdir` has not picked up yet is unsupervised too; it
  used to be `?`.
- `-q` also judges log services: a log service that is down but should be
  up is a failure (exit 2).
- A running service with "want down" is shown as stopping (`▼`) only if
  TERM has been sent to it. A service started with `sv once` is shown as
  running.
- The indicators for running, failed and paused are now `✓`, `✗` and
  `◷` (were `✔`, `✘` and `⏸`). The old check mark and pause sign have
  emoji forms and were drawn as colour emoji on some systems; the pause
  sign is also missing from most fonts.
- Colour is used only when standard output is a terminal, `NO_COLOR` is
  not set and `TERM` is not `dumb`.
- Names starting with a dot are skipped, as `runsvdir` does. A symlink to
  something that is not a directory is skipped.
- A user ID without a passwd entry is shown as a number instead of `***`.
- Months are 30 days and years 365 days in the TIME column (were 28 and
  336).
- `make install` installs under `/usr/local` unless `PREFIX` is set.

### Added

- `-l`, `--list`: like `-q`, but names the services that are not well.
- `-c`, `--color`: `auto`, `always` or `never`.
- `-a`, `--ascii`: ASCII indicators; the default without a UTF-8 locale
  and on the Linux console.
- Long forms of all options, including `--help` and `--version`.
- A hint on stderr when services cannot be read for lack of permission.
- The `A` column, and the `-` mark of a log service, are shown for
  services whose status cannot be read, as long as the service directory
  itself can. Where even that is unknown, `A` shows `?`.
- Manual page `svs(1)`.
- Test suite (`make check`), including a test against a real `runsvdir`
  when runit is installed.

### Fixed

- Crash (`buffer overflow detected` in hardened builds) when a log
  service with a `down` file was stopped, paused or stopping.
- Out-of-bounds read while listing the service directory, and a possible
  heap overflow if a service was added at the wrong moment.
- No services were found on file systems that do not report the type of
  directory entries.
- PIDs above 99999 were cut to five digits.
- Long paths to the service directory were silently truncated.
- The log column could show a stray ` -` for a log service that could not
  be read.
- Escape sequences were written to pipes and files.
- Control characters in service names were sent to the terminal.
- A missing argument to `-d` was reported as an unknown option, and
  option errors were printed twice.
