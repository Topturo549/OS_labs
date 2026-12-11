#ifndef CONTRACTS_H
#define CONTRACTS_H

typedef float CosDerivativeFunction(float a, float dx);
typedef float PiFunction(int k);

float cos_derivative(float a, float dx);
float pi(int k);

#endif
