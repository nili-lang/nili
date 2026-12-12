// mkstemps and fdopen are not in plain c, glibc hides them without this
#define _DEFAULT_SOURCE

#include <nili/platform.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <windows.h>

// output keeps its bytes like on linux, and the console shows utf-8. file names are utf-8 through the
// manifest in win/ that is built into nili.exe
void platform_init(void) {
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
}

// the c compiler of an msys2 clang64 shell, it knows where the crt and the windows libraries live.
// programs get the 8 MB stack they have on linux, windows gives 1 MB
static const char *const link_command[] = {"clang", "-O2", "-Wl,--stack,8388608", "-lshell32"};
// a program needs it to be started by name
static const char exe_suffix[] = ".exe";

bool platform_is_separator(char c) {
    return c == '/' || c == '\\';
}

// _spawnvp glues the arguments together with spaces, so each is quoted the way windows splits them again
static char *quote_arg(const char *arg) {
    size_t length = strlen(arg);
    char *quoted = malloc(length * 2 + 3);
    if (!quoted)
        return NULL;
    size_t at = 0;
    quoted[at++] = '"';
    for (size_t i = 0;; i++) {
        size_t backslashes = 0;
        while (arg[i] == '\\') {
            backslashes++;
            i++;
        }
        // backslashes are doubled only in front of a quote or the closing quote
        size_t copies = arg[i] == '"' || arg[i] == '\0' ? backslashes * 2 : backslashes;
        for (size_t k = 0; k < copies; k++)
            quoted[at++] = '\\';
        if (arg[i] == '\0')
            break;
        if (arg[i] == '"')
            quoted[at++] = '\\';
        quoted[at++] = arg[i];
    }
    quoted[at++] = '"';
    quoted[at] = '\0';
    return quoted;
}

int platform_run(const char **argv) {
    size_t count = 0;
    while (argv[count])
        count++;
    char **quoted = calloc(count + 1, sizeof(char *));
    bool ok = quoted != NULL;
    for (size_t i = 0; ok && i < count; i++)
        ok = (quoted[i] = quote_arg(argv[i])) != NULL;
    intptr_t status = -1;
    if (!ok)
        fprintf(stderr, "out of memory\n");
    else if ((status = _spawnvp(_P_WAIT, argv[0], (const char *const *)quoted)) < 0)
        perror(argv[0]);
    for (size_t i = 0; quoted && i < count; i++)
        free(quoted[i]);
    free(quoted);
    return status == 0 ? 0 : 1;
}

// a new file nobody else has, x makes fopen fail when the name is taken
FILE *platform_create_new(char *path, size_t length, const char *dir, const char *suffix) {
    static unsigned counter;
    unsigned seed = (unsigned)time(NULL) ^ (unsigned)clock() ^ (unsigned)(uintptr_t)&counter;
    for (int tries = 0; tries < 100; tries++) {
        snprintf(path, length, "%s/nili-%08x%s", dir, seed + 2654435761u * ++counter, suffix);
        FILE *file = fopen(path, "wbx");
        if (file)
            return file;
    }
    return NULL;
}

const char *platform_temp_dir(void) {
    const char *dir = getenv("TEMP");
    if (!dir || !*dir)
        dir = getenv("TMP");
    return dir && *dir ? dir : ".";
}

// a console shows colors once it is asked to read escape codes
bool platform_color_terminal(void) {
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode;
    return _isatty(_fileno(stderr)) && GetConsoleMode(handle, &mode) &&
           SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

const char *const *platform_link_command(size_t *count) {
    *count = sizeof(link_command) / sizeof(link_command[0]);
    return link_command;
}

const char *platform_exe_suffix(void) {
    return exe_suffix;
}
#else
#include <sys/wait.h>
#include <unistd.h>

void platform_init(void) {
}

// cc knows where the crt files and libc live
static const char *const link_command[] = {"cc", "-O2", "-lm"};
static const char exe_suffix[] = "";

bool platform_is_separator(char c) {
    return c == '/';
}

int platform_run(const char **argv) {
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        perror(argv[0]);
        _exit(127);
    }
    int status;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
}

// mkstemps also makes the file readable only by its owner
FILE *platform_create_new(char *path, size_t length, const char *dir, const char *suffix) {
    snprintf(path, length, "%s/nili-XXXXXXXX%s", dir, suffix);
    int fd = mkstemps(path, (int)strlen(suffix));
    return fd < 0 ? NULL : fdopen(fd, "wb");
}

const char *platform_temp_dir(void) {
    const char *dir = getenv("TMPDIR");
    return dir && *dir ? dir : "/tmp";
}

bool platform_color_terminal(void) {
    return isatty(STDERR_FILENO);
}

const char *const *platform_link_command(size_t *count) {
    *count = sizeof(link_command) / sizeof(link_command[0]);
    return link_command;
}

const char *platform_exe_suffix(void) {
    return exe_suffix;
}
#endif
