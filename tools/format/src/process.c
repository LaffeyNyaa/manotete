#include "manotete/tools/format/process.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#define strncasecmp _strnicmp
#else
#include <fcntl.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#define mano_strdup strdup
#endif

static bool path_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0;
}

#ifdef _WIN32
// Windows executable lookup follows PATHEXT-like extensions only; an
// extensionless file such as Node.js's shell-script `npx` is not runnable.
static const char *const MANO_TOOL_SUFFIXES[] = {".exe", ".cmd", ".bat",
                                                 ".com"};
#else
static const char *const MANO_TOOL_SUFFIXES[] = {""};
#endif

static bool suffix_matches(const char *path, const char *suffix) {
    size_t size = strlen(path);
    size_t suffix_size = strlen(suffix);

    return size >= suffix_size &&
           strncasecmp(path + size - suffix_size, suffix, suffix_size) == 0;
}

static char *join_path(const char *directory, const char *tool,
                       const char *suffix) {
    size_t size = strlen(directory) + 1U + strlen(tool) + strlen(suffix) + 1U;
    char *joined = malloc(size);

    if (!joined) {
        return NULL;
    }

#ifdef _WIN32
    snprintf(joined, size, "%s\\%s%s", directory, tool, suffix);
#else
    snprintf(joined, size, "%s/%s%s", directory, tool, suffix);
#endif

    return joined;
}

mano_status_t mano_process_resolve(const char *tool, char **out_path) {
    *out_path = NULL;

    if (strchr(tool, '/') != NULL || strchr(tool, '\\') != NULL) {
        if (!path_exists(tool)) {
            return MANO_ERROR_NOT_FOUND;
        }

        char *copy = mano_strdup(tool);

        if (!copy) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        *out_path = copy;
        return MANO_OK;
    }

    const char *search = getenv("PATH");

    if (!search) {
        return MANO_ERROR_NOT_FOUND;
    }

    char *search_copy = mano_strdup(search);

    if (!search_copy) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    const size_t suffix_count = sizeof(MANO_TOOL_SUFFIXES) / sizeof(char *);
    char **candidates = malloc(suffix_count * sizeof(char *));

    if (!candidates) {
        free(search_copy);
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    char *cursor = search_copy;
    mano_status_t status = MANO_ERROR_NOT_FOUND;

    while (status == MANO_ERROR_NOT_FOUND && cursor != NULL) {
#ifdef _WIN32
        char *end = strchr(cursor, ';');
#else
        char *end = strchr(cursor, ':');
#endif

        if (end != NULL) {
            *end = '\0';
        }

        if (cursor[0] != '\0') {
            size_t built = 0;

            for (size_t index = 0; index < suffix_count; index++) {
                candidates[index] =
                    join_path(cursor, tool, MANO_TOOL_SUFFIXES[index]);

                if (!candidates[index]) {
                    status = MANO_ERROR_OUT_OF_MEMORY;
                    break;
                }

                built = index + 1U;

                if (path_exists(candidates[index])) {
                    *out_path = mano_strdup(candidates[index]);
                    status = *out_path ? MANO_OK : MANO_ERROR_OUT_OF_MEMORY;
                    break;
                }
            }

            for (size_t index = 0; index < built; index++) {
                free(candidates[index]);
            }
        }

        cursor = end != NULL ? end + 1 : NULL;
    }

    free(candidates);
    free(search_copy);
    return status;
}

// Windows argument quoting: wrap when needed and escape backslash runs that
// precede a quote or close the argument.
static void push_quoted(char **buffer, size_t *size, size_t *capacity,
                        const char *text) {
    static const char *const SPECIALS = " \t\"";

    bool quoted = text[0] == '\0' || strpbrk(text, SPECIALS) != NULL;

    if (!quoted) {
        size_t length = strlen(text);

        while (*size + length + 1U > *capacity) {
            *capacity *= 2U;
            *buffer = realloc(*buffer, *capacity);
        }

        memcpy(*buffer + *size, text, length + 1U);
        *size += length;
        return;
    }

    while (*size + 3U > *capacity) {
        *capacity *= 2U;
        *buffer = realloc(*buffer, *capacity);
    }

    (*buffer)[(*size)++] = '"';

    size_t backslashes = 0;

    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == '\\') {
            backslashes++;
            continue;
        }

        size_t escapes =
            *cursor == '"' ? backslashes * 2U + 1U : backslashes * 2U;

        while (*size + escapes + 3U > *capacity) {
            *capacity *= 2U;
            *buffer = realloc(*buffer, *capacity);
        }

        for (size_t index = 0; index < escapes; index++) {
            (*buffer)[(*size)++] = '\\';
        }

        if (*cursor == '"') {
            (*buffer)[(*size)++] = '\\';
            (*buffer)[(*size)++] = '"';
        } else {
            (*buffer)[(*size)++] = *cursor;
        }

        backslashes = 0;
    }

    while (*size + backslashes * 2U + 2U > *capacity) {
        *capacity *= 2U;
        *buffer = realloc(*buffer, *capacity);
    }

    for (size_t index = 0; index < backslashes * 2U; index++) {
        (*buffer)[(*size)++] = '\\';
    }

    (*buffer)[(*size)++] = '"';
    (*buffer)[*size] = '\0';
}

