#include "contracts.h"
#include <math.h>

float cos_derivative(float a, float dx)
{
    if (dx == 0.0f) {
        return NAN;
    }

    return (cosf(a + dx) - cosf(a - dx)) / (2.0f * dx);
}

float pi(int k)
{
    if (k <= 0) {
        return NAN;
    }

    double product = 1.0;
    for (int n = 1; n <= k; ++n) {
        double numerator = 4.0 * n * n;
        double denominator = numerator - 1.0;
        product *= numerator / denominator;
    }

    return (float)(2.0 * product);
}
