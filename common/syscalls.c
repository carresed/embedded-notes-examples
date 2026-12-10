/* Minimal newlib system calls for examples without an OS or console. The examples do not use
 * stdio; these stubs only satisfy the linker (and keep it quiet about the default ones). */
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

int _close(int fd) { (void)fd; errno = EBADF; return -1; }
int _fstat(int fd, struct stat *st) { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd) { (void)fd; return 1; }
int _lseek(int fd, int off, int dir) { (void)fd; (void)off; (void)dir; return 0; }
int _read(int fd, char *buf, int len) { (void)fd; (void)buf; (void)len; errno = EIO; return -1; }
int _write(int fd, const char *buf, int len) { (void)fd; (void)buf; return len; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }
void _exit(int status) { (void)status; for (;;) { } }

/* Heap between the end of .bss (linker symbol "end") and the reserved stack area. */
extern char end;
extern char _estack;
extern char _Min_Stack_Size;
void *_sbrk(ptrdiff_t incr)
{
    static char *brk = &end;
    char *limit = &_estack - (ptrdiff_t)&_Min_Stack_Size;
    if (brk + incr > limit) { errno = ENOMEM; return (void *)-1; }
    char *prev = brk;
    brk += incr;
    return prev;
}
