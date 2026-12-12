#include "vault.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void usage(const char *prog) {
    fprintf(stderr, "Usage: %s [-p port] [-s snapshot] [-w wal] [command...]\n", prog);
    fprintf(stderr, "  server:  %s -p 9000\n", prog);
    fprintf(stderr, "  client:  %s -p 9000 SET mykey hello\n", prog);
    exit(1);
}

int main(int argc, char **argv) {
    int port = VAULT_DEFAULT_PORT;
    const char *snap = NULL;
    const char *wal = "vault.wal";
    int opt;

    while ((opt = getopt(argc, argv, "p:s:w:h")) != -1) {
        switch (opt) {
            case 'p': port = atoi(optarg); break;
            case 's': snap = optarg; break;
            case 'w': wal = optarg; break;
            default: usage(argv[0]);
        }
    }

    /* if remaining args exist, run in client mode */
    if (optind < argc) {
        char cmd[4096];
        int n = snprintf(cmd, sizeof(cmd), "%s", argv[optind]);
        if (n < 0 || (size_t)n >= sizeof(cmd)) {
            fprintf(stderr, "Command too long\n");
            return 1;
        }
        for (int i = optind + 1; i < argc; i++) {
            int w = snprintf(cmd + n, sizeof(cmd) - (size_t)n, " %s", argv[i]);
            if (w < 0 || (size_t)w >= sizeof(cmd) - (size_t)n) {
                fprintf(stderr, "Command too long\n");
                return 1;
            }
            n += w;
        }
        char resp[4096];
        int r = client_exec(port, cmd, resp, sizeof(resp));
        if (r > 0) {
            printf("%s", resp);
            return 0;
        }
        fprintf(stderr, "Connection failed\n");
        return 1;
    }

    /* server mode */
    vault_t *v = vault_open(wal);
    if (!v) {
        fprintf(stderr, "Failed to open vault\n");
        return 1;
    }
    if (snap && vault_load_snapshot(v, snap) == 0) {
        printf("Loaded snapshot: %s\n", snap);
    }

    int ret = server_run(v, port);
    vault_snapshot(v, wal);
    vault_close(v);
    return ret;
}
