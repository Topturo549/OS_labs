#include "common.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <stdint.h>
#include <string.h>

#define MAX_CLIENTS 100
#define MAX_TEXT 3500
#define MAX_DELAY_SECONDS 31536000L

typedef struct Client {
    int fd;
    char name[MAX_NAME];
    pthread_mutex_t send_mutex;
    struct Client *next;
} Client;

typedef struct Message {
    char sender[MAX_NAME], recipient[MAX_NAME], text[MAX_TEXT];
    time_t due;
    int notified;
    struct Message *next;
} Message;

static Client *clients;
static Message *queue;
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t queue_mutex = PTHREAD_MUTEX_INITIALIZER;

static void log_text(const char *s)
{
    (void)write_str(STDOUT_FILENO, s);
}

static int send_client(Client *c, const char *s)
{
    int rc;
    pthread_mutex_lock(&c->send_mutex);
    rc = write_str(c->fd, s);
    pthread_mutex_unlock(&c->send_mutex);
    return rc;
}

/* Поиск вызывается только под clients_mutex. */
static Client *find_client(const char *name)
{
    for (Client *c = clients; c; c = c->next)
        if (strcmp(c->name, name) == 0) return c;
    return NULL;
}

static int send_user(const char *name, const char *text)
{
    int rc = -1;
    pthread_mutex_lock(&clients_mutex);
    Client *c = find_client(name);
    if (c) rc = send_client(c, text);
    pthread_mutex_unlock(&clients_mutex);
    return rc;
}

static int register_client(Client *c, const char *name)
{
    int rc = -1;
    pthread_mutex_lock(&clients_mutex);
    if (!find_client(name)) {
        memcpy(c->name, name, strlen(name) + 1);
        c->next = clients;
        clients = c;
        rc = 0;
    }
    pthread_mutex_unlock(&clients_mutex);
    return rc;
}

static void remove_client(Client *c)
{
    pthread_mutex_lock(&clients_mutex);
    Client **p = &clients;
    while (*p && *p != c) p = &(*p)->next;
    if (*p) *p = c->next;
    pthread_mutex_unlock(&clients_mutex);
}

static int enqueue_message(const char *sender, const char *recipient,
                           long seconds, const char *text)
{
    Message *m = calloc(1, sizeof(*m));
    if (!m) return -1;

    memcpy(m->sender, sender, strlen(sender) + 1);
    memcpy(m->recipient, recipient, strlen(recipient) + 1);
    memcpy(m->text, text, strlen(text) + 1);

    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME, &now) == -1) {
        free(m);
        return -1;
    }

    /* Ограничение задержки одним годом исключает практический overflow. */
    m->due = now.tv_sec + (time_t)seconds;

    pthread_mutex_lock(&queue_mutex);
    m->next = queue;
    queue = m;
    pthread_mutex_unlock(&queue_mutex);
    return 0;
}

/* Недоставленные сообщения остаются в очереди до входа адресата. */
static void deliver_due(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME, &now) == -1) return;

    pthread_mutex_lock(&queue_mutex);
    Message **p = &queue;

    while (*p) {
        Message *m = *p;
        if (m->due > now.tv_sec) {
            p = &m->next;
            continue;
        }

        char out[MAX_LINE];
        if (join_text(out, sizeof(out), "[DELAYED] От ",
                      m->sender, ": ", m->text) == -1 ||
            join_text(out, sizeof(out), out, "\n", "", "") == -1) {
            p = &m->next;
            continue;
        }

        if (send_user(m->recipient, out) == 0) {
            *p = m->next;
            free(m);
        } else {
            if (!m->notified) {
                char logbuf[MAX_LINE];
                if (join_text(logbuf, sizeof(logbuf),
                              "[SERVER] Адресат ", m->recipient,
                              " недоступен. Сообщение сохранено.\n", "") == 0)
                    log_text(logbuf);
                m->notified = 1;
            }
            p = &m->next;
        }
    }
    pthread_mutex_unlock(&queue_mutex);
}

static void *scheduler_thread(void *arg)
{
    (void)arg;
    for (;;) {
        deliver_due();
        struct timespec pause = { .tv_sec = 1, .tv_nsec = 0 };
        while (nanosleep(&pause, &pause) == -1 && errno == EINTR) {}
    }
    return NULL;
}

static void handle_msg(Client *c, char *args)
{
    char *sep = strchr(args, ' ');
    if (!sep) {
        (void)send_client(c, "ERROR: /msg login text\n");
        return;
    }
    *sep++ = '\0';

    if (!valid_username(args) || !*sep) {
        (void)send_client(c, "ERROR: Некорректные данные\n");
        return;
    }

    char out[MAX_LINE];
    if (join_text(out, sizeof(out), "[MSG] От ", c->name,
                  ": ", sep) == -1 ||
        join_text(out, sizeof(out), out, "\n", "", "") == -1) {
        (void)send_client(c, "ERROR: Слишком длинное сообщение\n");
        return;
    }

    (void)send_client(c, send_user(args, out) == 0
                         ? "OK: Сообщение отправлено\n"
                         : "ERROR: Пользователь не в сети\n");
}

