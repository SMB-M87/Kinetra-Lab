// Temporary probe for the roadmap item "Golden tests on Windows": prints, per C-library math
// function the simulation calls, a hash of its results over a fixed set of inputs, next to a
// hash of the results taken through the double function and rounded once. Two platforms whose
// lines agree return the same values over that set.
#include <cfloat>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
struct Hash {
    std::uint64_t value = 1469598103934665603ull;
    void add(std::uint64_t bits) {
        for (int i = 0; i < 8; ++i) {
            value ^= (bits >> (8 * i)) & 0xff;
            value *= 1099511628211ull;
        }
    }
};
std::uint32_t bits(float x) {
    std::uint32_t b;
    std::memcpy(&b, &x, 4);
    return b;
}
std::uint64_t bits(double x) {
    std::uint64_t b;
    std::memcpy(&b, &x, 8);
    return b;
}
float from_bits(std::uint32_t b) {
    float x;
    std::memcpy(&x, &b, 4);
    return x;
}
struct Random {
    std::uint64_t state;
    std::uint64_t next() {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    // A float in [-range, range), all 24 bits of the fraction random.
    float symmetric(float range) { return (static_cast<float>(next() >> 40) * 0x1p-23f - 1.f) * range; }
};

// Every float whose magnitude lies in [2^low, 2^high), both signs.
template <typename Function> void every_float(int low, int high, Function &&function) {
    for (int exponent = low; exponent < high; ++exponent)
        for (std::uint32_t fraction = 0; fraction < (1u << 23); ++fraction)
            for (std::uint32_t sign = 0; sign < 2; ++sign)
                function(
                    from_bits((sign << 31) | (static_cast<std::uint32_t>(exponent + 127) << 23) | fraction));
}

template <typename Native, typename Through>
void one(const char *name, int low, int high, Native native, Through through) {
    Hash a, b;
    std::uint64_t count = 0, different = 0;
    float first = 0;
    every_float(low, high, [&](float x) {
        volatile float input = x;
        const float n = native(input), t = through(input);
        a.add(bits(n));
        b.add(bits(t));
        ++count;
        if (bits(n) != bits(t) && different++ == 0)
            first = x;
    });
    std::printf("%-12s n=%" PRIu64 " native=%016" PRIx64 " through_double=%016" PRIx64 " differ=%" PRIu64,
                name, count, a.value, b.value, different);
    if (different)
        std::printf(" first x=%a native=%a through_double=%a", static_cast<double>(first),
                    static_cast<double>(native(first)), static_cast<double>(through(first)));
    std::printf("\n");
}

template <typename Native, typename Through>
void two(const char *name, float range_x, float range_y, Native native, Through through) {
    Hash a, b;
    Random random{2026};
    const std::uint64_t count = 100000000;
    std::uint64_t different = 0;
    float first_x = 0, first_y = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        volatile float x = random.symmetric(range_x), y = random.symmetric(range_y);
        const auto n = native(x, y);
        const auto t = through(x, y);
        a.add(bits(n));
        b.add(bits(t));
        if (bits(n) != bits(t) && different++ == 0) {
            first_x = x;
            first_y = y;
        }
    }
    std::printf("%-12s n=%" PRIu64 " native=%016" PRIx64 " through_double=%016" PRIx64 " differ=%" PRIu64,
                name, count, a.value, b.value, different);
    if (different)
        std::printf(" first x=%a y=%a native=%a through_double=%a", static_cast<double>(first_x),
                    static_cast<double>(first_y), static_cast<double>(native(first_x, first_y)),
                    static_cast<double>(through(first_x, first_y)));
    std::printf("\n");
}

double portable_hypot(double x, double y) {
    double major = std::fabs(x), minor = std::fabs(y);
    if (major < minor) {
        const double swap = major;
        major = minor;
        minor = swap;
    }
    if (minor <= major * 0x1p-54)
        return major;
    const double root = std::sqrt(major * major + minor * minor);
    double error;
    if (root <= 2 * minor) {
        const double delta = root - minor;
        error = major * (2 * delta - major) + (delta - 2 * (major - minor)) * delta;
    } else {
        const double delta = root - major;
        error = 2 * delta * (major - 2 * minor) + ((4 * delta - minor) * minor + delta * delta);
    }
    return root - error / (2 * root);
}
} // namespace

