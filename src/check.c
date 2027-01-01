#include "check.h"

struct tally
{
    int failed;
    int unknown;
};

// One line of the list. Control characters in the name are replaced, so
// that a name cannot break the one-line-per-service format.
static void report(FILE *list, const char *what, const char *name, int is_log)
{
    if (!list) return;
    fprintf(list, "%s ", what);
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
    {
        fputc(*p < 0x20 || *p == 0x7f ? '?' : *p, list);
    }
    fputs(is_log ? "/log\n" : "\n", list);
}

static void judge(const struct sv_status *st, const char *name, int is_log, struct tally *t, FILE *list)
{
    switch (st->state)
    {
    case SV_FAILED:
        t->failed++;
        report(list, "fail", name, is_log);
        break;
    case SV_UNSUPERVISED:
        t->unknown++;
        report(list, "unsupervised", name, is_log);
        break;
    case SV_UNKNOWN:
        t->unknown++;
        report(list, "unknown", name, is_log);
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

int check_run(const struct svdir *dir, FILE *list)
{
    if (dir->count == 0) return CHECK_EMPTY;

    struct tally t = {0, 0};
    for (size_t i = 0; i < dir->count; i++)
    {
        const struct service *sv = &dir->services[i];
        judge(&sv->status, sv->name, 0, &t, list);
        if (log_counts(sv)) judge(&sv->log, sv->name, 1, &t, list);
    }

    if (t.failed) return CHECK_FAILED;
    if (t.unknown) return CHECK_UNKNOWN;
    return CHECK_OK;
}
