add_example(gcc-syscalls TARGET F401 SOURCES main.c)

# This example provides its own newlib syscalls (that is the article's point), so drop the shared stubs
# that add_example() adds to every example; otherwise _write, _sbrk, ... would be defined twice.
get_target_property(gcc_syscalls_sources gcc-syscalls SOURCES)
list(FILTER gcc_syscalls_sources EXCLUDE REGEX "common/syscalls\\.c$")
set_property(TARGET gcc-syscalls PROPERTY SOURCES ${gcc_syscalls_sources})
