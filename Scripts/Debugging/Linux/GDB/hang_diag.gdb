# hang_diag.gdb - batch snapshot of a hung process or core dump (sourced by hang_diag.sh).
# Pure GDB commands only (no Python required).
# The wrapper sets the logging file and solib-search-path directly via -ex.
# Variables (set via -ex before -x):
#   $hang_verbose, $hang_bt_depth, $hang_mode (0 live, 1 core, 2 run)
#   $hang_shell_log (1 = stdout only; hang_diag.sh uses tee when sudo attach)

set pagination off
set print demangle on
set print pretty on
set print thread-events off
set print elements 0

if $hang_shell_log == 0
  # GDB 9 introduced $_gdb_major. GDB 12 changed both logging commands.
  set $hang_legacy_logging = 1
  if !$_isvoid($_gdb_major)
    set $hang_legacy_logging = ($_gdb_major < 12)
  end
  set logging overwrite on
  set logging redirect on
  if $hang_legacy_logging
    set logging on
  else
    set logging enabled on
  end
else
  echo \n(shell tee logging; GDB internal logging disabled for sudo attach)\n
end

# GDB 8.2 can send frames to the console when logging starts inside an
# if block and thread apply runs at the top level of the command file.
define hang_backtrace
  printf "\n========== all threads bt (depth %d) ==========\n", $hang_bt_depth
  thread apply all bt $hang_bt_depth
end

define hang_finish
  echo \n========== DONE ==========\n
  if $hang_shell_log == 0
    if $hang_legacy_logging
      set logging off
    else
      set logging enabled off
    end
  end
  if $hang_mode == 0
    detach
  end
  quit
end

echo \n========================================================================\n hang_diag snapshot\n========================================================================\n

echo \n========== gdb version ==========\n
show version

echo \n========== solib path ==========\n
show solib-search-path

if $hang_mode == 2
  echo \n========== run target ==========\n
  run
  if !$_isvoid($_exitcode) || !$_isvoid($_exitsignal)
    echo \nTarget exited without a stop. No stack is available.\n
    hang_finish
  end
end

echo \n========== target executable ==========\n
info proc exe

if $hang_mode == 0
  echo \n========== live process (proc) ==========\n
  info proc cmdline
  info proc cwd
  echo \n(proc environ is appended by hang_diag.sh after detach)\n
end

echo \n========== process (summary) ==========\n
info proc

echo \n========== memory mappings ==========\n
info proc mappings

if $hang_mode == 0
  echo \n========== process stat ==========\n
  info proc stat

  echo \n========== process status ==========\n
  info proc status
end

sharedlibrary

echo \n========== shared libraries ==========\n
info sharedlibrary

echo \n========== threads ==========\n
info threads

if $hang_mode != 0
  echo \n========== crash context ==========\n
  echo Stop reason / signal (see below)\n
  info program

  echo \n========== crash: signal table ==========\n
  info signals

  echo \n========== crash: faulting frame ==========\n
  frame
  info args
  info locals

  echo \n========== crash: disassembly at PC ==========\n
  x/8i $pc

  echo \n========== crash: memory at PC ==========\n
  x/16gx $pc-64

  echo \n========== crash: faulting thread bt full ==========\n
  bt full
end

echo \n========== current thread registers ==========\n
info registers

hang_backtrace

if $hang_verbose != 0
  echo \n========== all threads bt full ==========\n
  thread apply all bt full

  echo \n========== verbose: thread frames ==========\n
  thread apply all frame

  echo \n========== verbose: thread args ==========\n
  thread apply all info args

  echo \n========== verbose: thread locals ==========\n
  thread apply all info locals

  echo \n========== verbose: all thread registers ==========\n
  thread apply all info registers
else
  if $hang_mode == 0
    echo \n========== all threads bt full ==========\n
    thread apply all bt full
  end
end

echo \n========== sanitizer / stderr hints ==========\n
echo Search this log for MemorySanitizer, AddressSanitizer, UndefinedBehaviorSanitizer,\n
echo ThreadSanitizer, ERROR:, SUMMARY: lines. Inferior stderr is merged when using hang_diag.sh tee.\n

hang_finish
