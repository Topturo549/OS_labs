#include "common.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>

static int socket_fd = -1;

static void *receiver_thread(void *arg)
{
    char line[MAX_LINE];
    (void)arg;

    while (read_line(socket_fd, line, sizeof(line)) > 0) {
        if (write_str(STDOUT_FILENO, line) == -1 ||
            write_str(STDOUT_FILENO, "\n") == -1)
            break;
    }
    (void)write_str(STDOUT_FILENO,
                    "\n[CLIENT] Соединение с сервером закрыто\n");
    return NULL;
}

int main(int argc, char **argv)
{
    const char *ip = argc > 1 ? argv[1] : "127.0.0.1";
    int port = DEFAULT_PORT;

    (void)signal(SIGPIPE, SIG_IGN);

    if (argc > 3 || (argc == 3 && parse_port(argv[2], &port) == -1)) {
        (void)write_str(STDERR_FILENO,
                        "Использование: ./client [IPv4] [port]\n");
        return 1;
    }

    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd == -1) {
        (void)write_str(STDERR_FILENO, "Ошибка socket()\n");
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        (void)write_str(STDERR_FILENO, "Некорректный IPv4-адрес\n");
        (void)close(socket_fd);
        return 1;
    }

    if (connect(socket_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        (void)write_str(STDERR_FILENO, "Ошибка подключения к серверу\n");
        (void)close(socket_fd);
        return 1;
    }

    (void)write_str(STDOUT_FILENO, "Введите логин: ");
    char username[MAX_NAME];
    int rc = read_line(STDIN_FILENO, username, sizeof(username));

    if (rc != 1 || !valid_username(username)) {
        (void)write_str(STDERR_FILENO, "Некорректный логин\n");
        (void)close(socket_fd);
        return 1;
    }

    char login[MAX_LINE];
    if (join_text(login, sizeof(login), "LOGIN ", username, "\n", "") == -1 ||
        write_str(socket_fd, login) == -1) {
        (void)write_str(STDERR_FILENO, "Ошибка отправки логина\n");
        (void)close(socket_fd);
        return 1;
    }

    char response[MAX_LINE];
    rc = read_line(socket_fd, response, sizeof(response));
    if (rc != 1 || strncmp(response, "OK:", 3) != 0) {
        if (rc == 1) {
            (void)write_str(STDOUT_FILENO, response);
            (void)write_str(STDOUT_FILENO, "\n");
        }
        (void)close(socket_fd);
        return 1;
    }

    (void)write_str(STDOUT_FILENO, response);
    (void)write_str(STDOUT_FILENO,
                    "\nКоманды:\n/msg login text\n"
                    "/delay login seconds text\n/quit\n\n");

    pthread_t receiver;
    if (pthread_create(&receiver, NULL, receiver_thread, NULL) != 0) {
        (void)write_str(STDERR_FILENO, "Ошибка создания потока приема\n");
        (void)close(socket_fd);
        return 1;
    }

    char command[MAX_LINE];
    for (;;) {
        rc = read_line(STDIN_FILENO, command, sizeof(command));
        if (rc == 0 || rc == -1) break;
        if (rc == -2) {
            (void)write_str(STDOUT_FILENO, "Команда слишком длинная\n");
            continue;
        }

        if (write_str(socket_fd, command) == -1 ||
            write_str(socket_fd, "\n") == -1)
            break;
        if (strcmp(command, "/quit") == 0) break;
    }

    (void)shutdown(socket_fd, SHUT_RDWR);
    (void)pthread_join(receiver, NULL);
    (void)close(socket_fd);
    socket_fd = -1;
    return 0;
}
