#define _POSIX_C_SOURCE 200809L
#include <stddef.h>
#define BUF_SIZE 4096

typedef struct {
    size_t len;
    int eof;
    char data[BUF_SIZE];
} Slot;

#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static void msg(const char *s) { (void)write_all(STDERR_FILENO, s, strlen(s)); }

static int wait_sem(sem_t *s)
{
    while (sem_wait(s) == -1) if (errno != EINTR) return -1;
    return 0;
}


int main(int argc, char **argv)
{
    if (argc != 7) {
        msg("child1: invalid arguments\n");
        return 2;
    }
    int f1 = shm_open(argv[1], O_RDWR, 0), f2 = shm_open(argv[2], O_RDWR, 0);
    if (f1 < 0 || f2 < 0) {
        msg("child1: shm_open failed\n");
        if (f1 >= 0) close(f1);
        if (f2 >= 0) close(f2);
        return 1;
    }
    Slot *in = mmap(NULL, sizeof(Slot), PROT_READ | PROT_WRITE, MAP_SHARED, f1, 0);
    Slot *out = mmap(NULL, sizeof(Slot), PROT_READ | PROT_WRITE, MAP_SHARED, f2, 0);
    close(f1); close(f2);
    sem_t *data = sem_open(argv[3], 0), *ack = sem_open(argv[4], 0);
    sem_t *next_data = sem_open(argv[5], 0), *next_ack = sem_open(argv[6], 0);
    if (in == MAP_FAILED || out == MAP_FAILED || data == SEM_FAILED || ack == SEM_FAILED ||
        next_data == SEM_FAILED || next_ack == SEM_FAILED) {
        msg("child1: setup failed\n");
        if (in != MAP_FAILED) munmap(in, sizeof(*in));
        if (out != MAP_FAILED) munmap(out, sizeof(*out));
        if (data != SEM_FAILED) sem_close(data);
        if (ack != SEM_FAILED) sem_close(ack);
        if (next_data != SEM_FAILED) sem_close(next_data);
        if (next_ack != SEM_FAILED) sem_close(next_ack);
        return 1;
    }
    int failed = 0;
    for (;;) {
        if (wait_sem(data) < 0) { msg("child1: sem_wait failed\n"); failed = 1; break; }
        if (in->len > BUF_SIZE) { msg("child1: invalid shared-memory length\n"); failed = 1; break; }
        out->len = in->len;
        out->eof = in->eof;
        for (size_t i = 0; i < in->len; i++) {
            char c = in->data[i];
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
            out->data[i] = c;
        }
        if (sem_post(next_data) == -1 || wait_sem(next_ack) < 0) {
            msg("child1: downstream synchronization failed\n"); failed = 1; break;
        }
        if (sem_post(ack) == -1) { msg("child1: acknowledgement failed\n"); failed = 1; break; }
        if (out->eof) break;
    }
    munmap(in, sizeof(*in)); munmap(out, sizeof(*out));
    sem_close(data); sem_close(ack); sem_close(next_data); sem_close(next_ack);
    return failed;
}

