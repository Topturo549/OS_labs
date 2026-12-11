#include "contracts.h"
#include "console.h"

int main(void)
{
    int command, k;
    float a, dx;
    int input;

    while ((input = read_command(&command, &a, &dx, &k)) > 0) {
        switch (command) {
        case 1:
            print_float(cos_derivative(a, dx));
            break;
        case 2:
            print_float(pi(k));
            break;
        case 0:
            print_error("Invalid command: switching is available only in program2");
            break;
        }
    }

    return input < 0;
}
