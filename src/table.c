#include "table.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "proc.h"

enum color
{
    C_NONE,
    C_BOLD,
    C_ITALIC,
    C_GREEN,
    C_RED,
    C_YELLOW,
    C_GRAY,
    C_WHITE,
    C_BLUE,
    C_CYAN,
    C_MAGENTA,
    C_ORANGE,
};

static const char *const sgr[] = {
    [C_NONE] = "",
    [C_BOLD] = "\033[1m",
    [C_ITALIC] = "\033[3m",
    [C_GREEN] = "\033[0;32m",
    [C_RED] = "\033[0;31m",
    [C_YELLOW] = "\033[0;33m",
    [C_GRAY] = "\033[0;90m",
    [C_WHITE] = "\033[0;37m",
    [C_BLUE] = "\033[0;34m",
    [C_CYAN] = "\033[0;36m",
    [C_MAGENTA] = "\033[0;35m",
    [C_ORANGE] = "\033[0;38;5;208m",
};

#define SGR_RESET "\033[0m"

#define USER_WIDTH 10
#define TIME_WIDTH 6

struct indicator
{
    const char *glyph; // one column wide
    enum color color;
};

static struct indicator indicator(const struct sv_status *st)
{
    switch (st->state)
    {
    case SV_RUNNING:
        return (struct indicator){"✔", C_GREEN};
    case SV_FAILED:
        return (struct indicator){"✘", C_RED};
    case SV_STOPPED:
        return (struct indicator){"■", C_ORANGE};
    case SV_FINISHING:
        return (struct indicator){"▽", C_MAGENTA};
    case SV_PAUSED:
        return (struct indicator){"⏸", st->finish ? C_MAGENTA : C_ORANGE};
    case SV_STOPPING:
        return (struct indicator){"▼", st->finish ? C_MAGENTA : C_ORANGE};
    case SV_UNSUPERVISED:
        return (struct indicator){"○", C_RED};
    case SV_UNKNOWN:
        break;
    }
    return (struct indicator){"?", C_RED};
}

// Print text in the given colour, then pad with spaces up to width columns.
// text_width is the number of columns text takes on screen.
static void cell(enum color color, const char *text, int text_width, int width)
{
    if (color != C_NONE) fputs(sgr[color], stdout);
    fputs(text, stdout);
    if (color != C_NONE) fputs(SGR_RESET, stdout);
    for (int i = text_width; i < width; i++) putchar(' ');
}

// For text that is plain ASCII.
static void ascii_cell(enum color color, const char *text, int width)
{
    cell(color, text, (int)strlen(text), width);
}

// Service names come from the file system and may hold anything. Control
// characters are replaced so that a name cannot send escape sequences to
// the terminal.
static int is_control(unsigned char c)
{
    return c < 0x20 || c == 0x7f;
}

// Columns a name takes on screen, taking it to be UTF-8: every byte that
// is not a continuation byte starts a character.
static int name_width(const char *name)
{
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
    {
        if ((*p & 0xC0) != 0x80) width++;
    }
    return width;
}

static void name_cell(enum color color, const char *name, int width)
{
    if (color != C_NONE) fputs(sgr[color], stdout);
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
    {
        putchar(is_control(*p) ? '?' : *p);
    }
    if (color != C_NONE) fputs(SGR_RESET, stdout);
    for (int i = name_width(name); i < width; i++) putchar(' ');
}

// A status is "live" if it describes what runsv is doing right now.
static int is_live(const struct sv_status *st)
{
    return st->state != SV_UNKNOWN && st->state != SV_UNSUPERVISED;
}

static int has_process(const struct sv_status *st)
{
    return is_live(st) && st->state != SV_FAILED && st->state != SV_STOPPED && st->pid > 0;
}

static int digits(long n)
{
    int d = 1;
    while (n >= 10)
    {
        n /= 10;
        d++;
    }
    return d;
}

#define MINUTE 60LL
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)
#define WEEK (7 * DAY)
#define MONTH (30 * DAY)
#define YEAR (365 * DAY)

