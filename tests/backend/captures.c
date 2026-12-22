#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static int64_t observed;
static const int64_t *saved;

void capture_lock(void) {
    if (pthread_mutex_lock(&gate) != 0) abort();
}

void capture_unlock(void) {
    if (pthread_mutex_unlock(&gate) != 0) abort();
}

void *capture_worker(void *arg) {
    capture_lock();
    observed = *(const int64_t *)arg;
    capture_unlock();
    return NULL;
}

int64_t capture_observed(void) { return observed; }

void nili_backend_hold(const int64_t *arg) { saved = arg; }
int64_t nili_backend_read(void) { return *saved; }

int64_t abi_letter(const unsigned char *text) { return text[0]; }
