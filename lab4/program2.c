#include <windows.h>
#include <math.h>
#include <stdio.h>
#include "contracts.h"

static HMODULE load_library(int number, IntegralFunction *integral,
                            GcdFunction *divisor) {
    const char *path = number == 1 ? ".\\library1.dll" : ".\\library2.dll";
    HMODULE library = LoadLibraryA(path);

    if (library == NULL) {
        fprintf(stderr, "Cannot load %s, error %lu\n", path, GetLastError());
        return NULL;
    }
    union {
        FARPROC address;
        IntegralFunction integral;
        GcdFunction divisor;
    } symbol;

    symbol.address = GetProcAddress(library, "sin_integral");
    IntegralFunction next_integral = symbol.integral;

    symbol.address = GetProcAddress(library, "gcd");
    GcdFunction next_divisor = symbol.divisor;

    if (next_integral == NULL || next_divisor == NULL) {
        fprintf(stderr, "Cannot find contract functions in %s\n", path);
        FreeLibrary(library);
        return NULL;
    }
    *integral = next_integral;
    *divisor = next_divisor;
    return library;
}

int main(void) {
    IntegralFunction integral;
    GcdFunction divisor;
    int current = 1;
    int command;
    int exit_code = 0;
    HMODULE library = load_library(current, &integral, &divisor);

    if (library == NULL) {
        return 1;
    }
    puts("0: switch library; 1 a b e: sin integral; 2 a b: gcd");
    puts("Ctrl+Z and Enter: exit");
    puts("Library 1");
    while (scanf("%d", &command) == 1) {
        if (command == 0) {
            HMODULE next = load_library(3 - current, &integral, &divisor);

            if (next != NULL) {
                FreeLibrary(library);
                library = next;
                current = 3 - current;
                printf("Library %d\n", current);
            }
        } else if (command == 1) {
            float a, b, e;

            if (scanf("%f %f %f", &a, &b, &e) != 3) {
                fputs("Invalid input\n", stderr);
                exit_code = 1;
                break;
            }
            float result = integral(a, b, e);

            if (isfinite(result)) {
                printf("%.6f\n", result);
            } else {
                puts("Expected finite a <= b and e > 0; step must advance x");
            }
        } else if (command == 2) {
            int a, b;

            if (scanf("%d %d", &a, &b) != 2) {
                fputs("Invalid input\n", stderr);
                exit_code = 1;
                break;
            }
            int result = divisor(a, b);

            if (result > 0) {
                printf("%d\n", result);
            } else {
                puts("Expected positive integers");
            }
        } else {
            puts("Unknown command");
        }
    }
    if (exit_code == 0 && !feof(stdin)) {
        fputs("Invalid input\n", stderr);
        exit_code = 1;
    }
    FreeLibrary(library);
    return exit_code;
}