static void format_elapsed(long long seconds, char *out, size_t out_size)
{
    static const struct
    {
        long long below;
        long long unit;
        char suffix;
    } steps[] = {
        {MINUTE, 1, 's'}, {HOUR, MINUTE, 'm'}, {DAY, HOUR, 'h'},
        {WEEK, DAY, 'd'}, {MONTH, WEEK, 'w'},  {YEAR, MONTH, 'M'},
    };

    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
    {
        if (seconds < steps[i].below)
        {
            snprintf(out, out_size, "%lld%c", seconds / steps[i].unit, steps[i].suffix);
            return;
        }
    }
    snprintf(out, out_size, "%lldy", seconds / YEAR);
}

// Recent state changes stand out.
static enum color elapsed_color(long long seconds)
{
    if (seconds < MINUTE) return C_YELLOW;
    if (seconds < 5 * MINUTE) return C_CYAN;
    if (seconds < HOUR) return C_WHITE;
    return C_GRAY;
}

// Long user names are cut to fit the column, with `~` as the last character.
static void user_cell(pid_t pid)
{
    char user[64];
    if (proc_user(pid, user, sizeof(user)) != 0)
    {
        ascii_cell(C_BLUE, "?", USER_WIDTH);
        return;
    }
    if (strlen(user) > USER_WIDTH)
    {
        user[USER_WIDTH - 1] = '~';
        user[USER_WIDTH] = '\0';
    }
    ascii_cell(C_BLUE, user, USER_WIDTH);
}

static void log_cell(const struct service *sv)
{
    if (!sv->has_log)
    {
        ascii_cell(C_GRAY, "-", 0);
        return;
    }
    struct indicator ind = indicator(&sv->log);
    cell(ind.color, ind.glyph, 1, 0);
    // A log service that is not started on boot.
    if (sv->log.state != SV_UNKNOWN && !sv->log.normally_up) fputs(" -", stdout);
}

static void row(const struct service *sv, int name_w, int pid_w, long long now)
{
    const struct sv_status *st = &sv->status;
    int live = is_live(st);
    struct indicator ind = indicator(st);

    putchar(' ');
    cell(ind.color, ind.glyph, 1, 2);
    name_cell(live ? C_NONE : C_ITALIC, sv->name, name_w + 2);

    // Started on boot?
    if (st->state == SV_UNKNOWN)
        ascii_cell(C_GRAY, "-", 3);
    else
        ascii_cell(st->normally_up ? C_YELLOW : C_GRAY, st->normally_up ? "+" : "-", 3);

    if (has_process(st))
    {
        char pid[24];
        snprintf(pid, sizeof(pid), "%ld", (long)st->pid);
        ascii_cell(C_MAGENTA, pid, pid_w + 2);
        user_cell(st->pid);
    }
    else
    {
        ascii_cell(live ? C_MAGENTA : C_GRAY, "---", pid_w + 2);
        ascii_cell(live ? C_BLUE : C_GRAY, "---", USER_WIDTH);
    }
    putchar(' ');

    if (live)
    {
        long long elapsed = now > st->since ? now - st->since : 0;
        char text[24];
        format_elapsed(elapsed, text, sizeof(text));
        ascii_cell(elapsed_color(elapsed), text, TIME_WIDTH);
    }
    else
    {
        ascii_cell(C_GRAY, "--", TIME_WIDTH);
    }
    putchar(' ');

    log_cell(sv);
    putchar('\n');
}

void table_print(const struct svdir *dir)
{
    int name_w = (int)strlen("SERVICE");
    int pid_w = 5;
    for (size_t i = 0; i < dir->count; i++)
    {
        const struct service *sv = &dir->services[i];
        int w = name_width(sv->name);
        if (w > name_w) name_w = w;
        if (has_process(&sv->status))
        {
            int d = digits((long)sv->status.pid);
            if (d > pid_w) pid_w = d;
        }
    }

    fputs(sgr[C_BOLD], stdout);
    printf("   %-*s%-3s%-*s%-*s %-*s LOG", name_w + 2, "SERVICE", "A", pid_w + 2, "PID", USER_WIDTH, "USER",
           TIME_WIDTH, "TIME");
    fputs(SGR_RESET, stdout);
    putchar('\n');

    long long now = time(NULL);
    for (size_t i = 0; i < dir->count; i++) row(&dir->services[i], name_w, pid_w, now);
}
