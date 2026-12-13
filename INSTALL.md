# Building & Installing `crosscc`

## Build & Test

```sh
make          # build crosscc, test/crosscc_test, check-win-api, compile_commands.json
make test     # run the unit test suite (./test/crosscc_test)
make clean    # remove build artifacts
make mrproper # also remove fetched headers under src/support/
```

## Install & Uninstall

```sh
make install   # installs crosscc, cr<mode> / <target>-cr<mode> symlinks, and ini/*.ini
make uninstall # removes the installed binary, symlinks, and data directory
```

`make install` creates relative symlinks to `crosscc` in `$(BINDIR)` for each mode defined under `[modes]` in `ini/config.ini` (`cr<mode>`) as well as `<target>-cr<mode>` for every target `.ini` file in `ini/` whose corresponding mode section defines a non-empty `binary` setting. `make uninstall` removes `crosscc`, all corresponding symlinks, and `$(DATADIR)`.

## `Makefile` Variables

| Variable | Default | Description |
|---|---|---|
| `PREFIX` | `/usr/local` | Base installation prefix. |
| `BINDIR` | `$(PREFIX)/bin` | Directory where the `crosscc` binary (`0755`) and mode/target symlinks are installed. |
| `DATADIR` | `$(PREFIX)/share/crosscc` | Directory where `ini/*.ini` files are installed (`0644`). Compiled into `crosscc` as `CROSSCC_DATADIR`. |
| `DESTDIR` | *(empty)* | Optional staging root prepended to installation paths (useful for packaging). |
| `INSTALL` | `install` | Command used to create directories and copy installed files. |
| `CC` | `clang` | C compiler used to build `crosscc` and its tests. |
| `CFLAGS` | `-std=c11 -Weverything -g -I ./src -DCROSSCC_DATADIR=\"$(DATADIR)\" ...` | Compiler flags (includes `CROSSCC_DATADIR` for the global config fallback). |
| `LDFLAGS` | *(empty)* | Extra linker flags passed when linking executables. |

> **Note:** `CROSSCC_DATADIR` is baked into the binary at compile time, so pass `PREFIX` / `DATADIR` consistently to both `make` and `make install` (or run `make clean` before rebuilding with a different prefix).

## Common Examples

**Default system-wide install (`/usr/local`):**
```sh
make
sudo make install
```

**Self-contained install under `/opt/crosscc`:**
```sh
make PREFIX=/opt/crosscc
sudo make PREFIX=/opt/crosscc install
```

**Staged install for packaging (`/usr`):**
```sh
make PREFIX=/usr
make PREFIX=/usr DESTDIR=/tmp/pkg install
```

**Rootless per-user install (`~/.local`):**
```sh
make PREFIX="$HOME/.local"
make PREFIX="$HOME/.local" install
```

## Configuration Lookup Order

When `crosscc` starts, `load_ini()` selects the main `config.ini` in this order:

1. Explicit `-Wx,config=<path>` option.
2. `./crosscc.ini` in the current working directory.
3. User-local config:
   * POSIX: `$XDG_CONFIG_HOME/crosscc/config.ini` (fallback: `$HOME/.config/crosscc/config.ini`).
   * Windows: `%APPDATA%/crosscc/config.ini`.
4. System-wide fallback: `CROSSCC_DATADIR/ini/config.ini` (set from `$(DATADIR)` in the `Makefile`).
