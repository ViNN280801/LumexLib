#!/usr/bin/env bash
# Exercise the GDB wrapper with a local program and a core from the same program.
set -euo pipefail
IFS=$'\n\t'
umask 077

wrapper="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/hang_diag.sh"
scratch="$(mktemp -d /tmp/hang-diag.XXXXXXXX)"
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch"

# Keep the local GDB configuration and unrelated environment out of the core.
clean_env=(env -i HOME="$scratch" USER="$(id -un)" PATH="$PATH" LC_ALL=C DEBUGINFOD_URLS=)
ulimit -c 0
cat >sample.c <<'EOF'
#include <signal.h>
#include <string.h>

static void
stop_sample (void)
{
  raise (SIGABRT);
}

static void
call_sample (void)
{
  stop_sample ();
}

int
main (int argc, char **argv)
{
  if (argc == 1)
    return 0;
  if (argc != 2 || strcmp (argv[1], "stop here") != 0)
    return 1;
  call_sample ();
  return 2;
}
EOF
"${CC:-cc}" -std=c99 -O0 -gdwarf-4 sample.c -o sample

run_debugger() {
  local phase="$1"
  shift
  if ! "${clean_env[@]}" "$@" >console.log 2>&1; then
    printf '%s failed\n' "$phase" >&2
    exit 1
  fi
  if grep -Eq 'set logging (on|off).*deprecated' console.log; then
    printf '%s used a deprecated logging command\n' "$phase" >&2
    exit 1
  fi
}

expect_line() {
  if ! grep -Fq -- "$2" "$1"; then
    printf 'Expected "%s" in %s\n' "$2" "$1" >&2
    exit 1
  fi
}

check_snapshot() {
  expect_line "$1" "========== memory mappings =========="
  expect_line "$1" "========== threads =========="
  expect_line "$1" "========== crash: faulting thread bt full =========="
  expect_line "$1" "stop_sample ("
  expect_line "$1" "========== DONE =========="
  expect_line "$1" "end of hang_diag log"

  # The sample has one thread and more than three frames at the stop.
  if ! awk -v depth="$2" '
    /^========== / {
      full = ($0 == "========== crash: faulting thread bt full ==========")
      limited = ($0 == "========== all threads bt (depth " depth ") ==========")
    }
    $1 ~ /^#[0-9]+$/ {
      if (full) available++
      if (limited) logged++
    }
    END {
      expected = available < depth ? available : depth
      exit !(available > 3 && logged == expected)
    }
  ' "$1"; then
    printf 'Unexpected frame count at depth %s in %s\n' "$2" "$1" >&2
    exit 1
  fi
}

mkdir "library dir"
run_log="signal stop.log"
printf 'previous contents\n' >"$run_log"
run_debugger "Signal stop" HANG_BT_DEPTH=3 HANG_VERBOSE=1 \
  "$wrapper" --gdb --run ./sample "$run_log" "$PWD/library dir" -- "stop here"
check_snapshot "$run_log" 3
# GDB 8.2 sends the stop notification to the console and logs the reason via info program.
if ! grep -Fq 'received signal SIGABRT' "$run_log"; then
  expect_line console.log "received signal SIGABRT"
  expect_line "$run_log" "stopped with signal SIGABRT"
fi
expect_line "$run_log" "$PWD/library dir"
expect_line "$run_log" "verbose: all thread registers"
if grep -Fq 'previous contents' "$run_log"; then
  echo "GDB appended to the old report" >&2
  exit 1
fi

run_debugger "Normal exit" "$wrapper" --gdb --run ./sample exit.log
expect_line exit.log "Target exited without a stop"
expect_line exit.log "========== DONE =========="
expect_line exit.log "end of hang_diag log"
if grep -Fq 'crash context' exit.log; then
  echo "Unexpected crash report for a normal exit" >&2
  exit 1
fi

run_debugger "Core generation" gdb -nx -batch -ex run -ex 'generate-core-file sample.core' --args ./sample "stop here"
run_debugger "Core analysis" "$wrapper" --gdb --core ./sample sample.core core.log
check_snapshot core.log 20
echo "GDB signal, exit and core checks passed"
