#include "vault.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    if (!*s) return s;
    char *e = s + strlen(s) - 1;
    while (e > s && isspace((unsigned char)*e)) e--;
    e[1] = '\0';
    return s;
}

command_t *cmd_parse(const char *line, size_t len) {
    command_t *cmd = calloc(1, sizeof(*cmd));
    if (!cmd) return NULL;

    char *buf = malloc(len + 1);
    if (!buf) {
        free(cmd);
        return NULL;
    }
    memcpy(buf, line, len);
    buf[len] = '\0';

    char *p = trim(buf);
    if (!*p) { free(buf); cmd->type = CMD_UNKNOWN; return cmd; }

    /* tokenize */
    char *tokens[4] = {0};
    int nt = 0;
    char *save = NULL;
    char *tok = strtok_r(p, " ", &save);
    while (tok && nt < 4) {
        tokens[nt++] = tok;
        tok = strtok_r(NULL, " ", &save);
    }

    if (nt == 0) { free(buf); cmd->type = CMD_UNKNOWN; return cmd; }

    if (strcasecmp(tokens[0], "GET") == 0 && nt >= 2) {
        cmd->type = CMD_GET;
        strncpy(cmd->key, tokens[1], VAULT_MAX_KEY - 1);
    } else if (strcasecmp(tokens[0], "SET") == 0 && nt >= 3) {
        cmd->type = CMD_SET;
        strncpy(cmd->key, tokens[1], VAULT_MAX_KEY - 1);
        strncpy(cmd->value, tokens[2], VAULT_MAX_VALUE - 1);
        cmd->value_len = strlen(cmd->value);
    } else if (strcasecmp(tokens[0], "DEL") == 0 && nt >= 2) {
        cmd->type = CMD_DEL;
        strncpy(cmd->key, tokens[1], VAULT_MAX_KEY - 1);
    } else if (strcasecmp(tokens[0], "EXISTS") == 0 && nt >= 2) {
        cmd->type = CMD_EXISTS;
        strncpy(cmd->key, tokens[1], VAULT_MAX_KEY - 1);
    } else if (strcasecmp(tokens[0], "KEYS") == 0) {
        cmd->type = CMD_KEYS;
    } else if (strcasecmp(tokens[0], "QUIT") == 0) {
        cmd->type = CMD_QUIT;
    } else {
        cmd->type = CMD_UNKNOWN;
    }

    free(buf);
    return cmd;
}

void cmd_free(command_t *cmd) {
    free(cmd);
}
