#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <pthread.h>
#include <string>
#include <time.h>
#include <vector>

struct Matrix {
    int n, m;
    std::vector<int> data;
};

bool getInput(int& k, int& w, Matrix& matrix) {
    std::cout << "Enter k, w:\n";
    if (!(std::cin >> k >> w) || k <= 0 || w <= 0 || w % 2 == 0)
        return false;
    std::cout << "Enter n, m:\n";
    if (!(std::cin >> matrix.n >> matrix.m) || matrix.n <= 0 || matrix.m <= 0)
        return false;
    matrix.data.resize(matrix.n * matrix.m);
    std::cout << "Enter matrix:\n";
    for (int& value : matrix.data)
        if (!(std::cin >> value)) return false;
    return true;
}

void filterRows(const Matrix& src, Matrix& res,
                int w, int startRow, int endRow) {
    int radius = w / 2;
    std::vector<int> window;
    window.reserve(w * w);

    for (int i = startRow; i < endRow; ++i) {
        for (int j = 0; j < src.m; ++j) {
            window.clear();

            for (int dr = -radius; dr <= radius; ++dr) {
                int row = i + dr;
                if (row < 0)        row = -row;
                if (row >= src.n)   row = 2 * (src.n - 1) - row;

                for (int dc = -radius; dc <= radius; ++dc) {
                    int col = j + dc;
                    if (col < 0)      col = -col;
                    if (col >= src.m) col = 2 * (src.m - 1) - col;

                    window.push_back(src.data[row * src.m + col]);
                }
            }

            std::sort(window.begin(), window.end());
            res.data[i * src.m + j] = window[window.size() / 2];
        }
    }
}

struct ThreadArgs {
    const Matrix* src;
    Matrix* res;
    int w, startRow, endRow;
};

void* worker(void* argument) {
    ThreadArgs* args = (ThreadArgs*)argument;
    filterRows(*args->src, *args->res, args->w, args->startRow, args->endRow);
    return nullptr;
}

Matrix applyFilter(Matrix matrix, int k, int w, int p, double& time) {
    Matrix res{matrix.n, matrix.m, std::vector<int>(matrix.data.size())};
    std::vector<pthread_t> threads(p - 1);
    std::vector<ThreadArgs> args(p);
    timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int pass = 0; pass < k; ++pass) {
        if (p == 1) {
            filterRows(matrix, res, w, 0, matrix.n);
        } else {
            int nextRow = 0;
            for (int t = 0; t < p; ++t) {
                int count = matrix.n / p + (t < matrix.n % p ? 1 : 0);
                args[t] = {&matrix, &res, w, nextRow, nextRow + count};
                nextRow += count;
            }
            for (int t = 0; t < p - 1; ++t) {
                int error = pthread_create(&threads[t], nullptr, worker, &args[t]);
                if (error != 0) {
                    std::cerr << "Failed to create thread\n";
                    std::exit(1);
                }
            }

            worker(&args[p - 1]);
            for (int t = 0; t < p - 1; ++t) {
                int error = pthread_join(threads[t], nullptr);
                if (error != 0) {
                    std::cerr << "Failed to join thread\n";
                    std::exit(1);
                }
            }
        }
        matrix.data.swap(res.data);
    }
    clock_gettime(CLOCK_MONOTONIC, &end);
    time = (end.tv_sec - start.tv_sec) * 1000.0 +
              (end.tv_nsec - start.tv_nsec) / 1000000.0;
    return matrix;
}

int main(int argc, char* argv[]) {
    try {
        if (argc != 3 || std::string(argv[1]) != "--threads") {
            std::cerr << "Usage: " << argv[0] << " --threads P\n";
            return 1;
        }
        std::string text = argv[2];
        int p = std::stoi(text);
        if (p <= 0) {
            std::cerr << "Thread count must be a positive integer\n";
            return 1;
        }
        int k, w;
        Matrix input{};
        if (!getInput(k, w, input)) {
            std::cerr << "Invalid input\n";
            return 1;
        }
        double time;
        Matrix result = applyFilter(input, k, w, p, time);
        if (input.data.size() <= 100) {
            std::cout << "\nResult:\n";
            for (int i = 0; i < input.n; ++i) {
                for (int j = 0; j < input.m; ++j)
                    std::cout << result.data[i * input.m + j] << ' ';
                std::cout << '\n';
            }
        }

        std::cout << "\nThreads: " << p << '\n';
        std::cout << "Time (ms): " << time << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
