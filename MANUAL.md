# CrossCC Target Verification Manual

This manual describes the complete end-to-end verification checklist for validating a target profile (`ini/<target>.ini`) in `crosscc`.

---

## 1. Prerequisites & Baseline

1. Build `crosscc` and run the unit test suite:
   ```sh
   make clean && make crosscc test/crosscc_test && make test
   ```
2. Set a clean scratch directory for test artifacts (and optionally isolate `XDG_DATA_HOME` / `XDG_CACHE_HOME` if testing provisioning):
   ```sh
   export SCRATCH=/tmp/crosscc_check
   mkdir -p "$SCRATCH"
   ```
3. Verify configuration loading and target discovery:
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,help
   ./crosscc -Wx,c=ini/config.ini -Wx,info
   ```
   Confirm `<target>` appears in `-Wx,info` with its configured `[settings].description`.

   > **Note:** Omit `-Wx,c=ini/config.ini` only if a global config exists at `~/.config/crosscc/config.ini` or `./crosscc.ini` in the working directory.

---

## 2. Dry-Run & Macro Expansion Check

Before compiling anything, inspect the expanded command lines for each mode using `-Wx,dryrun -Wx,v=2`:

```sh
for M in cc cxx as ld ar run db; do
  echo "=== mode=$M ==="
  ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=$M -Wx,dryrun -Wx,v=2 dummy_input
done
```

Verify in the `[dryrun]` output:
- `{sysroot.dir}`, `{settings.id}`, and `{ENV:...}` expand to non-empty, valid paths.
- `{LATEST}` expands to the actual GCC/libstdc++ version directory (e.g., `11.2.1`) rather than an empty string. (An empty `{LATEST}` indicates `[sysroot].dir` does not match the unpacked layout on disk.)
- `[supermodes]` inheritance applies: `cc` and `cxx` include `[compiler]` flags in addition to `[compiler-c]` / `[compiler-cxx]`.
- `[sysroot].env`, `[<supermode>].env`, and `[<mode>].env` appear as expected when configured.

---

## 3. Sysroot Provisioning & Cache Verification

Test provisioning into an isolated `XDG_DATA_HOME` and `XDG_CACHE_HOME`:

1. **Dry-run provisioning** (with empty `XDG_DATA_HOME`):
   ```sh
   XDG_DATA_HOME="$SCRATCH/data" XDG_CACHE_HOME="$SCRATCH/cache" \
     ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,dryrun -Wx,v=2 "$SCRATCH/hello.c"
   ```
   Confirm `mkdir -p`, `settings.download` (`curl`), optional SHA-256 verification, `sysroot.unpack` (`tar`), and optional `sysroot.setup` are printed with properly expanded `{ARG:1}` / `{ARG:2}` values.

2. **Real provisioning** (if network/tar hard-links are permitted on the host):
   - Run without `-Wx,dryrun` and confirm `[sysroot].dir` exists afterward and matches the expected sysroot layout (`include/`, `lib/`, `../lib/gcc/<id>/<version>/`).
   - If `[sysroot].checksum` is set, test that a corrupted cached archive is detected, removed, and re-downloaded.
   - If `[sysroot].dir` is intentionally empty (e.g. `host.ini`), confirm provisioning is skipped cleanly.

---

## 4. C Compilation, Build Variants & ELF Check

Create a minimal C test file:
```c
// $SCRATCH/hello.c
#include <stdio.h>
int main(void) {
    printf("c ok\n");
    return 0;
}
```

1. **Static executable (debug & release)**:
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,b=debug   -Wx,l=static "$SCRATCH/hello.c" -o "$SCRATCH/hello_dbg"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,b=release -Wx,l=static "$SCRATCH/hello.c" -o "$SCRATCH/hello_rel"
   ```
2. **Optimization overrides**:
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,o=size  "$SCRATCH/hello.c" -o "$SCRATCH/hello_os"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,o=speed "$SCRATCH/hello.c" -o "$SCRATCH/hello_o3"
   ```
3. **Sanitizer & profiler flags** (check dry-run first; runtime support depends on target libc/sysroot):
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,s -Wx,p -Wx,dryrun -Wx,v=2 "$SCRATCH/hello.c"
   ```
4. **Verify binary format & execution**:
   ```sh
   file "$SCRATCH/hello_dbg" "$SCRATCH/hello_rel"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/hello_rel"
   ```
   Confirm `file` reports the expected target architecture and `run` prints `c ok` with exit code `0`.

---

## 5. Static & Dynamic Library Viability

Create a library source and consumer:
```c
// $SCRATCH/libmath.c
int add(int a, int b) { return a + b; }
```
```c
// $SCRATCH/use_math.c
#include <stdio.h>
int add(int a, int b);
int main(void) {
    printf("sum=%d\n", add(19, 23));
    return 0;
}
```

### 5a. Static Library (`.a`) via `cc` + `ar`
```sh
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,b=release -c "$SCRATCH/libmath.c" -o "$SCRATCH/libmath.o"
rm -f "$SCRATCH/libmath.a"
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=ar "$SCRATCH/libmath.a" "$SCRATCH/libmath.o"
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,l=static "$SCRATCH/use_math.c" "$SCRATCH/libmath.a" -o "$SCRATCH/use_static"
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/use_static"
```
Expected: `sum=42`.