int main() {
    const auto d = [](float x) { return static_cast<double>(x); };
    const auto f = [](double x) { return static_cast<float>(x); };
    // Float functions against the double function rounded once.
    one("sinf", -12, 4, [](float x) { return sinf(x); }, [&](float x) { return f(sin(d(x))); });
    one("cosf", -12, 4, [](float x) { return cosf(x); }, [&](float x) { return f(cos(d(x))); });
    one("expf", -12, 3, [](float x) { return expf(x); }, [&](float x) { return f(exp(d(x))); });
    one("asinf", -12, 0, [](float x) { return asinf(x); }, [&](float x) { return f(asin(d(x))); });
    one(
        "sqrtf", -12, 12, [](float x) { return sqrtf(std::fabs(x)); },
        [&](float x) { return f(sqrt(d(std::fabs(x)))); });
    one("roundf", -3, 12, [](float x) { return roundf(x); }, [&](float x) { return f(round(d(x))); });
    one(
        "llround", -3, 12, [](float x) { return static_cast<float>(llround(x)); },
        [&](float x) { return static_cast<float>(llround(d(x))); });
    one(
        "remainderf", -6, 6, [](float x) { return remainderf(x, 6.283185307f); },
        [&](float x) { return f(remainder(d(x), d(6.283185307f))); });
    two(
        "atan2f", 16, 16, [](float y, float x) { return atan2f(y, x); },
        [&](float y, float x) { return f(atan2(d(y), d(x))); });
    two(
        "powf", 16, 8, [](float x, float y) { return powf(std::fabs(x), y); },
        [&](float x, float y) { return f(pow(d(std::fabs(x)), d(y))); });
    two(
        "fmodf", 4096, 64, [](float x, float y) { return fmodf(x, y); },
        [&](float x, float y) { return f(fmod(d(x), d(y))); });
    // Double functions as they are: "native" is the C library's double, "through_double" for
    // hypot is the portable version, and for the others the long double function rounded once.
    two(
        "hypot", 4096, 4096, [&](float x, float y) { return hypot(d(x) / 0.005, d(y) / 0.005); },
        [&](float x, float y) { return portable_hypot(d(x) / 0.005, d(y) / 0.005); });
    two(
        "atan2", 16, 16, [&](float y, float x) { return atan2(d(y), d(x)); },
        [&](float y, float x) { return static_cast<double>(atan2l(y, x)); });
    one(
        "sin", -12, 4, [&](float x) { return f(sin(d(x))); },
        [&](float x) { return f(static_cast<double>(sinl(x))); });
    one(
        "cos", -12, 4, [&](float x) { return f(cos(d(x))); },
        [&](float x) { return f(static_cast<double>(cosl(x))); });
    one(
        "exp", -12, 3, [&](float x) { return f(exp(d(x))); },
        [&](float x) { return f(static_cast<double>(expl(x))); });
    {
        // The raw doubles of sin, cos, exp and atan2, to see whether the libraries' doubles agree.
        Hash s, c, e;
        every_float(-12, 3, [&](float x) {
            volatile double input = x;
            s.add(bits(sin(input)));
            c.add(bits(cos(input)));
            e.add(bits(exp(input)));
        });
        std::printf("raw doubles  sin=%016" PRIx64 " cos=%016" PRIx64 " exp=%016" PRIx64 "\n", s.value,
                    c.value, e.value);
    }
#ifdef __GLIBC__
    {
        std::uint64_t different = 0;
        every_float(-12, 4, [&](float x) {
            volatile float input = x;
            float s, c;
            sincosf(input, &s, &c);
            different += bits(s) != bits(sinf(input)) || bits(c) != bits(cosf(input));
        });
        std::printf("sincosf against sinf and cosf: differ=%" PRIu64 "\n", different);
    }
#endif
    std::printf("sizeof(long)=%zu sizeof(long double)=%zu FLT_EVAL_METHOD=%d\n", sizeof(long),
                sizeof(long double), static_cast<int>(FLT_EVAL_METHOD));
}
