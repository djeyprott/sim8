#pragma once
// Deterministic maths: the same bits on every compiler, standard library and CPU.
//
// The C library's exp, log, sin and the rest are not required to round the same way everywhere, and they don't:
// glibc, Microsoft's CRT (which even picks a different code path on CPUs with FMA) and libc++ differ in the last
// bit now and then, and over thousands of simulated years one such bit grows into a different history. These
// versions use only +, -, *, / and sqrt, which IEEE 754 requires to be correctly rounded, plus exact operations
// (ldexp, frexp, floor). With floating-point contraction off (see CMakeLists.txt) every platform computes the same
// result. Accuracy is within a couple of units in the last place: plenty for a simulation.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace sim8::dm {

namespace detail {
constexpr double kLn2Hi = 6.93147180369123816490e-01;   // ln 2 split so that k*kLn2Hi is exact
constexpr double kLn2Lo = 1.90821492927058770002e-10;
constexpr double kInvLn2 = 1.44269504088896338700e+00;
constexpr double kPi = 3.14159265358979311600e+00;
constexpr double kPiO2Hi = 1.57079632673412561417e+00;  // pi/2 split the same way
constexpr double kPiO2Lo = 6.07710050650619224932e-11;
constexpr double kTwoOverPi = 6.36619772367581382433e-01;
constexpr double kLn10 = 2.30258509299404568402e+00;

// Series coefficients (exact doubles of 1/n!, 1/(2k+1) and so on), evaluated in Horner form: only + and *.
constexpr double kExpC[14] = {1.0, 1.0, 0.5, 0.16666666666666666, 0.041666666666666664, 0.008333333333333333,
                              0.001388888888888889, 0.0001984126984126984, 2.48015873015873e-05, 2.7557319223985893e-06,
                              2.755731922398589e-07, 2.505210838544172e-08, 2.08767569878681e-09, 1.6059043836821613e-10};
constexpr double kSinC[10] = {1.0, -0.16666666666666666, 0.008333333333333333, -0.0001984126984126984,
                              2.7557319223985893e-06, -2.505210838544172e-08, 1.6059043836821613e-10,
                              -7.647163731819816e-13, 2.8114572543455206e-15, -8.22063524662433e-18};
constexpr double kCosC[10] = {1.0, -0.5, 0.041666666666666664, -0.001388888888888889, 2.48015873015873e-05,
                              -2.755731922398589e-07, 2.08767569878681e-09, -1.1470745597729725e-11,
                              4.779477332387385e-14, -1.5619206968586225e-16};
constexpr double kLogC[14] = {1.0, 0.3333333333333333, 0.2, 0.14285714285714285, 0.1111111111111111,
                              0.09090909090909091, 0.07692307692307693, 0.06666666666666667, 0.058823529411764705,
                              0.05263157894736842, 0.047619047619047616, 0.043478260869565216, 0.04,
                              0.037037037037037035};
constexpr double kAtanC[22] = {1.0, -0.3333333333333333, 0.2, -0.14285714285714285, 0.1111111111111111,
                               -0.09090909090909091, 0.07692307692307693, -0.06666666666666667, 0.058823529411764705,
                               -0.05263157894736842, 0.047619047619047616, -0.043478260869565216, 0.04,
                               -0.037037037037037035, 0.034482758620689655, -0.03225806451612903,
                               0.030303030303030304, -0.02857142857142857, 0.02702702702702703,
                               -0.02564102564102564, 0.024390243902439025, -0.023255813953488372};
// 2^k exactly, for normal results (-1022 <= k <= 1023), from its bit pattern
inline double pow2i(int64_t k) {
    const uint64_t bits = uint64_t(k + 1023) << 52;
    double d;
    std::memcpy(&d, &bits, sizeof d);
    return d;
}
// nearest integer (halves away from zero), without a library call
inline int64_t round_i(double t) { return int64_t(t < 0 ? t - 0.5 : t + 0.5); }
template <int N> inline double horner(const double (&c)[N], double x) {
    double y = c[N - 1];
    for (int i = N - 2; i >= 0; --i) y = y * x + c[i];
    return y;
}
}  // namespace detail

inline double exp(double x) {
    using namespace detail;
    if (x != x) return x;
    if (x > 709.78) return std::numeric_limits<double>::infinity();
    if (x < -745.2) return 0.0;
    // x = k ln2 + r, |r| <= ln2 / 2
    const int64_t ki = round_i(x * kInvLn2);
    const double k = double(ki);
    const double r = (x - k * kLn2Hi) - k * kLn2Lo;
    const double e = horner(kExpC, r);   // Taylor series, |r| < 0.35
    if (ki >= -1021 && ki <= 1023) return e * pow2i(ki);
    return std::ldexp(e, int(ki));       // far ends: subnormal or near overflow
}