### 5b. Shared Library (`.so`) & Dynamic Linking
```sh
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,l=shared -shared "$SCRATCH/libmath.c" -o "$SCRATCH/libmath.so"
./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -Wx,l=shared "$SCRATCH/use_math.c" "$SCRATCH/libmath.so" -Wl,-rpath,"$SCRATCH" -o "$SCRATCH/use_shared"
```
Verify dynamic headers and execution:
- Inspect `file "$SCRATCH/use_shared"` and `readelf -d "$SCRATCH/use_shared"` to confirm it is `dynamically linked` and `NEEDED` includes `libmath.so` and target libc (`libc.so` / `libc.musl-*.so.1`).
- Run under the emulator with sysroot prefix so the dynamic linker (`ld-musl-*.so.1`) and `libmath.so` are found:
  ```sh
  QEMU_LD_PREFIX="<sysroot.dir>" LD_LIBRARY_PATH="$SCRATCH:<sysroot.dir>/lib" \
    ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/use_shared"
  ```
  Expected: `sum=42` (Note: if `static` is in `[compiler].flags` globally rather than `[compiler].static`, `-Wx,l=shared` will still link statically—check `file` output!).

---

## 6. C++ Cross-Compilation & Linking

Create a C++ test exercising headers, STL, and exceptions:
```cpp
// $SCRATCH/hello.cpp
#include <iostream>
#include <stdexcept>
#include <vector>

int main() {
    std::vector<int> v = {1, 2, 3};
    try {
        throw std::runtime_error("ok");
    } catch (const std::exception& e) {
        std::cout << "cpp " << e.what() << " " << v.size() << "\n";
    }
    return 0;
}
```

1. **Compile & run static C++**:
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cxx -Wx,l=static "$SCRATCH/hello.cpp" -o "$SCRATCH/hello_cpp"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/hello_cpp"
   ```
   Expected: `cpp ok 3`.
   - If compilation fails with host C++ header errors (e.g., Termux `libc++` headers instead of sysroot `libstdc++`), verify `[compiler-cxx].flags` includes `-stdlib=libstdc++ --gcc-toolchain={sysroot.dir}/..` and `{LATEST}` resolves cleanly.

2. **Compile & run shared C++** (verifies `libstdc++.so` / `libgcc_s.so` availability in sysroot):
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cxx -Wx,l=shared "$SCRATCH/hello.cpp" -o "$SCRATCH/hello_cpp_shared"
   QEMU_LD_PREFIX="<sysroot.dir>" LD_LIBRARY_PATH="<sysroot.dir>/lib" \
     ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/hello_cpp_shared"
   ```

3. **Mixed C + C++ linking**:
   Link `$SCRATCH/libmath.o` (compiled with `-Wx,m=cc -c`) into a C++ `main` using `-Wx,m=cxx` (with `extern "C" int add(int, int);`), and run via `-Wx,m=run`.

---

## 7. Standalone Assembler (`as`) & Linker (`ld`)

1. Emit target assembly from C, assemble with `-Wx,m=as`, and link:
   ```sh
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc -S "$SCRATCH/hello.c" -o "$SCRATCH/hello.s"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=as "$SCRATCH/hello.s" -o "$SCRATCH/hello_as.o"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=cc "$SCRATCH/hello_as.o" -o "$SCRATCH/hello_from_as"
   ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=run "$SCRATCH/hello_from_as"
   ```
   Note: Ensure `[assembler].binary` and `[linker].binary` resolve to target-capable tools (e.g., `x86_64-linux-musl-as` / `lld` rather than an incompatible host `as`/`ld`).

2. Verify standalone linker (`-Wx,m=ld`) dry-run and flags (`[linker].flags`, `[linker].debug`, `[linker].release`).

---

## 8. Runner (`run`) & Debugger (`db`) Verification

1. **Runner**:
   - Confirm `[runner].binary` and `[runner].flags` execute target binaries and propagate exit codes (test a binary that returns `42` and verify `$? == 42`).

2. **Debugger (`-Wx,m=db`)**:
   - Inspect dry-run first:
     ```sh
     ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=db -Wx,dryrun -Wx,v=2 "$SCRATCH/hello_dbg"
     ```
     Confirm `crosscc` prepares the background `[runner]` command with `[runner].debug` (e.g., `qemu-<arch> -cpu max -g 1234 <bin>`) and the foreground `[debugger]` command (e.g., `gdb-multiarch -ex "target remote :1234" <bin>`).
   - Interactive check (when `gdb-multiarch` / `gdb` is installed):
     ```sh
     ./crosscc -Wx,c=ini/config.ini -Wx,t=<target> -Wx,m=db -ex "b main" -ex "c" -ex "bt" -ex "q" "$SCRATCH/hello_dbg"
     ```
     Confirm the debugger connects to the runner's GDB stub, hits `main`, prints a valid backtrace, and exits cleanly without leaving an orphaned runner process.

---

## 9. Symlink Invocation (`<target>-cr<mode>`)

Verify symlink-based target and mode derivation:

```sh
mkdir -p "$SCRATCH/bin"
for M in cc cxx as ld ar run db; do
  ln -sfn "$(pwd)/crosscc" "$SCRATCH/bin/<target>-cr$M"
done

"$SCRATCH/bin/<target>-crcc"  -Wx,c=ini/config.ini "$SCRATCH/hello.c" -o "$SCRATCH/sym_c"
"$SCRATCH/bin/<target>-crrun" -Wx,c=ini/config.ini "$SCRATCH/sym_c"
```

Also verify expected error handling:
- Unprefixed names (e.g., `<target>-cc`) are rejected (`Invalid command name`).
- Canonical mode names (e.g., `-Wx,m=compiler-c`) are rejected (`Invalid mode`).
- Contradictory target/mode flags (e.g., `<target>-crcc -Wx,t=other`) abort with a conflict error.
