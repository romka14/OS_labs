#include "ipc.h"

static int parse_int(const char *text, int *value) {
    char *end;
    long number;

    errno = 0;
    number = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        number < INT_MIN || number > INT_MAX) {
        return 0;
    }
    *value = (int)number;
    return 1;
}

static DWORD divide_line(char *line, int *result) {
    char *token = strtok(line, " \t\r");
    int divisor;

    if (token == NULL || !parse_int(token, result)) {
        return STATUS_INVALID;
    }
    while ((token = strtok(NULL, " \t\r")) != NULL) {
        if (!parse_int(token, &divisor)) {
            return STATUS_INVALID;
        }
        if (divisor == 0) {
            return STATUS_DIV_ZERO;
        }
        if (*result == INT_MIN && divisor == -1) {
            return STATUS_INVALID;
        }
        *result /= divisor;
    }
    return STATUS_OK;
}

static int parse_handle(const char *text, HANDLE *handle) {
    char *end;
    unsigned long long value;

    errno = 0;
    value = strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value == 0 || value > UINTPTR_MAX || text[0] == '-') {
        return 0;
    }
    *handle = (HANDLE)(uintptr_t)value;
    return 1;
}

int main(int argc, char **argv) {
    HANDLE mapping = NULL;
    HANDLE request = NULL;
    HANDLE response = NULL;
    HANDLE parent = NULL;
    HANDLE output = INVALID_HANDLE_VALUE;
    HANDLE waits[2];
    Shared *shared = NULL;
    char *line = NULL;
    size_t used = 0;
    size_t capacity = 0;
    int exit_code = 1;

    if (argc != 5 || !parse_handle(argv[1], &mapping) ||
        !parse_handle(argv[2], &request) ||
        !parse_handle(argv[3], &response) ||
        !parse_handle(argv[4], &parent)) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "Invalid IPC handles\n");
        return 1;
    }
    shared = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    if (shared == NULL) {
        print_error("MapViewOfFile", GetLastError());
        goto cleanup;
    }
    output = CreateFileA(shared->filename, GENERIC_WRITE, FILE_SHARE_READ,
                         NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (output == INVALID_HANDLE_VALUE) {
        shared->status = STATUS_SYSTEM_ERROR;
        shared->error = GetLastError();
        SetEvent(response);
        goto cleanup;
    }
    shared->status = STATUS_READY;
    if (!SetEvent(response)) {
        print_error("SetEvent", GetLastError());
        goto cleanup;
    }
    waits[0] = request;
    waits[1] = parent;

    for (;;) {
        DWORD wait_result = WaitForMultipleObjects(2, waits, FALSE, INFINITE);

        if (wait_result == WAIT_OBJECT_0 + 1) {
            break;
        }
        if (wait_result != WAIT_OBJECT_0) {
            print_error("WaitForMultipleObjects", GetLastError());
            break;
        }
        if (shared->request == REQUEST_STOP) {
            if (!CloseHandle(output)) {
                shared->status = STATUS_SYSTEM_ERROR;
                shared->error = GetLastError();
            } else {
                shared->status = STATUS_STOPPED;
                exit_code = 0;
            }
            output = INVALID_HANDLE_VALUE;
            if (!SetEvent(response)) {
                print_error("SetEvent", GetLastError());
                exit_code = 1;
            }
            break;
        }
        if (shared->request != REQUEST_DATA || shared->length > CHUNK_SIZE ||
            used > SIZE_MAX - shared->length - 1) {
            shared->status = STATUS_SYSTEM_ERROR;
            shared->error = ERROR_INVALID_DATA;
        } else {
            size_t required = used + shared->length + 1;

            if (required > capacity) {
                size_t new_capacity = required;
                char *new_line;

                if (required <= SIZE_MAX / 2) {
                    new_capacity = required * 2;
                }
                new_line = realloc(line, new_capacity);
                if (new_line == NULL) {
                    shared->status = STATUS_SYSTEM_ERROR;
                    shared->error = ERROR_NOT_ENOUGH_MEMORY;
                    goto respond;
                }
                line = new_line;
                capacity = new_capacity;
            }
            memcpy(line + used, shared->data, shared->length);
            used += shared->length;
            line[used] = '\0';
            shared->status = STATUS_MORE;
            if (shared->line_end) {
                int result;

                if (memchr(line, '\0', used) != NULL) {
                    shared->status = STATUS_INVALID;
                } else {
                    shared->status = divide_line(line, &result);
                }
                if (shared->status == STATUS_OK) {
                    char buffer[32];
                    int length = snprintf(buffer, sizeof(buffer), "%d\n", result);

                    if (!write_all(output, buffer, (DWORD)length)) {
                        shared->status = STATUS_SYSTEM_ERROR;
                        shared->error = GetLastError();
                    }
                }
                used = 0;
            }
        }

respond:
        if (!SetEvent(response)) {
            print_error("SetEvent", GetLastError());
            break;
        }
        if (shared->status == STATUS_DIV_ZERO) {
            exit_code = 0;
            break;
        }
        if (shared->status == STATUS_SYSTEM_ERROR) {
            break;
        }
    }

cleanup:
    free(line);
    if (output != INVALID_HANDLE_VALUE && !CloseHandle(output)) {
        print_error("CloseHandle output", GetLastError());
        exit_code = 1;
    }
    if (shared != NULL && !UnmapViewOfFile(shared)) {
        print_error("UnmapViewOfFile", GetLastError());
        exit_code = 1;
    }
    HANDLE handles[] = {mapping, request, response, parent};

    for (size_t i = 0; i < sizeof(handles) / sizeof(handles[0]); i++) {
        if (handles[i] != NULL && !CloseHandle(handles[i])) {
            print_error("CloseHandle", GetLastError());
            exit_code = 1;
        }
    }
    return exit_code;
}
