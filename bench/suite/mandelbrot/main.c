#include <stdio.h>
#include <stdint.h>
int main(void) {
    int64_t n = 1000; double nf = 1000.0; int64_t inside = 0;
    for (int64_t py = 0; py < n; py++) {
        double ci = 2.0 * (double)py / nf - 1.0;
        for (int64_t px = 0; px < n; px++) {
            double cr = 2.0 * (double)px / nf - 1.5, zr = 0.0, zi = 0.0;
            int64_t i = 0;
            while (i < 200 && zr * zr + zi * zi <= 4.0) {
                double t = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = t;
                i++;
            }
            if (i == 200) inside++;
        }
    }
    printf("inside=%lld\n", (long long)inside);
    return 0;
}
