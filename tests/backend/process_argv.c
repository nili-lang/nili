#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

_Static_assert(sizeof(posix_spawn_file_actions_t) <= 10 * sizeof(uint64_t), "spawn actions size");
_Static_assert(_Alignof(posix_spawn_file_actions_t) <= _Alignof(uint64_t), "spawn actions alignment");

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "signal")) {
        raise(SIGTERM);
        return 98;
    }
    if (argc == 2 && !strcmp(argv[1], "unlink-capture")) {
        char path[4096];
        ssize_t length = readlink("/proc/self/fd/1", path, sizeof(path) - 1);
        if (length < 0)
            return 99;
        path[length] = '\0';
        return unlink(path) == 0 ? 0 : 99;
    }
    char line[128];
    if (!fgets(line, sizeof(line), stdin))
        return 97;
    fputs(line, stdout);
    for (int i = 1; i < argc; ++i)
        printf("[%s]\n", argv[i]);
    fputs("child stderr\n", stderr);
    return 7;
}
