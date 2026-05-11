#ifndef VAULT_H
#define VAULT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>

#define VAULT_VERSION     "0.1.0"
#define VAULT_DEFAULT_PORT 9000
#define VAULT_MAX_KEY      256
#define VAULT_MAX_VALUE    (64 * 1024)
#define VAULT_HT_SIZE      1024

typedef enum {
    CMD_GET,
    CMD_SET,
    CMD_DEL,
    CMD_EXISTS,
    CMD_KEYS,
    CMD_QUIT,
    CMD_UNKNOWN
} cmd_type_t;

typedef struct entry {
    char *key;
    char *value;
    size_t value_len;
    struct entry *next;
} entry_t;

typedef struct {
    entry_t *buckets[VAULT_HT_SIZE];
    size_t count;
    pthread_rwlock_t lock;
    char *wal_path;
} vault_t;

typedef struct {
    cmd_type_t type;
    char key[VAULT_MAX_KEY];
    char value[VAULT_MAX_VALUE];
    size_t value_len;
} command_t;

/* Core API */
vault_t *vault_open(const char *wal_path);
void vault_close(vault_t *v);
int vault_set(vault_t *v, const char *key, const char *value, size_t len);
int vault_get(vault_t *v, const char *key, char *out, size_t *out_len);
int vault_del(vault_t *v, const char *key);
bool vault_exists(vault_t *v, const char *key);
int vault_keys(vault_t *v, char **out, size_t max_keys);

/* WAL & snapshot */
int vault_snapshot(vault_t *v, const char *path);
int vault_load_snapshot(vault_t *v, const char *path);

/* Protocol */
command_t *cmd_parse(const char *line, size_t len);
void cmd_free(command_t *cmd);

/* Server */
int server_run(vault_t *v, int port);

/* Client */
int client_exec(int port, const char *cmd_line, char *resp, size_t resp_size);

#endif
