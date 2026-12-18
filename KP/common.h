#ifndef COMMON_H
#define COMMON_H

#define _POSIX_C_SOURCE 200809L

#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_PORT 8080
#define MAX_LINE 4096
#define MAX_NAME 32

/* Полная запись буфера; учитывает частичные write() и EINTR. */
static inline int write_all(int fd, const void *data, size_t size)
{
    const char *p = data;

    while (size) {
        ssize_t n = write(fd, p, size);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        p += (size_t)n;
        size -= (size_t)n;
    }
    return 0;
}

static inline int write_str(int fd, const char *s)
{
    return write_all(fd, s, strlen(s));
}

/* Возвращает 1: строка, 0: EOF, -1: ошибка, -2: строка слишком длинная.
   При переполнении дочитывает строку до конца, чтобы не портить протокол. */
static inline int read_line(int fd, char *buf, size_t cap)
{
    size_t len = 0;
    int overflow = 0;

    if (cap < 2) return -1;

    for (;;) {
        char c;
        ssize_t n = read(fd, &c, 1);

        if (n == 0) {
            if (len == 0 && !overflow) return 0;
            break;
        }
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (c == '\n') break;
        if (c == '\r') continue;

        if (len + 1 < cap) buf[len++] = c;
        else overflow = 1;
    }

    buf[len] = '\0';
    return overflow ? -2 : 1;
}

static inline int valid_username(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= MAX_NAME) return 0;

    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

static inline int parse_port(const char *s, int *port)
{
    char *end;
    errno = 0;
    long value = strtol(s, &end, 10);

    if (errno || end == s || *end || value < 1 || value > 65535)
        return -1;
    *port = (int)value;
    return 0;
}

/* Безопасная конкатенация нескольких частей в ограниченный буфер. */
static inline int join_text(char *dst, size_t cap,
                            const char *a, const char *b,
                            const char *c, const char *d)
{
    char tmp[MAX_LINE];
    size_t used = 0;
    const char *parts[] = { a, b, c, d };

    if (!cap || cap > sizeof(tmp)) return -1;

    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        size_t n = strlen(parts[i]);
        if (n >= cap - used) return -1;
        memcpy(tmp + used, parts[i], n);
        used += n;
    }

    memcpy(dst, tmp, used);
    dst[used] = '\0';
    return 0;
}

#endif
