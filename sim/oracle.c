#include <float.h>
#include <math.h>

static const double inductance_h[7] = {0.11e-6, 0.22e-6, 0.39e-6, 0.59e-6, 1.25e-6, 2.5e-6, 5.0e-6};
static const double capacitance_f[7] = {10e-12, 20e-12, 40e-12, 80e-12, 160e-12, 320e-12, 640e-12};

/* q=|Z-50|^2/Re(Z) is monotonic in SWR, avoiding square roots per candidate. */
static double evaluate(double r, double x, double xl, double wc, int z, int input_z)
{
    double rr = r, xx = x;
    if (z == input_z) {
        double den, g, b, d;
        xx += xl;
        den = rr * rr + xx * xx;
        g = rr / den;
        b = -xx / den + wc;
        d = g * g + b * b;
        if (!(d > 0.0) || !isfinite(d)) return DBL_MAX;
        rr = g / d;
        xx = -b / d;
    } else {
        double den = rr * rr + xx * xx;
        double g = rr / den;
        double b = -xx / den + wc;
        double d = g * g + b * b;
        if (!(d > 0.0) || !isfinite(d)) return DBL_MAX;
        rr = g / d;
        xx = -b / d + xl;
    }
    if (!(rr > 0.0) || !isfinite(rr) || !isfinite(xx)) return DBL_MAX;
    {
        double a = rr - 50.0;
        double q = (a * a + xx * xx) / rr;
        return isfinite(q) ? q : DBL_MAX;
    }
}

static double objective_to_swr(double q)
{
    // Rationalize (1+rho)/(1-rho) to avoid subtracting nearly equal values.
    if (q == DBL_MAX) return DBL_MAX;
    double sum = sqrt(q + 200.0) + sqrt(q);
    return sum * sum / 200.0;
}

void grade(double khz, double r, double x, int input_z, int max_l, int max_c, double out[8])
{
    double omega = 2.0 * 3.14159265358979323846264338327950288 * (khz * 1000.0);
    double xl[128], wc[128];
    double best = DBL_MAX, restricted = DBL_MAX;
    int bl=0, bc=0, bz=0, rl=0, rc=0, rz=0, lm, cm, z;
    int ml = max_l < 0 ? -1 : (max_l > 127 ? 127 : max_l);
    int mc = max_c < 0 ? -1 : (max_c > 127 ? 127 : max_c);
    if (!(r > 0.0) || !isfinite(r) || !isfinite(x) || !isfinite(khz) || khz <= 0.0 || !isfinite(omega)) {
        for (lm=0; lm<8; ++lm) out[lm]=DBL_MAX;
        return;
    }
    xl[0] = 0.0; wc[0] = 0.0;
    for (lm=1; lm<128; ++lm) {
        int bit = 0, rest = lm;
        while ((rest & 1) == 0) { ++bit; rest >>= 1; }
        xl[lm] = xl[lm & (lm - 1)] + omega * inductance_h[bit];
        wc[lm] = wc[lm & (lm - 1)] + omega * capacitance_f[bit];
    }
    for (lm=0; lm<128; ++lm) for (cm=0; cm<128; ++cm) for (z=0; z<2; ++z) {
        double q = evaluate(r, x, xl[lm], wc[cm], z, input_z);
        if (q < best) { best=q; bl=lm; bc=cm; bz=z; }
        if (lm <= ml && cm <= mc && q < restricted) { restricted=q; rl=lm; rc=cm; rz=z; }
    }
    out[0]=objective_to_swr(best); out[1]=(double)bl; out[2]=(double)bc; out[3]=(double)bz;
    out[4]=objective_to_swr(restricted); out[5]=(double)rl; out[6]=(double)rc; out[7]=(double)rz;
}