#ifdef _WIN32
static char *build_command_line(const char *const *argv, size_t argc) {
    size_t capacity = 256U;
    char *line = malloc(capacity);
    size_t size = 0;

    if (!line) {
        return NULL;
    }

    line[0] = '\0';

    bool via_cmd =
        suffix_matches(argv[0], ".cmd") || suffix_matches(argv[0], ".bat");

    // cmd.exe needs the whole command wrapped in an extra quote pair.
    if (via_cmd) {
        const char *prefix = "cmd.exe /c \"";
        strcpy(line, prefix);
        size = strlen(prefix);
    }

    push_quoted(&line, &size, &capacity, argv[0]);

    for (size_t index = 1; index < argc; index++) {
        while (size + 2U > capacity) {
            capacity *= 2U;
            line = realloc(line, capacity);
        }

        line[size++] = ' ';
        line[size] = '\0';
        push_quoted(&line, &size, &capacity, argv[index]);
    }

    if (via_cmd) {
        while (size + 2U > capacity) {
            capacity *= 2U;
            line = realloc(line, capacity);
        }

        line[size++] = '"';
        line[size] = '\0';
    }

    return line;
}
#endif

static char *read_sink(FILE *sink) {
    if (fseek(sink, 0, SEEK_SET) != 0) {
        return NULL;
    }

    size_t capacity = 4096U;
    size_t size = 0;
    char *data = malloc(capacity);

    if (!data) {
        return NULL;
    }

    while (!feof(sink) && !ferror(sink)) {
        if (size + 1U == capacity) {
            capacity *= 2U;
            char *moved = realloc(data, capacity);

            if (!moved) {
                free(data);
                return NULL;
            }

            data = moved;
        }

        size_t read = fread(data + size, 1, capacity - size - 1U, sink);
        size += read;
    }

    if (ferror(sink)) {
        free(data);
        return NULL;
    }

    data[size] = '\0';
    return data;
}

mano_status_t mano_process_run(const char *const *argv, size_t argc,
                               const char *cwd, bool capture,
                               mano_process_result_t *result) {
    result->status = MANO_OK;
    result->exit_code = -1;
    result->output = NULL;

    FILE *sink = tmpfile();

    if (!sink) {
        return MANO_ERROR_IO;
    }

#ifdef _WIN32
    char *command_line = build_command_line(argv, argc);

    if (!command_line) {
        fclose(sink);
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(sink));
    SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

    STARTUPINFOA startup;
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = handle;
    startup.hStdError = handle;

    PROCESS_INFORMATION process;
    memset(&process, 0, sizeof(process));

    // Batch files cannot be launched directly; cmd.exe runs them instead.
    const char *application = argv[0];
    size_t application_size = strlen(argv[0]);
    char *application_copy = NULL;

    if (application_size >= 4U &&
        (strncasecmp(argv[0] + application_size - 4U, ".cmd", 4U) == 0 ||
         strncasecmp(argv[0] + application_size - 4U, ".bat", 4U) == 0)) {
        char system_directory[MAX_PATH];
        GetSystemDirectoryA(system_directory, MAX_PATH);
        application_copy = malloc(strlen(system_directory) + 8U);

        if (!application_copy) {
            free(command_line);
            fclose(sink);
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        sprintf(application_copy, "%s\\cmd.exe", system_directory);
        application = application_copy;
    }

    BOOL launched = CreateProcessA(application, command_line, NULL, NULL, TRUE,
                                   0, NULL, cwd, &startup, &process);

    free(application_copy);
    free(command_line);

    if (!launched) {
        fclose(sink);
        return MANO_ERROR_IO;
    }

    WaitForSingleObject(process.hProcess, INFINITE);

    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    result->exit_code = (int)code;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#else
    (void)argc;
    fflush(NULL);
    pid_t pid = fork();

    if (pid < 0) {
        fclose(sink);
        return MANO_ERROR_IO;
    }

    if (pid == 0) {
        if (cwd != NULL && chdir(cwd) != 0) {
            _exit(127);
        }

        dup2(fileno(sink), STDOUT_FILENO);
        dup2(fileno(sink), STDERR_FILENO);
        int null_input = open("/dev/null", O_RDONLY);
        dup2(null_input, STDIN_FILENO);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }

    int wait_status = 0;
    waitpid(pid, &wait_status, 0);
    result->exit_code = WIFEXITED(wait_status) ? WEXITSTATUS(wait_status) : -1;
#endif

    if (capture) {
        result->output = read_sink(sink);

        if (!result->output) {
            result->status = MANO_ERROR_IO;
        }
    }

    fclose(sink);
    return result->status;
}
