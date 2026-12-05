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
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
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


static void msg(int fd, const char *s)
{
    (void)write_all(fd, s, strlen(s));
}


static int wait_sem(sem_t *s)
{
    while (sem_wait(s) == -1) {
        if (errno != EINTR) return -1;
    }
    return 0;
}


static int make_shm(const char *name)
{
    int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)sizeof(Slot)) < 0) {
        close(fd);
        shm_unlink(name);
        return -1;
    }
    return fd;
}


static int make_sem(const char *name)
{
    sem_t *s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
    if (s == SEM_FAILED) return -1;
    sem_close(s);
    return 0;
}


static void cleanup_names(char **shm_names, char **sem_names, int ns, int ne)
{
    for (int i = 0; i < ns; i++) shm_unlink(shm_names[i]);
    for (int i = 0; i < ne; i++) sem_unlink(sem_names[i]);
}


static int make_name(char *dst, size_t cap, const char *prefix, pid_t pid)
{
    char digits[32];
    size_t n = 0;
    unsigned long value = (unsigned long)pid;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0 && n < sizeof digits);

    size_t p = strlen(prefix);
    if (p + n + 2 > cap) return -1;
    memcpy(dst, prefix, p);
    dst[p++] = '_';
    while (n > 0) dst[p++] = digits[--n];
    dst[p] = '\0';
    return 0;
}

