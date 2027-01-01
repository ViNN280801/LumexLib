# LumexInterprocess: what processes on one machine share, from C++11 {#lumex_interprocess}

`lumex::core::interprocess` (target `lumex::interprocess`, a compiled library, option `LUMEX_BUILD_INTERPROCESS`; needs `lumex::expected`, `lumex::filesystem`, `lumex::reflection` and `lumex::utility`) holds one tool for now: `lock::interprocess_lock`, an exclusive lock of a file. One lock file per resource (an instrument, a port): the name of the file is the key. Two processes that take the lock of the same file never hold it at the same time, and the system releases the lock when its process ends in any way, a crash and the task manager included.

```cpp
// lumex/examples/interprocess/example_interprocess_lock.cpp (shortened)
#include "lumex/core/interprocess/LumexInterprocess"

namespace lk = lumex::core::interprocess::lock;

auto lock = lk::interprocess_lock::try_acquire (directory / "device_a.lock",
                                                "{\"pid\":1234}");
if (!lock && lock.error ().kind == lk::lock_error::busy)
  {
    // Another process holds it; its payload says which one.
    auto const owner = lk::interprocess_lock::read_payload (
        directory / "device_a.lock");
  }
```

## The class

- `try_acquire (file, payload)` never waits. It creates the directories of `file` and the file itself when they are missing, takes the lock, and cuts the file to `payload` (a short text that names the holder, for example its process ID and a time as JSON). The result is `expected<interprocess_lock, lock_failure_t>`: the lock, or why there is none.
- `read_payload (file)` reads the payload without taking the lock, whether the lock is held or not; at most the first 64 KiB. It is a hint for a message: it may be cut short while the holder writes it, and any program may write into the file.
- `release ()` or the destructor unlock and close the file; the file stays. The object is move-only; a moved-from object holds nothing. `owns_lock ()` tells whether the object still holds its lock.
- An object is not shared between threads. The class keeps no global state.

Failures are values, never exceptions: `lock_failure_t { kind, system_code }`. `kind` is the reflected enum `lock_error` (`to_string ()` gives `"busy"`, `"access_denied"`, `"io_error"`; `lumex::core::fmt` formats it by name):

| `lock_error` | When | `system_code` |
| --- | --- | --- |
| `busy` | another open file holds the lock: another process, or another `interprocess_lock` of this process on the same file | `ERROR_LOCK_VIOLATION`, `ERROR_SHARING_VIOLATION`; `EWOULDBLOCK` |
| `access_denied` | the user may not create or open the directory or the file | `ERROR_ACCESS_DENIED`; `EACCES`, `EPERM`, `EROFS` |
| `io_error` | anything else: no such file (`read_payload`), a full disk, a path the system refuses, a directory in place of the file (the same kind on both systems), on Windows a path that is not valid UTF-8 | the number of the system: `ERROR_ACCESS_DENIED` (Windows) or `EISDIR` (POSIX) for a directory, `ERROR_INVALID_NAME` for invalid UTF-8 |

The number of the system travels for the log; its text does not (on Windows it is in the ANSI code page).

## How it works

| | Windows | POSIX |
| --- | --- | --- |
| Open | `CreateFileW`, sharing read and write, `OPEN_ALWAYS` | `open (O_CREAT \| O_RDWR \| O_CLOEXEC, 0666)` |
| Lock | `LockFileEx (LOCKFILE_EXCLUSIVE_LOCK \| LOCKFILE_FAIL_IMMEDIATELY)` on one byte at offset `0x7FFFFFFF00000000` | `flock (LOCK_EX \| LOCK_NB)` |
| Payload | written from the start, `SetEndOfFile` after it | `pwrite` from the start, `ftruncate` after it |
| Release | `UnlockFileEx`, `CloseHandle` | `flock (LOCK_UN)`, `close` |

