#ifndef CONSOLE_H
#define CONSOLE_H

int read_command(int *command, float *a, float *dx, int *k);
void print_float(float value);
void print_message(const char *message);
void print_error(const char *message);

#endif
