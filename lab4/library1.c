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
        result += sin(x + (right - x) / 2.0) * (right - x);
        x = right;
    }
    return (float)result;
}

int gcd(int a, int b) {
    if (a <= 0 || b <= 0) {
        return 0;
    }
    while (b != 0) {
        int remainder = a % b;

        a = b;
        b = remainder;
    }
    return a;
}
