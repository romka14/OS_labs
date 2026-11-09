#ifndef IPC_H
#define IPC_H

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

#define CHUNK_SIZE 4096
#define PATH_SIZE 32768

enum {
    REQUEST_DATA = 1,
    REQUEST_STOP,
    STATUS_READY,
    STATUS_MORE,
    STATUS_OK,
    STATUS_INVALID,
    STATUS_DIV_ZERO,
    STATUS_SYSTEM_ERROR,
    STATUS_STOPPED
};

typedef struct {
    DWORD request;
    DWORD length;
    DWORD line_end;
    DWORD status;
    DWORD error;
    char filename[PATH_SIZE];
    char data[CHUNK_SIZE];
} Shared;

static inline int write_all(HANDLE handle, const char *data, DWORD length) {
    while (length > 0) {
        DWORD written;

        if (!WriteFile(handle, data, length, &written, NULL)) {
            return 0;
        }
        if (written == 0) {
            SetLastError(ERROR_WRITE_FAULT);
            return 0;
        }
        data += written;
        length -= written;
    }
    return 1;
}

static inline void print_text(HANDLE handle, const char *text) {
    write_all(handle, text, (DWORD)strlen(text));
}

static inline void print_error(const char *operation, DWORD error) {
    char buffer[256];

    snprintf(buffer, sizeof(buffer), "%s failed, error code %lu\n",
             operation, (unsigned long)error);
    print_text(GetStdHandle(STD_ERROR_HANDLE), buffer);
}

#endif
