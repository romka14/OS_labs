#include "ipc.h"

static int read_chunk(HANDLE input, char *buffer, DWORD capacity,
                      DWORD *length, DWORD *line_end, int *eof) {
    *length = 0;
    *line_end = 0;
    while (*length < capacity) {
        char symbol;
        DWORD count;

        if (!ReadFile(input, &symbol, 1, &count, NULL)) {
            if (GetLastError() != ERROR_BROKEN_PIPE &&
                GetLastError() != ERROR_HANDLE_EOF) {
                return 0;
            }
            count = 0;
        }
        if (count == 0 || symbol == 0x1A) {
            *eof = 1;
            *line_end = 1;
            return 1;
        }
        if (symbol == '\n') {
            *line_end = 1;
            return 1;
        }
        buffer[*length] = symbol;
        (*length)++;
    }
    return 1;
}

static int await_response(HANDLE response, HANDLE child) {
    HANDLE handles[] = {response, child};
    DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);

    if (result == WAIT_OBJECT_0) {
        return 1;
    }
    if (result == WAIT_OBJECT_0 + 1) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "Child terminated unexpectedly\n");
    } else {
        print_error("WaitForMultipleObjects", GetLastError());
    }
    return 0;
}

int main(void) {
    SECURITY_ATTRIBUTES attributes = {sizeof(attributes), NULL, TRUE};
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE mapping = NULL;
    HANDLE request = NULL;
    HANDLE response = NULL;
    HANDLE parent = NULL;
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    Shared *shared = NULL;
    PROCESS_INFORMATION process = {0};
    STARTUPINFOA startup = {0};
    char filename[PATH_SIZE];
    char child_path[PATH_SIZE];
    char temp_path[MAX_PATH];
    char temp_name[MAX_PATH];
    char command[256];
    DWORD length;
    DWORD line_end;
    DWORD error;
    DWORD child_exit;
    int eof = 0;
    int pending = 0;
    int exit_code = 1;

    print_text(output, "Enter file name: ");
    if (!read_chunk(input, filename, sizeof(filename) - 1,
                    &length, &line_end, &eof)) {
        print_error("ReadFile", GetLastError());
        goto cleanup;
    }
    if (!line_end) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "File name is too long\n");
        goto cleanup;
    }
    filename[length] = '\0';
    if (memchr(filename, '\0', length) != NULL) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "Invalid file name\n");
        goto cleanup;
    }
    if (length > 0 && filename[length - 1] == '\r') {
        filename[--length] = '\0';
    }
    if (length == 0) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "File name is empty\n");
        goto cleanup;
    }
    length = GetTempPathA(sizeof(temp_path), temp_path);
    if (length == 0 || length >= sizeof(temp_path)) {
        print_error("GetTempPath", GetLastError());
        goto cleanup;
    }
    if (!GetTempFileNameA(temp_path, "os3", 0, temp_name)) {
        print_error("GetTempFileName", GetLastError());
        goto cleanup;
    }
    file = CreateFileA(temp_name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY |
                       FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        DeleteFileA(temp_name);
        print_error("CreateFile mapping", error);
        goto cleanup;
    }
    mapping = CreateFileMappingA(file, &attributes, PAGE_READWRITE,
                                 0, sizeof(Shared), NULL);
    if (mapping == NULL) {
        print_error("CreateFileMapping", GetLastError());
        goto cleanup;
    }
    shared = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    if (shared == NULL) {
        print_error("MapViewOfFile", GetLastError());
        goto cleanup;
    }
    ZeroMemory(shared, sizeof(*shared));
    memcpy(shared->filename, filename, strlen(filename) + 1);
    request = CreateEventA(&attributes, FALSE, FALSE, NULL);
    if (request == NULL) {
        print_error("CreateEvent request", GetLastError());
        goto cleanup;
    }
    response = CreateEventA(&attributes, FALSE, FALSE, NULL);
    if (response == NULL) {
        print_error("CreateEvent response", GetLastError());
        goto cleanup;
    }
    parent = OpenProcess(SYNCHRONIZE, TRUE, GetCurrentProcessId());
    if (parent == NULL) {
        print_error("OpenProcess", GetLastError());
        goto cleanup;
    }
    length = GetModuleFileNameA(NULL, child_path, sizeof(child_path));
    if (length == 0 || length >= sizeof(child_path)) {
        print_error("GetModuleFileName", GetLastError());
        goto cleanup;
    }
    char *separator = strrchr(child_path, '\\');

    if (separator == NULL || (size_t)(separator - child_path) + 10 >= sizeof(child_path)) {
        print_text(GetStdHandle(STD_ERROR_HANDLE), "Invalid executable path\n");
        goto cleanup;
    }
    strcpy(separator + 1, "child.exe");
    snprintf(command, sizeof(command), "child.exe %llu %llu %llu %llu",
             (unsigned long long)(uintptr_t)mapping,
             (unsigned long long)(uintptr_t)request,
             (unsigned long long)(uintptr_t)response,
             (unsigned long long)(uintptr_t)parent);
    startup.cb = sizeof(startup);
    if (!CreateProcessA(child_path, command, NULL, NULL, TRUE, 0,
                        NULL, NULL, &startup, &process)) {
        print_error("CreateProcess", GetLastError());
        goto cleanup;
    }
    if (!await_response(response, process.hProcess)) {
        goto cleanup;
    }
    if (shared->status != STATUS_READY) {
        print_error("Child initialization", shared->error);
        goto cleanup;
    }
    print_text(output, "Enter numbers (Ctrl+Z to finish):\n");
    while (!eof) {
        if (!read_chunk(input, shared->data, CHUNK_SIZE,
                        &length, &line_end, &eof)) {
            print_error("ReadFile", GetLastError());
            goto cleanup;
        }
        if (eof && length == 0 && !pending) {
            break;
        }
        shared->request = REQUEST_DATA;
        shared->length = length;
        shared->line_end = line_end;
        pending = 1;
        if (!SetEvent(request)) {
            print_error("SetEvent", GetLastError());
            goto cleanup;
        }
        if (!await_response(response, process.hProcess)) {
            goto cleanup;
        }
        if (shared->status == STATUS_DIV_ZERO) {
            print_text(output, "Division by zero. Terminating.\n");
            exit_code = 0;
            goto cleanup;
        }
        if (shared->status == STATUS_SYSTEM_ERROR) {
            print_error("Child processing", shared->error);
            goto cleanup;
        }
        if (shared->status == STATUS_INVALID) {
            print_text(output, "Invalid input, expected integers\n");
        }
        if (line_end) {
            pending = 0;
        }
    }
    shared->request = REQUEST_STOP;
    if (!SetEvent(request)) {
        print_error("SetEvent", GetLastError());
        goto cleanup;
    }
    if (!await_response(response, process.hProcess)) {
        goto cleanup;
    }
    if (shared->status != STATUS_STOPPED) {
        print_error("Child shutdown", shared->error);
        goto cleanup;
    }
    exit_code = 0;

