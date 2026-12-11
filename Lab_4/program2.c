#define _POSIX_C_SOURCE 200809L
#include "contracts.h"
#include "console.h"

#include <dlfcn.h>
#include <stddef.h>

struct Library {
    void *handle;
    CosDerivativeFunction *cos_derivative;
    PiFunction *pi;
};

static void close_library(struct Library *library)
{
    if (library->handle != NULL) {
        dlclose(library->handle);
    }
    library->handle = NULL;
    library->cos_derivative = NULL;
    library->pi = NULL;
}

static struct Library load_library(int number)
{
    struct Library library = {0};
    const char *path = number == 1 ? "./libimpl1.so" : "./libimpl2.so";

    library.handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (library.handle == NULL) {
        print_error(dlerror());
        return library;
    }

    dlerror();
    *(void **)(&library.cos_derivative) = dlsym(library.handle, "cos_derivative");
    const char *error1 = dlerror();

    dlerror();
    *(void **)(&library.pi) = dlsym(library.handle, "pi");
    const char *error2 = dlerror();

    if (error1 != NULL || error2 != NULL ||
        library.cos_derivative == NULL || library.pi == NULL) {
        print_error("Implementation library is missing a required function");
        close_library(&library);
    }

    return library;
}

int main(void)
{
    int current = 1;
    struct Library library = load_library(current);
    if (library.handle == NULL) {
        return 1;
    }

    int command, k;
    float a, dx;
    int input;

    while ((input = read_command(&command, &a, &dx, &k)) > 0) {
        switch (command) {
        case 0: {
            int next = current == 1 ? 2 : 1;
            struct Library new_library = load_library(next);

            if (new_library.handle != NULL) {
                close_library(&library);
                library = new_library;
                current = next;
                print_message(current == 1 ? "Implementation 1" : "Implementation 2");
            }
            break;
        }
        case 1:
            print_float(library.cos_derivative(a, dx));
            break;
        case 2:
            print_float(library.pi(k));
            break;
        }
    }

    close_library(&library);
    return input < 0;
}
