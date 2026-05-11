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
	for i in 1 2 3 4 5; do \
		if ss -tlnp 2>/dev/null | grep -q ':9999'; then break; fi; \
		if netstat -tlnp 2>/dev/null | grep -q ':9999'; then break; fi; \
		sleep 1; \
	done; \
	./$(BIN) -p 9999 SET testkey hellovalue | grep -q OK && echo "PASS: SET" || echo "FAIL: SET"; \
	./$(BIN) -p 9999 GET testkey | grep -q hellovalue && echo "PASS: GET" || echo "FAIL: GET"; \
	./$(BIN) -p 9999 EXISTS testkey | grep -q 1 && echo "PASS: EXISTS" || echo "FAIL: EXISTS"; \
	./$(BIN) -p 9999 DEL testkey | grep -q OK && echo "PASS: DEL" || echo "FAIL: DEL"; \
	kill $$PID 2>/dev/null || true; \
	wait $$PID 2>/dev/null || true; \
	rm -f /tmp/vault_test.wal
