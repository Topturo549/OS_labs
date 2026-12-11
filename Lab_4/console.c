#include "console.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void write_line(int fd, const char *text)
{
    const char *parts[2] = {text, "\n"};
    for (int i = 0; i < 2; ++i) {
        const char *p = parts[i];
        size_t rem = strlen(p);
        while (rem > 0) {
            ssize_t n = write(fd, p, rem);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return;
            p += n;
            rem -= (size_t)n;
        }
    }
}

static int read_line(char *line, size_t cap)
{
    size_t len = 0;
    int invalid = 0;
    for (;;) {
        char ch;
        ssize_t n;
        do {
            n = read(STDIN_FILENO, &ch, 1);
        } while (n < 0 && errno == EINTR);

        if (n < 0) return -1;
        if (n == 0 && len == 0 && !invalid) return 0;
        if (n == 0 || ch == '\n') break;
        if (ch == '\0' || len + 1 == cap) invalid = 1;
        else line[len++] = ch;
    }
    line[len] = '\0';
    return invalid ? -2 : 1;
}

static char *skip_spaces(char *s)
{
    while (isspace((unsigned char)*s)) ++s;
    return s;
}

static int parse_num(char **cursor, void *out, int is_float)
{
    char *end;
    errno = 0;
    if (is_float) {
        float val = strtof(*cursor, &end);
        if (end == *cursor || errno == ERANGE || (*end && !isspace((unsigned char)*end))) return 0;
        *(float *)out = val;
    } else {
        long val = strtol(*cursor, &end, 10);
        if (end == *cursor || errno == ERANGE || val < 1 || val > INT_MAX ||
            (*end && !isspace((unsigned char)*end))) return 0;
        *(int *)out = (int)val;
    }
    *cursor = skip_spaces(end);
    return 1;
}

int read_command(int *command, float *a, float *dx, int *k)
{
    char line[256];
    for (;;) {
        int st = read_line(line, sizeof(line));
        if (st <= 0) {
            if (st == -1) { print_error("Input error"); return -1; }
            if (st == -2) { print_error("Invalid input line"); continue; }
            return 0;
        }

        char *cur = skip_spaces(line), *end;
        if (!*cur) continue;

        errno = 0;
        long cmd = strtol(cur, &end, 10);
        if (end == cur || errno == ERANGE || cmd < 0 || cmd > 2 ||
            (*end && !isspace((unsigned char)*end))) {
            print_error("Invalid command");
            continue;
        }

        cur = skip_spaces(end);
        *command = (int)cmd;

        if (*command == 0) {
            if (*cur) { print_error("Command 0 does not take arguments"); continue; }
            return 1;
        }
        if (*command == 1) {
            if (!parse_num(&cur, a, 1) || !parse_num(&cur, dx, 1) || *cur || *dx == 0.0f) {
                print_error("Expected: 1 <a> <non-zero dx>");
                continue;
            }
            return 1;
        }
        if (!parse_num(&cur, k, 0) || *cur) {
            print_error("Expected: 2 <positive k>");
            continue;
        }
        return 1;
    }
}

void print_float(float value)
{
    if (isnan(value)) { write_line(STDOUT_FILENO, "nan"); return; }
    if (isinf(value)) { write_line(STDOUT_FILENO, value > 0 ? "inf" : "-inf"); return; }

    char buf[64], tmp[32];
    int pos = 0, len = 0;
    if (value < 0.0f) { buf[pos++] = '-'; value = -value; }

    double rounded = (double)value + 0.0000005;
    unsigned long long ip = (unsigned long long)rounded;
    unsigned long long fp = (unsigned long long)((rounded - (double)ip) * 1000000.0);

    do { tmp[len++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
    while (len) buf[pos++] = tmp[--len];

    if (fp) {
        buf[pos++] = '.';
        for (int i = 5; i >= 0; --i) { tmp[i] = (char)('0' + fp % 10); fp /= 10; }
        int last = 5;
        while (last > 0 && tmp[last] == '0') --last;
        for (int i = 0; i <= last; ++i) buf[pos++] = tmp[i];
    }
    buf[pos] = '\0';
    write_line(STDOUT_FILENO, buf);
}

void print_message(const char *message) { write_line(STDOUT_FILENO, message); }
void print_error(const char *message) { write_line(STDERR_FILENO, message); }
