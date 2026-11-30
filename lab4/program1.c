#include <math.h>
#include <stdio.h>
#include "contracts.h"

int main(void) {
    int command;

    puts("1 a b e: sin integral; 2 a b: gcd; Ctrl+Z and Enter: exit");
    while (scanf("%d", &command) == 1) {
        if (command == 1) {
            float a, b, e;

            if (scanf("%f %f %f", &a, &b, &e) != 3) {
                fputs("Invalid input\n", stderr);
                return 1;
            }
            float result = sin_integral(a, b, e);

            if (isfinite(result)) {
                printf("%.6f\n", result);
            } else {
                puts("Expected finite a <= b and e > 0; step must advance x");
            }
        } else if (command == 2) {
            int a, b;

            if (scanf("%d %d", &a, &b) != 2) {
                fputs("Invalid input\n", stderr);
                return 1;
            }
            int result = gcd(a, b);

            if (result > 0) {
                printf("%d\n", result);
            } else {
                puts("Expected positive integers");
            }
        } else {
            puts("Unknown command");
        }
    }
    if (!feof(stdin)) {
        fputs("Invalid input\n", stderr);
        return 1;
    }
    return 0;
}
