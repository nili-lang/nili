#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int __real_pthread_attr_init(pthread_attr_t *attr);
int __real_pthread_attr_setstacksize(pthread_attr_t *attr, size_t size);
int __real_pthread_attr_destroy(pthread_attr_t *attr);
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
long __real_sysconf(int name);

static char trace[8];
static size_t used;

static int fails(char stage) {
    if (used == sizeof(trace) - 1)
        abort();
    trace[used++] = stage;
    const char *failure = getenv("NILI_TEST_ATTR_FAILURE");
    return failure && *failure == stage;
}

long __wrap_sysconf(int name) {
    return name == _SC_NPROCESSORS_ONLN ? 2 : __real_sysconf(name);
}

int __wrap_pthread_attr_init(pthread_attr_t *attr) {
    return fails('I') ? EAGAIN : __real_pthread_attr_init(attr);
}

int __wrap_pthread_attr_setstacksize(pthread_attr_t *attr, size_t size) {
    return fails('S') ? EINVAL : __real_pthread_attr_setstacksize(attr, size);
}

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*entry)(void *), void *arg) {
    return fails('C') ? EAGAIN : __real_pthread_create(thread, attr, entry, arg);
}

int __wrap_pthread_attr_destroy(pthread_attr_t *attr) {
    fails('D');
    return __real_pthread_attr_destroy(attr);
}

void thread_attr_trace(void) { puts(trace); }
