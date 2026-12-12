CC      = gcc
CFLAGS  = -std=c11 -O2 -Wall -Wextra -Werror -Wno-restrict -D_GNU_SOURCE -pthread
LDFLAGS = -pthread
SRC     = src/main.c src/vault.c src/protocol.c src/server.c src/client.c
OBJ     = $(SRC:.c=.o)
BIN     = vault

.PHONY: all clean test

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJ) $(BIN) vault.wal

test: $(BIN)
	@echo "--- server test ---"
	@rm -f /tmp/vault_test.wal
	@./$(BIN) -p 9999 -w /tmp/vault_test.wal & PID=$$!; \
	fail=0; \
	for i in 1 2 3 4 5; do \
		if ss -tlnp 2>/dev/null | grep -q ':9999'; then break; fi; \
		if netstat -tlnp 2>/dev/null | grep -q ':9999'; then break; fi; \
		sleep 1; \
	done; \
	if ./$(BIN) -p 9999 SET testkey hellovalue | grep -q OK; then echo "PASS: SET"; else echo "FAIL: SET"; fail=1; fi; \
	if ./$(BIN) -p 9999 GET testkey | grep -q hellovalue; then echo "PASS: GET"; else echo "FAIL: GET"; fail=1; fi; \
	if ./$(BIN) -p 9999 EXISTS testkey | grep -q 1; then echo "PASS: EXISTS"; else echo "FAIL: EXISTS"; fail=1; fi; \
	if ./$(BIN) -p 9999 DEL testkey | grep -q OK; then echo "PASS: DEL"; else echo "FAIL: DEL"; fail=1; fi; \
	kill $$PID 2>/dev/null || true; \
	wait $$PID 2>/dev/null || true; \
	rm -f /tmp/vault_test.wal; \
	exit $$fail
