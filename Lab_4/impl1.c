#include "contracts.h"
#include <math.h>

float cos_derivative(float a, float dx)
{
    if (dx == 0.0f) {
        return NAN;
    }

    return (cosf(a + dx) - cosf(a)) / dx;
}

float pi(int k)
{
    if (k <= 0) {
        return NAN;
    }

    double sum = 0.0;
    for (int n = 0; n < k; ++n) {
        double term = 1.0 / (2.0 * n + 1.0);
        sum += (n % 2 == 0) ? term : -term;
    }

    return (float)(4.0 * sum);
}
