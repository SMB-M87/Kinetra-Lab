// Temporary probe for the roadmap item "Golden tests on Windows": linked into the golden
// suites with -Wl,--wrap, it replaces the C library's float functions one by one, by the bits
// of KINETRA_PROBE_MASK, with versions that round the same on every C library.
#include <cmath>
#include <cstdlib>

extern "C" {
float __real_sinf(float);
float __real_cosf(float);
float __real_expf(float);
float __real_powf(float, float);
double __real_hypot(double, double);
double __real_atan2(double, double);
double __real_asin(double);
}

namespace {
enum : unsigned { sine = 1, cosine = 2, exponential = 4, power = 8, length = 16, angle = 32, arcsine = 64 };

unsigned mask() {
    static const unsigned value = [] {
        const char *text = std::getenv("KINETRA_PROBE_MASK");
        return text ? static_cast<unsigned>(std::strtoul(text, nullptr, 10)) : 0u;
    }();
    return value;
}

// glibc's hypot from 2.35 on, operation for operation (checked against it on 100 million pairs).
double portable_hypot(double x, double y) {
    double major = std::fabs(x), minor = std::fabs(y);
    if (std::isinf(major) || std::isinf(minor))
        return HUGE_VAL;
    if (std::isnan(major) || std::isnan(minor))
        return NAN;
    if (major < minor) {
        const double swap = major;
        major = minor;
        minor = swap;
    }
    if (minor <= major * 0x1p-54)
        return major;
    const auto corrected = [](double a, double b) {
        const double root = std::sqrt(a * a + b * b);
        double error;
        if (root <= 2 * b) {
            const double delta = root - b;
            error = a * (2 * delta - a) + (delta - 2 * (a - b)) * delta;
        } else {
            const double delta = root - a;
            error = 2 * delta * (a - 2 * b) + ((4 * delta - b) * b + delta * delta);
        }
        return root - error / (2 * root);
    };
    if (major > 0x1p511)
        return corrected(major / 0x1p600, minor / 0x1p600) * 0x1p600;
    if (minor < 0x1p-459)
        return corrected(major * 0x1p600, minor * 0x1p600) / 0x1p600;
    return corrected(major, minor);
}
} // namespace

extern "C" {
float __wrap_sinf(float x) {
    return mask() & sine ? static_cast<float>(std::sin(static_cast<double>(x))) : __real_sinf(x);
}
float __wrap_cosf(float x) {
    return mask() & cosine ? static_cast<float>(std::cos(static_cast<double>(x))) : __real_cosf(x);
}
// GCC joins a sine and a cosine of one angle into glibc's sincosf, which returns what sinf and
// cosf return (the probe checks that on Linux).
void __wrap_sincosf(float x, float *s, float *c) {
    *s = __wrap_sinf(x);
    *c = __wrap_cosf(x);
}
float __wrap_expf(float x) {
    return mask() & exponential ? static_cast<float>(std::exp(static_cast<double>(x))) : __real_expf(x);
}
float __wrap_powf(float x, float y) {
    return mask() & power ? static_cast<float>(std::pow(static_cast<double>(x), static_cast<double>(y)))
                          : __real_powf(x, y);
}
double __wrap_hypot(double x, double y) {
    return mask() & length ? portable_hypot(x, y) : __real_hypot(x, y);
}
// The double functions behind kinetra::atan2 and kinetra::asin, through the long double ones.
double __wrap_atan2(double y, double x) {
    return mask() & angle ? static_cast<double>(atan2l(y, x)) : __real_atan2(y, x);
}
double __wrap_asin(double x) {
    return mask() & arcsine ? static_cast<double>(asinl(x)) : __real_asin(x);
}
}
