# vault

A persistent key-value store in C with WAL, snapshots, and a TCP protocol.

## Features

- **Hash table** with FNV-1a hashing and chaining
- **Write-ahead log** for crash recovery
- **Snapshots** for fast restarts
- **TCP server** with epoll on Linux
- **Read-write locks** for concurrent access

## Build

```bash
make
```

## Server

```bash
./vault -p 9000 -w vault.wal
```

## Client (CLI)

```bash
./vault -p 9000 SET mykey hello
./vault -p 9000 GET mykey
./vault -p 9000 EXISTS mykey
./vault -p 9000 DEL mykey
./vault -p 9000 KEYS
```

## Protocol

| Command | Args         | Response              |
|---------|--------------|----------------------|
| SET     | key value    | `OK` / `ERR ...`     |
| GET     | key          | `OK <len>\n<value>`  |
| DEL     | key          | `OK` / `ERR ...`     |
| EXISTS  | key          | `OK 1` / `OK 0`      |
| KEYS    |              | `OK <n>\n<keys...>`  |
| QUIT    |              | `OK bye`             |

## Architecture

```
client -> TCP -> protocol parser -> vault API -> hash table
                                    |            |
                                    +-----> WAL append
```

## License

MIT
