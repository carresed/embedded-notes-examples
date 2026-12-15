# Default: __malloc_lock with vTaskSuspendAll(). -critical: taskENTER_CRITICAL(). -nolock: no lock
# hooks at all (the bug of the article; expect heap errors or a fault in the allocator).
add_example(newlib-locks          TARGET U575 SOURCES main.c FREERTOS)
add_example(newlib-locks-critical TARGET U575 SOURCES main.c FREERTOS DEFINES MALLOC_LOCK_MODE=2)
add_example(newlib-locks-nolock   TARGET U575 SOURCES main.c FREERTOS DEFINES MALLOC_LOCK_MODE=0)