inline double log(double x) {
    using namespace detail;
    if (x != x || x < 0) return std::numeric_limits<double>::quiet_NaN();
    if (x == 0) return -std::numeric_limits<double>::infinity();
    if (x == std::numeric_limits<double>::infinity()) return x;
    int e = 0;
    double m = std::frexp(x, &e);   // x = m * 2^e, m in [0.5, 1)
    if (m < 0.70710678118654752440) {
        m *= 2.0;
        --e;
    }
    // ln m = 2 atanh(s), s = (m-1)/(m+1), |s| < 0.172
    const double s = (m - 1.0) / (m + 1.0);
    const double sum = s * horner(kLogC, s * s);
    return 2.0 * sum + double(e) * kLn2Lo + double(e) * kLn2Hi;
}

inline double log10(double x) { return log(x) / detail::kLn10; }

inline double pow(double x, double y) {
    if (y == 0) return 1.0;
    if (x == 0) return y > 0 ? 0.0 : std::numeric_limits<double>::infinity();
    if (x < 0) {   // only integer powers of negative numbers have a real answer
        if (std::floor(y) != y) return std::numeric_limits<double>::quiet_NaN();
        const double r = exp(y * log(-x));
        return std::fmod(std::fabs(y), 2.0) == 1.0 ? -r : r;
    }
    return exp(y * log(x));
}

namespace detail {
// sin and cos of |r| <= pi/4 by their Taylor series
inline double sin_core(double r) { return r * horner(kSinC, r * r); }
inline double cos_core(double r) { return horner(kCosC, r * r); }
// x = q pi/2 + r, |r| <= pi/4 (Cody-Waite; fine for the angles a simulation meets, |x| < 1e6)
inline double reduce(double x, int64_t& q) {
    q = round_i(x * kTwoOverPi);
    const double k = double(q);
    return (x - k * kPiO2Hi) - k * kPiO2Lo;
}
}  // namespace detail

inline double sin(double x) {
    if (!std::isfinite(x)) return std::numeric_limits<double>::quiet_NaN();
    int64_t q = 0;
    const double r = detail::reduce(x, q);
    switch (q & 3) {
        case 0: return detail::sin_core(r);
        case 1: return detail::cos_core(r);
        case 2: return -detail::sin_core(r);
        default: return -detail::cos_core(r);
    }
}

inline double cos(double x) {
    if (!std::isfinite(x)) return std::numeric_limits<double>::quiet_NaN();
    int64_t q = 0;
    const double r = detail::reduce(x, q);
    switch (q & 3) {
        case 0: return detail::cos_core(r);
        case 1: return -detail::sin_core(r);
        case 2: return -detail::cos_core(r);
        default: return detail::sin_core(r);
    }
}

namespace detail {
// atan of x >= 0
inline double atan_pos(double x) {
    bool inv = false;
    if (x > 1.0) {
        x = 1.0 / x;
        inv = true;
    }
    // halve the angle twice: atan x = 2 atan(x / (1 + sqrt(1 + x^2))), leaving |x| < 0.2
    x = x / (1.0 + std::sqrt(1.0 + x * x));
    x = x / (1.0 + std::sqrt(1.0 + x * x));
    const double a = 4.0 * (x * horner(kAtanC, x * x));
    return inv ? (kPiO2Hi - a) + kPiO2Lo : a;
}
}  // namespace detail

inline double atan(double x) { return x < 0 ? -detail::atan_pos(-x) : detail::atan_pos(x); }

inline double atan2(double y, double x) {
    using namespace detail;
    if (y != y || x != x) return std::numeric_limits<double>::quiet_NaN();
    if (x == 0 && y == 0) return std::signbit(x) ? (std::signbit(y) ? -kPi : kPi) : y;
    if (x == 0) return y > 0 ? kPiO2Hi + kPiO2Lo : -(kPiO2Hi + kPiO2Lo);
    const double a = atan_pos(std::fabs(y / x));
    if (x > 0) return y < 0 ? -a : a;
    const double b = kPi - a;
    return y < 0 || (y == 0 && std::signbit(y)) ? -b : b;
}

inline double asin(double x) {
    if (x != x || x < -1.0 || x > 1.0) return std::numeric_limits<double>::quiet_NaN();
    return atan2(x, std::sqrt((1.0 - x) * (1.0 + x)));
}

inline double acos(double x) {
    if (x != x || x < -1.0 || x > 1.0) return std::numeric_limits<double>::quiet_NaN();
    return atan2(std::sqrt((1.0 - x) * (1.0 + x)), x);
}

// float versions, worked out in double (like the std ones, float in, float out)
inline float exp(float x) { return float(exp(double(x))); }
inline float log(float x) { return float(log(double(x))); }
inline float log10(float x) { return float(log10(double(x))); }
inline float pow(float x, float y) { return float(pow(double(x), double(y))); }
inline float sin(float x) { return float(sin(double(x))); }
inline float cos(float x) { return float(cos(double(x))); }
inline float asin(float x) { return float(asin(double(x))); }
inline float acos(float x) { return float(acos(double(x))); }
inline float atan2(float y, float x) { return float(atan2(double(y), double(x))); }

}  // namespace sim8::dm
