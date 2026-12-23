#include <stdio.h>
#include <math.h>
#include <stdlib.h>
typedef struct { double x, y, z, vx, vy, vz, mass; } Body;
typedef struct { Body *d; size_t len; } Bodies;

static double energy(const Bodies *bs) {
    const Body *b = bs->d; size_t n = bs->len;
    double e = 0.0;
    for (size_t i = 0; i < n; i++) {
        e += 0.5 * b[i].mass * (b[i].vx * b[i].vx + b[i].vy * b[i].vy + b[i].vz * b[i].vz);
        for (size_t j = i + 1; j < n; j++) {
            double dx = b[i].x - b[j].x, dy = b[i].y - b[j].y, dz = b[i].z - b[j].z;
            e -= b[i].mass * b[j].mass / sqrt(dx * dx + dy * dy + dz * dz);
        }
    }
    return e;
}
static void advance(Bodies *bs, double dt) {
    Body *b = bs->d; size_t n = bs->len;
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            double dx = b[i].x - b[j].x, dy = b[i].y - b[j].y, dz = b[i].z - b[j].z;
            double d2 = dx * dx + dy * dy + dz * dz;
            double mag = dt / (d2 * sqrt(d2));
            double mj = b[j].mass, mi = b[i].mass;
            b[i].vx -= dx * mj * mag; b[i].vy -= dy * mj * mag; b[i].vz -= dz * mj * mag;
            b[j].vx += dx * mi * mag; b[j].vy += dy * mi * mag; b[j].vz += dz * mi * mag;
        }
    }
    for (size_t i = 0; i < n; i++) {
        b[i].x += dt * b[i].vx; b[i].y += dt * b[i].vy; b[i].z += dt * b[i].vz;
    }
}
int main(void) {
    double pi = 3.141592653589793, solar = 4.0 * pi * pi, dpy = 365.24;
    Body init[5] = {
        {0, 0, 0, 0, 0, 0, solar},
        {4.84143144246472090e+00, -1.16032004402742839e+00, -1.03622044471123109e-01,
         1.66007664274403694e-03 * dpy, 7.69901118419740425e-03 * dpy, -6.90460016972063023e-05 * dpy, 9.54791938424326609e-04 * solar},
        {8.34336671824457987e+00, 4.12479856412430479e+00, -4.03523417114321381e-01,
         -2.76742510726862411e-03 * dpy, 4.99852801234917238e-03 * dpy, 2.30417297573763929e-05 * dpy, 2.85885980666130812e-04 * solar},
        {1.28943695621391310e+01, -1.51111514016986312e+01, -2.23307578892655734e-01,
         2.96460137564761618e-03 * dpy, 2.37847173959480950e-03 * dpy, -2.96589568540237556e-05 * dpy, 4.36624404335156298e-05 * solar},
        {1.53796971148509165e+01, -2.59193146099879641e+01, 1.79258772950371181e-01,
         2.68067772490389322e-03 * dpy, 1.62824170038242295e-03 * dpy, -9.51592254519715870e-05 * dpy, 5.15138902046611451e-05 * solar}};
    Bodies bs = { malloc(sizeof init), 5 };
    for (int i = 0; i < 5; i++) bs.d[i] = init[i];
    double px = 0, py = 0, pz = 0;
    for (size_t i = 0; i < bs.len; i++) { px += bs.d[i].vx * bs.d[i].mass; py += bs.d[i].vy * bs.d[i].mass; pz += bs.d[i].vz * bs.d[i].mass; }
    bs.d[0].vx = -px / solar; bs.d[0].vy = -py / solar; bs.d[0].vz = -pz / solar;
    printf("%.9f\n", energy(&bs));
    for (int s = 0; s < 5000000; s++) advance(&bs, 0.01);
    printf("%.9f\n", energy(&bs));
    free(bs.d);
    return 0;
}