cleanup:
    if (process.hProcess != NULL) {
        if (exit_code != 0 && shared != NULL && request != NULL) {
            shared->request = REQUEST_STOP;
            if (!SetEvent(request)) {
                print_error("SetEvent cleanup", GetLastError());
            }
        }
        if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_FAILED) {
            print_error("WaitForSingleObject", GetLastError());
            exit_code = 1;
        } else if (!GetExitCodeProcess(process.hProcess, &child_exit)) {
            print_error("GetExitCodeProcess", GetLastError());
            exit_code = 1;
        } else if (child_exit != 0) {
            exit_code = 1;
        }
    }
    if (shared != NULL && !UnmapViewOfFile(shared)) {
        print_error("UnmapViewOfFile", GetLastError());
        exit_code = 1;
    }
    HANDLE handles[] = {process.hThread, process.hProcess, parent,
                        response, request, mapping};

    for (size_t i = 0; i < sizeof(handles) / sizeof(handles[0]); i++) {
        if (handles[i] != NULL && !CloseHandle(handles[i])) {
            print_error("CloseHandle", GetLastError());
            exit_code = 1;
        }
    }
    if (file != INVALID_HANDLE_VALUE && !CloseHandle(file)) {
        print_error("CloseHandle mapping file", GetLastError());
        exit_code = 1;
    }
    return exit_code;
}
