# Integrated host memory check

From firmware/os on Linux with GCC, libasan, libubsan and nm run
`OMNIRIQ_MEMORY_CHECK=1 bash tests/console_app_host/run.sh`.
This opt-in run ends after the memory scenario. Run the normal suite separately.
LeakSanitizer is enabled by default. If the environment cannot run its exit
scan, prepend `OMNIRIQ_LSAN=0` and record that leak detection was unavailable.

The simulated app_main session starts and closes four trips in one process.
After each close the harness samples the ASan allocator before another start.
Equal live bytes at these checkpoints detect no net growth there. They include
the harness, libraries and runtime. They cannot rule out offsetting allocations,
transient peaks or leaks. The nm listing separates direct allocator and file
references by object, including fake hardware and test threads in the harness.
It does not count calls or attribute allocations inside libc. Follow sanitizer
stack traces to locate a fault. No device stack, heap or timing is measured.
