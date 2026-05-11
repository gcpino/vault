#include "vault.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int client_exec(int port, const char *cmd_line, char *resp, size_t resp_size) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    send(fd, cmd_line, strlen(cmd_line), 0);
    send(fd, "\n", 1, 0);

    ssize_t n = recv(fd, resp, resp_size - 1, 0);
    close(fd);
    if (n > 0) resp[n] = '\0';
    return (int)n;
}
