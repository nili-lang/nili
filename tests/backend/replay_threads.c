#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>

char *nili_env(const char *name);
int __real_pthread_mutex_unlock(pthread_mutex_t *mutex);

static sem_t first_selected, second_finished;
static _Thread_local int pause_after_selection;
static char *first, *second;

// Pause the first caller after the real tape mutex was unlocked, not while holding it.
int __wrap_pthread_mutex_unlock(pthread_mutex_t *mutex) {
    int status = __real_pthread_mutex_unlock(mutex);
    if (status == 0 && pause_after_selection) {
        pause_after_selection = 0;
        if (sem_post(&first_selected) || sem_wait(&second_finished))
            abort();
    }
    return status;
}

void replay_prepare(void) {
    if (sem_init(&first_selected, 0, 0) || sem_init(&second_finished, 0, 0))
        abort();
}

void *replay_first(void *unused) {
    (void)unused;
    pause_after_selection = 1;
    first = nili_env("FIRST");
    return NULL;
}

void *replay_second(void *unused) {
    (void)unused;
    if (sem_wait(&first_selected))
        abort();
    second = nili_env("SECOND");
    if (sem_post(&second_finished))
        abort();
    return NULL;
}

void replay_show(void) {
    puts(first ? first : "(missing)");
    puts(second ? second : "(missing)");
    free(first);
    free(second);
    sem_destroy(&first_selected);
    sem_destroy(&second_finished);
}
