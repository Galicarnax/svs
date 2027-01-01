#ifndef SVS_RUNIT_H
#define SVS_RUNIT_H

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
};

// Read the status of the service whose directory is open at dirfd.
// Always fills in every field of *st.
//
// Whether runsv is alive is tested through supervise/ok, which only the
// owner of the service may open. A user who can read supervise/status but
// not open supervise/ok (supervise/ opened up to a group, say) gets the
// recorded state. It may be left over from a runsv that has died; the one
// case that can still be caught, a recorded process that no longer exists,
// is reported as SV_UNSUPERVISED.
//
// The `down` file lies in the service directory itself, so boot_known and
// normally_up can be set even when the state is SV_UNKNOWN: typically for
// a user who may not enter supervise/.
void runit_read(int dirfd, struct sv_status *st);

#endif
