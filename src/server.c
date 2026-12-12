#include "vault.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_EVENTS 64
#define READ_BUF   4096

static volatile sig_atomic_t g_stop = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static void send_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = send(fd, buf + off, len - off, MSG_NOSIGNAL);
        if (w < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            break;
        }
        if (w == 0) break;
        off += (size_t)w;
    }
}

static int make_listener(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd); return -1;
    }
    if (listen(fd, 128) < 0) { close(fd); return -1; }
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    return fd;
}

static void handle_client(vault_t *v, int cfd) {
    char buf[READ_BUF];
    size_t total = 0;
    while (total < sizeof(buf) - 1) {
        ssize_t n = recv(cfd, buf + total, sizeof(buf) - 1 - total, 0);
        if (n > 0) {
            total += (size_t)n;
            if (memchr(buf, '\n', total) != NULL) break;
            continue;
        }
        if (n == 0) break;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        close(cfd);
        return;
    }
    if (total == 0) {
        close(cfd);
        return;
    }
    buf[total] = '\0';

    command_t *cmd = cmd_parse(buf, total);
    if (!cmd) {
        const char *err = "ERR out_of_memory\n";
        send_all(cfd, err, strlen(err));
        close(cfd);
        return;
    }
    char resp[READ_BUF];
    int resp_len = 0;

    switch (cmd->type) {
        case CMD_GET: {
            char val[READ_BUF];
            size_t len = sizeof(val) - 1;
            if (vault_get(v, cmd->key, val, &len) == 0) {
                val[len] = '\0';
                int w = snprintf(resp, sizeof(resp), "OK %zu\n%s\n", len, val);
                if (w < 0) {
                    resp_len = 0;
                } else if ((size_t)w >= sizeof(resp)) {
                    resp_len = (int)(sizeof(resp) - 1);
                } else {
                    resp_len = w;
                }
            } else {
                resp_len = snprintf(resp, sizeof(resp), "ERR not_found\n");
            }
            break;
        }
        case CMD_SET: {
            if (vault_set(v, cmd->key, cmd->value, cmd->value_len) == 0) {
                resp_len = snprintf(resp, sizeof(resp), "OK\n");
            } else {
                resp_len = snprintf(resp, sizeof(resp), "ERR store_failed\n");
            }
            break;
        }
        case CMD_DEL: {
            if (vault_del(v, cmd->key) == 0) {
                resp_len = snprintf(resp, sizeof(resp), "OK\n");
            } else {
                resp_len = snprintf(resp, sizeof(resp), "ERR not_found\n");
            }
            break;
        }
        case CMD_EXISTS: {
            bool ex = vault_exists(v, cmd->key);
            resp_len = snprintf(resp, sizeof(resp), "OK %s\n", ex ? "1" : "0");
            break;
        }
        case CMD_KEYS: {
            char *keys[1024];
            int nk = vault_keys(v, keys, 1024);
            int w = snprintf(resp, sizeof(resp), "OK %d\n", nk);
            resp_len = (w < 0) ? 0 : ((size_t)w >= sizeof(resp) ? (int)(sizeof(resp) - 1) : w);
            for (int i = 0; i < nk; i++) {
                if ((size_t)resp_len < sizeof(resp) - 1) {
                    size_t rem = sizeof(resp) - (size_t)resp_len;
                    int kw = snprintf(resp + resp_len, rem, "%s\n", keys[i]);
                    if (kw > 0) {
                        if ((size_t)kw >= rem) {
                            resp_len = (int)(sizeof(resp) - 1);
                        } else {
                            resp_len += kw;
                        }
                    }
                }
                free(keys[i]);
            }
            break;
        }
        case CMD_QUIT:
            resp_len = snprintf(resp, sizeof(resp), "OK bye\n");
            if (resp_len > 0) send_all(cfd, resp, (size_t)resp_len);
            close(cfd);
            cmd_free(cmd);
            return;
        default:
            resp_len = snprintf(resp, sizeof(resp), "ERR unknown_command\n");
            break;
    }

    if (resp_len > 0) send_all(cfd, resp, (size_t)resp_len);
    close(cfd);
    cmd_free(cmd);
}

int server_run(vault_t *v, int port) {
    int lfd = make_listener(port);
    if (lfd < 0) return -1;

    int epfd = epoll_create1(0);
    if (epfd < 0) {
        close(lfd);
        return -1;
    }

    g_stop = 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    struct epoll_event ev = {.events = EPOLLIN, .data.fd = lfd};
    epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev);

    printf("[vault] listening on port %d\n", port);

    struct epoll_event events[MAX_EVENTS];
    while (!g_stop) {
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (nfds < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == lfd) {
                struct sockaddr_in c;
                socklen_t cl = sizeof(c);
                int cfd = accept(lfd, (struct sockaddr *)&c, &cl);
                if (cfd >= 0) {
                    int fl = fcntl(cfd, F_GETFL, 0);
                    fcntl(cfd, F_SETFL, fl | O_NONBLOCK);
                    ev.events = EPOLLIN;
                    ev.data.fd = cfd;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &ev);
                }
            } else {
                int cfd = events[i].data.fd;
                epoll_ctl(epfd, EPOLL_CTL_DEL, cfd, NULL);
                handle_client(v, cfd);
            }
        }
    }
    close(epfd);
    close(lfd);
    return 0;
}
