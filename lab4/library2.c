#include <math.h>
#include "contracts.h"

float sin_integral(float a, float b, float e) {
    double result = 0.0;
    double x = a;

    if (!isfinite(a) || !isfinite(b) || !isfinite(e) || a > b || e <= 0) {
        return NAN;
    }
    while (x < b) {
        double right = fmin(x + e, b);

        if (right == x) {
            return NAN;
        }
        result += (sin(x) + sin(right)) * (right - x) / 2.0;
        x = right;
    }
    return (float)result;
}

int gcd(int a, int b) {
    if (a <= 0 || b <= 0) {
        return 0;
    }
    for (int divisor = a < b ? a : b; divisor > 0; divisor--) {
        if (a % divisor == 0 && b % divisor == 0) {
            return divisor;
        }
    }
    return 0;
}
