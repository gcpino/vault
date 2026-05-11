#include "vault.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* FNV-1a hash */
static uint64_t hash_key(const char *key) {
    uint64_t h = 0xcbf29ce484222325;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
        h ^= *p;
        h *= 0x100000001b3;
    }
    return h;
}

static size_t bucket_idx(const char *key) {
    return hash_key(key) % VAULT_HT_SIZE;
}

/* ---------- WAL ---------- */

static int wal_append(const char *path, const char *op,
                      const char *key, const char *value, size_t vlen) {
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return -1;

    char buf[4096];
    int n;
    if (value) {
        n = snprintf(buf, sizeof(buf), "%s %zu %s\n%.*s\n",
                     op, vlen, key, (int)vlen, value);
    } else {
        n = snprintf(buf, sizeof(buf), "%s 0 %s\n\n", op, key);
    }
    ssize_t w = write(fd, buf, n);
    close(fd);
    return (w == n) ? 0 : -1;
}

static int wal_replay(vault_t *v, const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return (errno == ENOENT) ? 0 : -1;

    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        char op[8];
        size_t vlen;
        char key[VAULT_MAX_KEY];
        if (sscanf(line, "%7s %zu %255s", op, &vlen, key) != 3) continue;

        if (strcmp(op, "SET") == 0 && vlen > 0) {
            char *value = malloc(vlen + 1);
            if (!value) continue;
            size_t rd = fread(value, 1, vlen, fp);
            value[rd] = '\0';
            fgetc(fp); /* consume newline */
            vault_set(v, key, value, rd);
            free(value);
        } else if (strcmp(op, "DEL") == 0) {
            vault_del(v, key);
        }
    }
    fclose(fp);
    return 0;
}

/* ---------- core ---------- */

vault_t *vault_open(const char *wal_path) {
    vault_t *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    pthread_rwlock_init(&v->lock, NULL);
    if (wal_path) {
        v->wal_path = strdup(wal_path);
        wal_replay(v, wal_path);
    }
    return v;
}

void vault_close(vault_t *v) {
    if (!v) return;
    for (size_t i = 0; i < VAULT_HT_SIZE; i++) {
        entry_t *e = v->buckets[i];
        while (e) {
            entry_t *n = e->next;
            free(e->key);
            free(e->value);
            free(e);
            e = n;
        }
    }
    free(v->wal_path);
    pthread_rwlock_destroy(&v->lock);
    free(v);
}

int vault_set(vault_t *v, const char *key, const char *value, size_t len) {
    size_t idx = bucket_idx(key);
    pthread_rwlock_wrlock(&v->lock);

    entry_t *e = v->buckets[idx];
    while (e) {
        if (strcmp(e->key, key) == 0) {
            free(e->value);
            e->value = malloc(len + 1);
            if (!e->value) { pthread_rwlock_unlock(&v->lock); return -1; }
            memcpy(e->value, value, len);
            e->value[len] = '\0';
            e->value_len = len;
            if (v->wal_path)
                wal_append(v->wal_path, "SET", key, value, len);
            pthread_rwlock_unlock(&v->lock);
            return 0;
        }
        e = e->next;
    }

    e = malloc(sizeof(*e));
    if (!e) { pthread_rwlock_unlock(&v->lock); return -1; }
    e->key = strdup(key);
    e->value = malloc(len + 1);
    if (!e->value) { free(e->key); free(e); pthread_rwlock_unlock(&v->lock); return -1; }
    memcpy(e->value, value, len);
    e->value[len] = '\0';
    e->value_len = len;
    e->next = v->buckets[idx];
    v->buckets[idx] = e;
    v->count++;
    if (v->wal_path)
        wal_append(v->wal_path, "SET", key, value, len);
    pthread_rwlock_unlock(&v->lock);
    return 0;
}

int vault_get(vault_t *v, const char *key, char *out, size_t *out_len) {
    size_t idx = bucket_idx(key);
    pthread_rwlock_rdlock(&v->lock);

    entry_t *e = v->buckets[idx];
    while (e) {
        if (strcmp(e->key, key) == 0) {
            size_t copy = e->value_len < *out_len ? e->value_len : *out_len;
            memcpy(out, e->value, copy);
            *out_len = copy;
            pthread_rwlock_unlock(&v->lock);
            return 0;
        }
        e = e->next;
    }

    pthread_rwlock_unlock(&v->lock);
    return -1;
}

int vault_del(vault_t *v, const char *key) {
    size_t idx = bucket_idx(key);
    pthread_rwlock_wrlock(&v->lock);

    entry_t *e = v->buckets[idx];
    entry_t *prev = NULL;
    while (e) {
        if (strcmp(e->key, key) == 0) {
            if (prev) prev->next = e->next;
            else v->buckets[idx] = e->next;
            free(e->key);
            free(e->value);
            free(e);
            v->count--;
            if (v->wal_path)
                wal_append(v->wal_path, "DEL", key, NULL, 0);
            pthread_rwlock_unlock(&v->lock);
            return 0;
        }
        prev = e;
        e = e->next;
    }

    pthread_rwlock_unlock(&v->lock);
    return -1;
}

bool vault_exists(vault_t *v, const char *key) {
    size_t idx = bucket_idx(key);
    pthread_rwlock_rdlock(&v->lock);
    entry_t *e = v->buckets[idx];
    while (e) {
        if (strcmp(e->key, key) == 0) {
            pthread_rwlock_unlock(&v->lock);
            return true;
        }
        e = e->next;
    }
    pthread_rwlock_unlock(&v->lock);
    return false;
}

int vault_keys(vault_t *v, char **out, size_t max_keys) {
    pthread_rwlock_rdlock(&v->lock);
    size_t n = 0;
    for (size_t i = 0; i < VAULT_HT_SIZE && n < max_keys; i++) {
        for (entry_t *e = v->buckets[i]; e && n < max_keys; e = e->next) {
            out[n] = strdup(e->key);
            n++;
        }
    }
    pthread_rwlock_unlock(&v->lock);
    return n;
}

/* ---------- snapshot ---------- */

int vault_snapshot(vault_t *v, const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    pthread_rwlock_rdlock(&v->lock);
    for (size_t i = 0; i < VAULT_HT_SIZE; i++) {
        for (entry_t *e = v->buckets[i]; e; e = e->next) {
            fprintf(fp, "SET %zu %s\n%.*s\n",
                    e->value_len, e->key, (int)e->value_len, e->value);
        }
    }
    pthread_rwlock_unlock(&v->lock);
    fclose(fp);
    return 0;
}

int vault_load_snapshot(vault_t *v, const char *path) {
    return wal_replay(v, path);
}
