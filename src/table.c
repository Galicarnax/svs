#include "table.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "proc.h"

#define GREEN "\033[0;32m"
#define RED "\033[0;31m"
#define YELLOW "\033[0;33m"
#define GRAY "\033[0;90m"
#define WHITE "\033[0;37m"
#define BLUE "\033[0;34m"
#define CYAN "\033[0;36m"
#define MAGENTA "\033[0;35m"
#define ORANGE "\033[0;38;5;208m"
#define BOLD "\033[1m"
#define ITALIC "\033[3m"
#define NC "\033[0m"

static const char *status_indicator(const struct sv_status *st)
{
    switch (st->state)
    {
    case SV_RUNNING:
        return GREEN "✔" NC;
    case SV_FAILED:
        return RED "✘" NC;
    case SV_STOPPED:
        return ORANGE "■" NC;
    case SV_FINISHING:
        return MAGENTA "▽" NC;
    case SV_PAUSED:
        return st->finish ? MAGENTA "⏸" NC : ORANGE "⏸" NC;
    case SV_STOPPING:
        return st->finish ? MAGENTA "▼" NC : ORANGE "▼" NC;
    case SV_UNSUPERVISED:
        return RED "○" NC;
    case SV_UNKNOWN:
        break;
    }
    return RED "?" NC;
}

// Time delta formatting
static void format_time(unsigned long delta, char *out, size_t out_size)
{
    if (delta < 60)
    {
        snprintf(out, out_size, "%lus", delta);
    }
    else if (delta < 3600)
    {
        snprintf(out, out_size, "%lum", delta / 60);
    }
    else if (delta < 86400)
    {
        snprintf(out, out_size, "%luh", delta / 3600);
    }
    else if (delta < 604800)
    {
        snprintf(out, out_size, "%lud", delta / 86400);
    }
    else if (delta < 2419200)
    {
        snprintf(out, out_size, "%luw", delta / 604800);
    }
    else if (delta < 29030400)
    {
        snprintf(out, out_size, "%luM", delta / 2419200);
    }
    else
    {
        snprintf(out, out_size, "%luy", delta / 29030400);
    }
}

void table_print(const struct svdir *dir)
{
    // Find longest service name
    int max_length = 7; // "SERVICE"
    for (size_t i = 0; i < dir->count; i++)
    {
        int len = strlen(dir->services[i].name);
        if (len > max_length) max_length = len;
    }
    max_length++;

    // Print header
    printf(BOLD "   %-*s A  %-6s %-10s %-6s LOG" NC "\n", max_length, "SERVICE", "PID", "USER", "TIME");

    long long now = time(NULL);

    for (size_t i = 0; i < dir->count; i++)
    {
        const struct service *sv = &dir->services[i];
        const struct sv_status *S = &sv->status;

        if (S->state == SV_UNKNOWN || S->state == SV_UNSUPERVISED)
        {
            printf(RED " %s" NC ITALIC " %-*s " GRAY "-  %-6s %-10s %-6s %-3s\n" NC,
                   S->state == SV_UNKNOWN ? "?" : "○", max_length, sv->name, "---", "---", "--", "-");
            continue;
        }

        unsigned long delta = (now < S->since) ? 0 : (unsigned long)(now - S->since);

        const char *state_fmt = status_indicator(S);

        const char *autostart = S->normally_up ? YELLOW "+" NC : GRAY "-" NC;

        char pid_str[6] = "---";
        char user[16] = "---";
        if (S->pid && S->state != SV_FAILED && S->state != SV_STOPPED)
        {
            snprintf(pid_str, sizeof(pid_str), "%d", (int)S->pid);
            if (proc_user(S->pid, user, sizeof(user)) != 0)
            {
                strcpy(user, "***");
            }
            if (strlen(user) > 9 && strlen(user) != 10)
            {
                user[9] = '~';
                user[10] = '\0';
            }
        }

        // colorize time for recent status changes
        char time_str[24];
        format_time(delta, time_str, sizeof(time_str));
        const char *time_fmt;
        if (delta < 60)
            time_fmt = YELLOW;
        else if (delta < 300)
            time_fmt = CYAN;
        else if (delta < 3600)
            time_fmt = WHITE;
        else
            time_fmt = GRAY;

        // status of the log service
        char log_fmt[22];
        if (sv->has_log)
        {
            strncpy(log_fmt, status_indicator(&sv->log), sizeof(log_fmt));
            log_fmt[sizeof(log_fmt) - 1] = '\0';

            // if log service normally down, append ` -`
            if (sv->log.state != SV_UNKNOWN && !sv->log.normally_up) strcat(log_fmt, " -");
        }
        else
        {
            strcpy(log_fmt, GRAY "-" NC);
        }

        printf(" %s %-*s %s " MAGENTA " %-6s " BLUE "%-10s " NC "%s%-6s %-3s\n", state_fmt, max_length, sv->name,
               autostart, pid_str, user, time_fmt, time_str, log_fmt);
    }
}