int main(void)
{
    char shm1[64], shm2[64], shm3[64];
    char s1d[64], s1a[64], s2d[64], s2a[64], s3d[64], s3a[64];
    pid_t pid = getpid();
    if (make_name(shm1, sizeof shm1, "/lab3_in", pid) < 0 ||
        make_name(shm2, sizeof shm2, "/lab3_mid", pid) < 0 ||
        make_name(shm3, sizeof shm3, "/lab3_out", pid) < 0 ||
        make_name(s1d, sizeof s1d, "/lab3_s1d", pid) < 0 ||
        make_name(s1a, sizeof s1a, "/lab3_s1a", pid) < 0 ||
        make_name(s2d, sizeof s2d, "/lab3_s2d", pid) < 0 ||
        make_name(s2a, sizeof s2a, "/lab3_s2a", pid) < 0 ||
        make_name(s3d, sizeof s3d, "/lab3_s3d", pid) < 0 ||
        make_name(s3a, sizeof s3a, "/lab3_s3a", pid) < 0) {
        msg(STDERR_FILENO, "parent: shared-memory/semaphore name is too long\n");
        return 1;
    }

    char *shms[] = { shm1, shm2, shm3 };
    char *sems[] = { s1d, s1a, s2d, s2a, s3d, s3a };
    int fds[3] = { make_shm(shm1), make_shm(shm2), make_shm(shm3) };
    if (fds[0] < 0 || fds[1] < 0 || fds[2] < 0) {
        msg(STDERR_FILENO, "parent: shared memory creation/resize failed\n");
        for (int i = 0; i < 3; i++) if (fds[i] >= 0) close(fds[i]);
        cleanup_names(shms, sems, 3, 6);
        return 1;
    }

    Slot *slots[3];
    for (int i = 0; i < 3; i++) {
        slots[i] = mmap(NULL, sizeof(Slot), PROT_READ | PROT_WRITE, MAP_SHARED, fds[i], 0);
        close(fds[i]);
        if (slots[i] == MAP_FAILED) {
            msg(STDERR_FILENO, "parent: mmap failed\n");
            for (int j = 0; j < i; j++) munmap(slots[j], sizeof(Slot));
            cleanup_names(shms, sems, 3, 6);
            return 1;
        }
    }

    int semok = 1;
    for (int i = 0; i < 6; i++) {
        if (make_sem(sems[i]) < 0) {
            msg(STDERR_FILENO, "parent: semaphore creation failed\n");
            semok = 0;
            break;
        }
    }
    if (!semok) {
        for (int i = 0; i < 3; i++) munmap(slots[i], sizeof(Slot));
        cleanup_names(shms, sems, 3, 6);
        return 1;
    }

    pid_t c1 = fork();
    if (c1 == 0) {
        execl("./child1", "child1", shm1, shm2, s1d, s1a, s2d, s2a, (char *)NULL);
        msg(STDERR_FILENO, "parent: exec child1 failed\n");
        _exit(127);
    }
    if (c1 < 0) {
        msg(STDERR_FILENO, "parent: fork child1 failed\n");
        goto fail;
    }

    pid_t c2 = fork();
    if (c2 == 0) {
        execl("./child2", "child2", shm2, shm3, s2d, s2a, s3d, s3a, (char *)NULL);
        msg(STDERR_FILENO, "parent: exec child2 failed\n");
        _exit(127);
    }
    if (c2 < 0) {
        msg(STDERR_FILENO, "parent: fork child2 failed\n");
        (void)kill(c1, SIGTERM);
        (void)waitpid(c1, NULL, 0);
        goto fail;
    }

    sem_t *a1d = sem_open(s1d, 0), *a1a = sem_open(s1a, 0);
    sem_t *a2d = sem_open(s2d, 0), *a2a = sem_open(s2a, 0);
    sem_t *a3d = sem_open(s3d, 0), *a3a = sem_open(s3a, 0);
    if (a1d == SEM_FAILED || a1a == SEM_FAILED || a2d == SEM_FAILED ||
        a2a == SEM_FAILED || a3d == SEM_FAILED || a3a == SEM_FAILED) {
        msg(STDERR_FILENO, "parent: opening semaphores failed\n");
        goto children_fail;
    }

    msg(STDOUT_FILENO, "Введите текст (Ctrl+D для завершения):\n");
    char buffer[BUF_SIZE];
    int failed = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buffer, sizeof buffer);
        if (n < 0) {
            if (errno == EINTR) continue;
            msg(STDERR_FILENO, "parent: read stdin failed\n");
            failed = 1;
            break;
        }
        slots[0]->len = (size_t)(n > 0 ? n : 0);
        slots[0]->eof = (n == 0);
        if (n > 0) memcpy(slots[0]->data, buffer, (size_t)n);

        if (sem_post(a1d) < 0 || wait_sem(a3d) < 0) {
            msg(STDERR_FILENO, "parent: pipeline synchronization failed\n");
            failed = 1;
            break;
        }
        if (slots[2]->len > 0 && write_all(STDOUT_FILENO, slots[2]->data, slots[2]->len) < 0) {
            msg(STDERR_FILENO, "parent: output write failed\n");
            failed = 1;
        }
        if (sem_post(a3a) < 0 || wait_sem(a1a) < 0) {
            msg(STDERR_FILENO, "parent: acknowledgement synchronization failed\n");
            failed = 1;
            break;
        }
        if (slots[0]->eof) break;
    }

    sem_close(a1d); sem_close(a1a); sem_close(a2d); sem_close(a2a); sem_close(a3d); sem_close(a3a);
    int st1 = 0, st2 = 0;
    while (waitpid(c1, &st1, 0) < 0 && errno == EINTR) {}
    while (waitpid(c2, &st2, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(st1) || WEXITSTATUS(st1) || !WIFEXITED(st2) || WEXITSTATUS(st2)) {
        msg(STDERR_FILENO, "parent: one of the child processes failed\n");
        failed = 1;
    }
    for (int i = 0; i < 3; i++) munmap(slots[i], sizeof(Slot));
    cleanup_names(shms, sems, 3, 6);
    return failed ? 1 : 0;


children_fail:
    if (a1d != SEM_FAILED) sem_close(a1d);
    if (a1a != SEM_FAILED) sem_close(a1a);
    if (a2d != SEM_FAILED) sem_close(a2d);
    if (a2a != SEM_FAILED) sem_close(a2a);
    if (a3d != SEM_FAILED) sem_close(a3d);
    if (a3a != SEM_FAILED) sem_close(a3a);
    (void)kill(c1, SIGTERM); (void)kill(c2, SIGTERM);
    (void)waitpid(c1, NULL, 0); (void)waitpid(c2, NULL, 0);
fail:
    for (int i = 0; i < 3; i++) munmap(slots[i], sizeof(Slot));
    cleanup_names(shms, sems, 3, 6);
    return 1;
}