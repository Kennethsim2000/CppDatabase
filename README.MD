# CppDatabase

A small database engine implemented in C++17. The project includes page-based storage, a buffer pool, a persistent catalog, table storage, query execution components, a B+ tree index, a command interface, and a TCP server.

## Requirements

- C++17 compiler (GCC or Clang)
- CMake 3.10 or newer
- GoogleTest (required to build the test target)
- `nc` / Netcat (optional, for testing the TCP server from a terminal)

The TCP server currently uses POSIX sockets, so run it on Linux or macOS (or in WSL on Windows).

### Install GoogleTest

On Ubuntu / Debian:

```bash
sudo apt-get update
sudo apt-get install -y cmake g++ libgtest-dev
```

On macOS with Homebrew:

```bash
brew install cmake googletest
```

## Build

Run these commands from the repository root:

```bash
cmake -S . -B build
cmake --build build -j
```

This builds:
- `databasecpp` — the local interactive command-line interface
- `database_server` — the TCP server
- `test_database` — the GoogleTest test executable

## Run the automated tests

```bash
ctest --test-dir build --output-on-failure
```

Alternatively, run the test executable directly:

```bash
./build/tests/test_database
```

A successful run should report that all discovered tests passed. If CMake cannot find GoogleTest, install it using the instructions above and configure the build again.

## Quick test: TCP database server

This is the recommended end-to-end smoke test. It starts the server, creates a table, inserts a row, reads it back, shuts down cleanly, and then checks that the row is still present after restarting the server.

### 1. Start the server

From the repository root:

```bash
./build/database_server test_database.db 9000
```

Expected server output:

```text
CppDatabase server listening on port 9000
```

The arguments are:
- `test_database.db` — database file to use (optional; defaults to `database.db`)
- `9000` — TCP port (optional; defaults to `9000`)

Keep this terminal open. Open a second terminal for the client.

### 2. Connect with Netcat

```bash
nc 127.0.0.1 9000
```

Type each command on its own line. The server sends one response per command, terminated by `END`.

Input:

```sql
CREATE TABLE users (id INTEGER, name VARCHAR)
INSERT INTO users VALUES (1, 'Kenneth')
SELECT * FROM users
```

Expected responses:

```text
OK
END
OK
END
1 | Kenneth
END
```

What each response means:
- `CREATE TABLE` returns `OK` when the table is created.
- `INSERT INTO` returns `OK` when the row is inserted.
- `SELECT * FROM` returns each row, with column values separated by ` | `. An empty table returns just `END`.

### 3. Shut down the server cleanly

In the Netcat session, enter:

```sql
SHUTDOWN
```

Expected client response:

```text
SERVER SHUTTING DOWN
END
```

The server process should then exit. It flushes buffered pages before exiting. Use `SHUTDOWN` rather than force-killing the process when you want to test persistence.

### 4. Verify persistence

Start the server again using the same database file:

```bash
./build/database_server test_database.db 9000
```

Connect again:

```bash
nc 127.0.0.1 9000
```

Run:

```sql
SELECT * FROM users
```

Expected response:

```text
1 | Kenneth
END
```

This confirms that the table metadata and inserted row can be read after a clean server shutdown and restart.

Shut the server down again by entering `SHUTDOWN`. When you have finished testing, stop the server and remove the test database files if you no longer need them:

```bash
rm -f test_database.db
```

## Test the local command-line interface (optional)

The project also has a non-networked command interface:

```bash
./build/databasecpp local_test.db
```

Enter commands one per line:

```sql
CREATE TABLE products (id INTEGER, name VARCHAR, available BOOLEAN)
INSERT INTO products VALUES (1, 'Keyboard', TRUE)
SELECT * FROM products
EXIT
```

Expected output:

```text
OK
OK
1 | Keyboard | TRUE
```

## Supported command syntax

The command interface currently supports:

| Command | Example |
|---|---|
| Create a table | `CREATE TABLE users (id INTEGER, name VARCHAR)` |
| Insert a row | `INSERT INTO users VALUES (1, 'Kenneth')` |
| Read all rows | `SELECT * FROM users` |
| Close a client session | `QUIT` or `EXIT` |
| Stop the TCP server | `SHUTDOWN` |

Supported column types are `INTEGER`, `BIGINT`, `BOOLEAN`, and `VARCHAR`. Values must be supplied in the same order as the table columns. Boolean values are `TRUE` or `FALSE`, and VARCHAR values must be enclosed in single quotes.

This is an intentionally small command parser, not a full SQL implementation. It does not currently support `WHERE`, custom projections, `UPDATE`, or `DELETE`. Commas inside quoted VARCHAR values and escaped quotes are not supported.

The TCP server handles one connected client at a time. It uses newline-delimited commands and is intended as a simple project interface, not a production-ready network service.

## Optional: sanitizers

For a ThreadSanitizer build:

```bash
cmake -S . -B build-tsan -DENABLE_TSAN=ON -DCMAKE_CXX_COMPILER=clang++
cmake --build build-tsan -j
ctest --test-dir build-tsan --output-on-failure
```

For AddressSanitizer and UndefinedBehaviorSanitizer, configure with `-DENABLE_ASAN=ON` and/or `-DENABLE_UBSAN=ON`.

## Project status

The core learning-project scope is complete: storage, buffer management, table and catalog persistence, query and index components, a basic command processor, and a TCP interface are implemented. Further features such as concurrent clients, richer SQL parsing, transactions, and crash recovery are possible extensions rather than requirements for the current project.