- The locked byte lies far behind the data: a range locked through one handle cannot be read through another, and `read_payload` must read while the lock is held.
- `flock`, not `fcntl`: a `fcntl` record lock belongs to the process and is released when the process closes any descriptor of the file (a log reader, a backup tool in the same process). A `flock` lock belongs to the open file.
- The class never deletes the file. Deleting a file that another process has open would let two processes lock two different files of the same name. A program can still unlink it while it is held on POSIX: another process then creates and locks a new file of the same name, and both believe they hold the lock. On Windows the handle does not share deletion, so the system refuses.
- The file mode on POSIX is 0666 before the umask: the file follows the umask (0644 under the usual 022). Another user takes the same lock only through a shared directory and a group or a umask that let them open the file for writing; the code does not widen the mode.
- `flock` over NFS is emulated with `fcntl` record locks by the Linux client. There the lock is released when the process closes any descriptor of the file, the caveat that `flock` avoids on a local file system. Keep the lock files on a local file system.
- The lock is advisory: it protects against programs that take the same lock, not against a program that just opens the file.
- On Windows the system releases the lock of a process that ended without unlocking soon, but not always at once: a program that starts right after such an end may retry a few times (the tests retry for up to 5 s).
- Paths are UTF-8 (`lumex::core::filesystem::fs::path`) and go to the wide functions of Windows, so a data directory under a profile with a Cyrillic name works. From C++17 a `std::filesystem::path` converts. A path that is not valid UTF-8 is refused on Windows (`io_error`, `system_code` `ERROR_INVALID_NAME`, also for `read_payload`), because the skipped bytes would name another file; POSIX takes the bytes as they are and checks nothing.

## Comparison with existing solutions

The [payload benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/interprocess/README.md) compares `interprocess_lock::read_payload` with a binary `std::ifstream` reader capped at the same 64 KiB. Each call opens the same local file, reads into a fresh string and closes the file. Both readers preserve embedded zeros. The file stays unchanged after warm-up. Neither reader acquires a lock.

The table gives medians over eight samples per reader on Windows x64 with clang-cl 21.1.7 in Release mode.

| File bytes | Bytes returned | Lumex ns/call | Stream ns/call | String capacity in bytes for each reader |
| ---: | ---: | ---: | ---: | ---: |
| 64 | 64 | 13690.97 | 15222.56 | 79 |
| 65537 | 65536 | 28762.11 | 32983.79 | 93475 |

Capacity excludes the terminator, stream buffers and filesystem cache. The timings cover repeated reads only. They give no estimate for cold reads, lock acquisition or contention.

With the same compiler and `/std:c++14 /O2 /MD`, compiling one function that returns the payload took a median of 725.61 ms with Lumex and 351.45 ms with the stream reader over six builds each. This excludes linking and building the interprocess library.

[Raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/interprocess/results/samples.csv) and [median table](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/interprocess/results/summary.md).

![Payload read and consumer compile times](../../../benchmarks/interprocess/results/interprocess_comparison.svg)

## Strengths and weaknesses

- Use `read_payload` to display a hint about the holder after `try_acquire` reports `busy`. It reports read failures through `lock_failure_t`. Only a successful acquisition gives the caller ownership.
- A concurrent writer can leave the reader with a partial message. Keep hints short and tolerate missing fields. For files that must be read beyond 64 KiB, a stream lets the caller choose the limit.

## Building

The library is compiled as C++11 and exports the class through `LUMEX_INTERPROCESS_API` (`lumex/LumexExport.hpp`, keyed on `LumexCore_interprocess_EXPORTS`). Each system has its own source file (`lock/LumexInterprocessLockWindows.cpp`, `lock/LumexInterprocessLockPosix.cpp`); the module's `CMakeLists.txt` compiles the one of the target, and each file stops with `#error` on the wrong system.

## Tests and examples

- `lumex/tests/core/interprocess/`: `ctest -R '^interprocess\.'`, suites at C++11, 14, 17, 20 and 23. Besides the cases of one process (another object of the same process is another owner), a second process holds the lock and is killed (`TerminateProcess`, `SIGKILL`), and death tests end a holder with `_Exit`; one of them checks that the child locked the very file the parent reads.
- `lumex/examples/interprocess/`: `LumexInterprocessExampleLock` (the whole class in one process) and `LumexInterprocessExampleLockHold <seconds>` (run it in two consoles). `LumexInterprocessExampleLockRetry` waits for a lock that another owner holds: a retry loop of the caller with a pause and a limit, which retries only `busy` (a thread plays the other owner, so it runs in one process under CTest).
