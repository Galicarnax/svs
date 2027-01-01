#ifndef SVS_RUNIT_H
#define SVS_RUNIT_H

#include <stddef.h>
#include <sys/types.h>

// What a service is doing, as far as its supervise/ directory tells.
enum sv_state
{
    SV_RUNNING,   // run
    SV_FAILED,    // down, but wants to be up
    SV_STOPPED,   // down, and wants to be down
    SV_FINISHING, // the finish script is running; a restart follows
    SV_PAUSED,    // run or finish, paused
    SV_STOPPING,  // told to go down, not down yet (see derive_state)
    SV_UNSUPERVISED, // no runsv is running for it
    SV_UNKNOWN,   // could not be read; see err
};

struct sv_status
{
    enum sv_state state;
    int finish;       // paused or stopping while in the finish script
    pid_t pid;        // 0 if there is no process
    int boot_known;   // normally_up is valid
    int normally_up;  // no `down` file: started on boot
    long long since;  // Unix time of the last state change
    int err;          // errno, when state is SV_UNKNOWN

    // Set by runit_read when the state was read but supervise/ok could not
    // be opened, so that it is not known whether runsv is alive; cleared by
    // runit_verify.
    int unverified;
    int has_lock;     // lock_dev and lock_ino identify supervise/lock
    dev_t lock_dev;
    ino_t lock_ino;
};

// Read the status of the service whose directory is open at dirfd.
// Always fills in every field of *st.
//
// Whether runsv is alive is tested through supervise/ok, which only the
// owner of the service may open. A user who can read supervise/status but
// not open supervise/ok (supervise/ opened up to a group, say) gets the
// recorded state with `unverified` set. Pass all such statuses to
// runit_verify afterwards.
//
// The `down` file lies in the service directory itself, so boot_known and
// normally_up can be set even when the state is SV_UNKNOWN: typically for
// a user who may not enter supervise/.
void runit_read(int dirfd, struct sv_status *st);

// Settle the statuses that runit_read left unverified; every entry of sts
// must have `unverified` set.
//
// runsv holds a lock on supervise/lock for as long as it lives, and
// /proc/locks lists the locks held on the system by device and inode.
// A status whose lock is listed is good. One whose lock is not listed
// belongs to a dead runsv and becomes SV_UNSUPERVISED, but only if the
// lock of another status on the same device was found: some file systems
// report a device number for a file that differs from the one in
// /proc/locks (btrfs, for one), and there nothing would ever match.
//
// Where that gives no answer, the recorded state stands, except that a
// state naming a process that no longer exists is stale and becomes
// SV_UNSUPERVISED.
void runit_verify(struct sv_status **sts, size_t n);

#endif