static void handle_delay(Client *c, char *args)
{
    char *p1 = strchr(args, ' ');
    if (!p1) goto usage;
    *p1++ = '\0';

    char *p2 = strchr(p1, ' ');
    if (!p2) goto usage;
    *p2++ = '\0';

    if (!valid_username(args) || !*p2) goto invalid;

    char *end;
    errno = 0;
    long seconds = strtol(p1, &end, 10);
    if (errno || end == p1 || *end ||
        seconds < 1 || seconds > MAX_DELAY_SECONDS)
        goto invalid;

    if (enqueue_message(c->name, args, seconds, p2) == -1) {
        (void)send_client(c, "ERROR: Не удалось сохранить сообщение\n");
        return;
    }
    (void)send_client(c, "OK: Отложенное сообщение добавлено в очередь\n");
    return;

usage:
    (void)send_client(c, "ERROR: /delay login seconds text\n");
    return;
invalid:
    (void)send_client(c, "ERROR: Некорректные данные\n");
}

static void *client_thread(void *arg)
{
    Client *c = arg;
    char line[MAX_LINE];
    int rc = read_line(c->fd, line, sizeof(line));

    if (rc != 1 || strncmp(line, "LOGIN ", 6) != 0) goto cleanup;

    char *name = line + 6;
    if (!valid_username(name)) {
        (void)send_client(c, "ERROR: Некорректный логин\n");
        goto cleanup;
    }
    if (register_client(c, name) == -1) {
        (void)send_client(c, "ERROR: Логин уже занят\n");
        goto cleanup;
    }
    if (send_client(c, "OK: Вы успешно подключены\n") == -1)
        goto cleanup;

    {
        char logbuf[MAX_LINE];
        if (join_text(logbuf, sizeof(logbuf), "[SERVER] Пользователь ",
                      c->name, " подключился\n", "") == 0)
            log_text(logbuf);
    }

    deliver_due();

    while ((rc = read_line(c->fd, line, sizeof(line))) != 0) {
        if (rc == -1) break;
        if (rc == -2) {
            (void)send_client(c, "ERROR: Слишком длинная команда\n");
        } else if (strncmp(line, "/msg ", 5) == 0) {
            handle_msg(c, line + 5);
        } else if (strncmp(line, "/delay ", 7) == 0) {
            handle_delay(c, line + 7);
        } else if (strcmp(line, "/quit") == 0) {
            break;
        } else {
            (void)send_client(c, "ERROR: Неизвестная команда\n");
        }
    }

cleanup:
    remove_client(c);
    if (c->name[0]) {
        char logbuf[MAX_LINE];
        if (join_text(logbuf, sizeof(logbuf), "[SERVER] Пользователь ",
                      c->name, " отключился\n", "") == 0)
            log_text(logbuf);
    }
    (void)close(c->fd);
    (void)pthread_mutex_destroy(&c->send_mutex);
    free(c);
    return NULL;
}

int main(int argc, char **argv)
{
    int port = DEFAULT_PORT;
    (void)signal(SIGPIPE, SIG_IGN);

    if (argc > 2 || (argc == 2 && parse_port(argv[1], &port) == -1)) {
        log_text("Использование: ./server [port]\n");
        return 1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        log_text("Ошибка socket()\n");
        return 1;
    }

    int yes = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1) {
        log_text("Ошибка setsockopt()\n");
        (void)close(fd);
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1 ||
        listen(fd, MAX_CLIENTS) == -1) {
        log_text("Ошибка bind()/listen()\n");
        (void)close(fd);
        return 1;
    }

    pthread_t scheduler;
    if (pthread_create(&scheduler, NULL, scheduler_thread, NULL) != 0) {
        log_text("Ошибка создания планировщика\n");
        (void)close(fd);
        return 1;
    }
    (void)pthread_detach(scheduler);

    log_text("[SERVER] Сервер запущен\n");

    for (;;) {
        struct sockaddr_in peer;
        socklen_t len = sizeof(peer);
        int client_fd = accept(fd, (struct sockaddr *)&peer, &len);

        if (client_fd == -1) {
            if (errno == EINTR) continue;
            log_text("[SERVER] Ошибка accept()\n");
            continue;
        }

        Client *c = calloc(1, sizeof(*c));
        if (!c) {
            (void)close(client_fd);
            continue;
        }
        c->fd = client_fd;

        if (pthread_mutex_init(&c->send_mutex, NULL) != 0) {
            (void)close(client_fd);
            free(c);
            continue;
        }

        pthread_t thread;
        if (pthread_create(&thread, NULL, client_thread, c) != 0) {
            (void)close(client_fd);
            (void)pthread_mutex_destroy(&c->send_mutex);
            free(c);
            continue;
        }
        (void)pthread_detach(thread);
    }
}
