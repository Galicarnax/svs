#include "check.h"

struct tally
{
    int failed;
    int unknown;
};

static void judge(const struct sv_status *st, struct tally *t)
{
    switch (st->state)
    {
    case SV_FAILED:
        t->failed++;
        break;
    case SV_UNSUPERVISED:
    case SV_UNKNOWN:
        t->unknown++;
        break;
    default:
        break;
    }
}

// Whether there is anything to learn from the log service: if the service
// itself has no supervisor or cannot be read, its log service is in the
// same position.
static int log_counts(const struct service *sv)
{
    return sv->has_log && sv->status.state != SV_UNSUPERVISED && sv->status.state != SV_UNKNOWN;
}

int check_run(const struct svdir *dir)
{
    if (dir->count == 0) return CHECK_EMPTY;

    struct tally t = {0, 0};
    for (size_t i = 0; i < dir->count; i++)
    {
        const struct service *sv = &dir->services[i];
        judge(&sv->status, &t);
        if (log_counts(sv)) judge(&sv->log, &t);
    }

    if (t.failed) return CHECK_FAILED;
    if (t.unknown) return CHECK_UNKNOWN;
    return CHECK_OK;
}
