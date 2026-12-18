#include <stdio.h>
#include <time.h>
int main() {
    const double LOGICAL_W = 400.0;
    const int ITER = 100000000;
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int i = 0; i < ITER; i++) {
        double scale = 1080.0 / LOGICAL_W;
    }
    clock_gettime(CLOCK_MONOTONIC, &end);
    long long ns = (end.tv_sec - start.tv_sec) * 1000000000LL + (end.tv_nsec - start.tv_nsec);
    printf("ns per iteration: %.2f\n", (double)ns / ITER);
    return 0;
}
