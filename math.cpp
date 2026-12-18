#include "calculator.hpp"

#include <cstdint>
#include <limits>

namespace calc {
namespace {

// ln(2) разделён на две части: это уменьшает ошибку при вычитании k * ln(2).
constexpr double Ln2High = 6.93147180369123816490e-1;
constexpr double Ln2Low = 1.90821492927058770002e-10;
constexpr double Ln2 = 0.693147180559945309417232121458;
constexpr double Ln10 = 2.302585092994045684017991454684;
constexpr double HalfPi = Pi / 2.0;
constexpr double QuarterPi = Pi / 4.0;
constexpr double MaxExpArgument = 709.782712893383973096;
constexpr double MinExpArgument = -745.133219101941108420;
constexpr double MaxTrigArgument = 100000000.0;

double absolute(double x) { return x < 0.0 ? -x : x; }

void requireFinite(double x) {
    if (!Math::isFinite(x)) {
        throw CalcError("Требуется конечное действительное число.");
    }
}

double checked(double x) {
    if (!Math::isFinite(x)) {
        throw CalcError("Переполнение: результат слишком велик.");
    }
    return x;
}

// Умножение на степень двойки без pow/ldexp. Все циклы ограничены 1075 шагами.
double scaleByTwo(double value, int exponent) {
    if (exponent >= 0) {
        for (int i = 0; i < exponent; ++i) {
            value *= 2.0;
        }
        return checked(value);
    }
    if (exponent < -1022) {
        // Только последнее умножение попадает в область денормализованных чисел.
        // Это предотвращает накопление ошибок повторного округления.
        double smallScale = 1.0;
        for (int i = 0; i < -exponent - 1022; ++i) {
            smallScale *= 0.5;
        }
        return (value * smallScale) * std::numeric_limits<double>::min();
    }
    double scale = 1.0;
    for (int i = 0; i < -exponent; ++i) {
        scale *= 0.5;
    }
    return value * scale;
}

bool isInteger(double x) {
    // У double начиная с 2^52 уже нет представимых дробных частей.
    if (absolute(x) >= 4503599627370496.0) {
        return true;
    }
    return x == static_cast<double>(static_cast<std::int64_t>(x));
}

bool isOddInteger(double x) {
    // Начиная с 2^53 представимы только чётные целые числа.
    if (absolute(x) >= 9007199254740992.0) {
        return false;
    }
    return (static_cast<std::uint64_t>(absolute(x)) & 1U) != 0U;
}

struct SinCos {
    double sine;
    double cosine;
};

SinCos reducedSinCos(double x) {
    requireFinite(x);
    if (absolute(x) > MaxTrigArgument) {
        throw CalcError("Для sin, cos и tan модуль угла не должен превышать 10^8 радиан.");
    }

    // Сведение к [-pi/4, pi/4]. У старшей части pi/2 мало значащих битов,
    // поэтому произведение k * PiOverTwoHigh в выбранном диапазоне точно.
    constexpr double PiOverTwoHigh = 1.5707962512969970703125;
    constexpr double PiOverTwoLow = 7.54978995489188216916e-8;
    const double quotient = x / HalfPi;
    const auto k = static_cast<std::int64_t>(quotient + (x >= 0.0 ? 0.5 : -0.5));
    const double r = (x - static_cast<double>(k) * PiOverTwoHigh)
                   - static_cast<double>(k) * PiOverTwoLow;
    const double square = r * r;

    double sine = r;
    double sineTerm = r;
    double cosine = 1.0;
    double cosineTerm = 1.0;
    for (int n = 1; n <= 12; ++n) {
        sineTerm *= -square / static_cast<double>((2 * n) * (2 * n + 1));
        cosineTerm *= -square / static_cast<double>((2 * n - 1) * (2 * n));
        sine += sineTerm;
        cosine += cosineTerm;
    }

    const int quadrant = static_cast<int>((k % 4 + 4) % 4);
    switch (quadrant) {
    case 0: return {sine, cosine};
    case 1: return {cosine, -sine};
    case 2: return {-sine, -cosine};
    default: return {-cosine, sine};
    }
}

double atanSeries(double x) {
    const double square = x * x;
    double term = x;
    double sum = x;
    for (int n = 1; n <= 40; ++n) {
        term *= -square;
        const double next = sum + term / static_cast<double>(2 * n + 1);
        if (next == sum) {
            break;
        }
        sum = next;
    }
    return sum;
}

double positiveAtan(double x) {
    // atan(x) = pi/4 + atan((x - 1)/(x + 1)). Аргумент ряда <= sqrt(2)-1.
    if (x > 0.414213562373095048801688724210) {
        return QuarterPi + atanSeries((x - 1.0) / (x + 1.0));
    }
    return atanSeries(x);
}

double integerPower(double base, int exponent) {
    unsigned power = static_cast<unsigned>(exponent < 0 ? -exponent : exponent);
    if (exponent < 0) {
        base = checked(1.0 / base);
    }
    double result = 1.0;
    while (power != 0U) {
        if ((power & 1U) != 0U) {
            result = checked(result * base);
        }
        power >>= 1U;
        if (power != 0U) {
            base = checked(base * base);
        }
    }
    return result;
}

} // namespace

bool Math::isFinite(double x) {
    const double largest = std::numeric_limits<double>::max();
    return x == x && x <= largest && x >= -largest;
}

double Math::abs(double x) {
    requireFinite(x);
    return x == 0.0 ? 0.0 : absolute(x);
}

double Math::sqrt(double x) {
    requireFinite(x);
    if (x < 0.0) {
        throw CalcError("Квадратный корень определён только для неотрицательных чисел.");
    }
    if (x == 0.0) {
        return 0.0;
    }

    double normalized = x;
    double scale = 1.0;
    while (normalized >= 4.0) {
        normalized *= 0.25;
        scale *= 2.0;
    }
    while (normalized < 1.0) {
        normalized *= 4.0;
        scale *= 0.5;
    }

    // Метод Ньютона применяется к числу из [1, 4), а не к огромному/малому x.
    double result = 0.5 * (normalized + 1.0);
    for (int iteration = 0; iteration < 16; ++iteration) {
        const double next = 0.5 * (result + normalized / result);
        if (next == result) {
            break;
        }
        result = next;
    }
    return result * scale;
}

double Math::exp(double x) {
    requireFinite(x);
    if (x > MaxExpArgument) {
        throw CalcError("Переполнение exp: аргумент превышает примерно 709,78.");
    }
    if (x < MinExpArgument) {
        return 0.0; // Результат меньше половины минимального положительного double.
    }
    const double quotient = x / Ln2;
    const int k = static_cast<int>(quotient + (x >= 0.0 ? 0.5 : -0.5));
    const double r = (x - static_cast<double>(k) * Ln2High)
                   - static_cast<double>(k) * Ln2Low;
    double term = 1.0;
    double sum = 1.0;
    for (int n = 1; n <= 24; ++n) {
        term *= r / static_cast<double>(n);
        const double next = sum + term;
        if (next == sum) {
            break;
        }
        sum = next;
    }
    return scaleByTwo(sum, k);
}

double Math::ln(double x) {
    requireFinite(x);
    if (x <= 0.0) {
        throw CalcError("Логарифм определён только для положительных чисел.");
    }
    double mantissa = x;
    int exponent = 0;
    while (mantissa >= 2.0) {
        mantissa *= 0.5;
        ++exponent;
    }
    while (mantissa < 1.0) {
        mantissa *= 2.0;
        --exponent;
    }
    if (mantissa > 1.414213562373095048801688724210) {
        mantissa *= 0.5;
        ++exponent;
    }

    // ln(m) = 2 * (z + z^3/3 + z^5/5 + ...), z = (m-1)/(m+1).
    const double z = (mantissa - 1.0) / (mantissa + 1.0);
    const double square = z * z;
    double term = z;
    double sum = z;
    for (int denominator = 3; denominator <= 61; denominator += 2) {
        term *= square;
        const double next = sum + term / static_cast<double>(denominator);
        if (next == sum) {
            break;
        }
        sum = next;
    }
    return static_cast<double>(exponent) * Ln2High
         + (2.0 * sum + static_cast<double>(exponent) * Ln2Low);
}

double Math::log10(double x) { return ln(x) / Ln10; }
double Math::sin(double x) { return reducedSinCos(x).sine; }
double Math::cos(double x) { return reducedSinCos(x).cosine; }

double Math::tan(double x) {
    const SinCos values = reducedSinCos(x);
    if (absolute(values.cosine) <= 1e-14) {
        throw CalcError("Тангенс не определён или угол слишком близок к pi/2 + pi*k.");
    }
    return checked(values.sine / values.cosine);
}

double Math::atan(double x) {
    requireFinite(x);
    const double magnitude = absolute(x);
    const double result = magnitude > 1.0
        ? HalfPi - positiveAtan(1.0 / magnitude)
        : positiveAtan(magnitude);
    return x < 0.0 ? -result : result;
}

double Math::asin(double x) {
    requireFinite(x);
    if (x < -1.0 || x > 1.0) {
        throw CalcError("Арксинус определён только на отрезке [-1; 1].");
    }
    if (x == 1.0) { return HalfPi; }
    if (x == -1.0) { return -HalfPi; }
    return atan(x / sqrt((1.0 - x) * (1.0 + x)));
}

double Math::acos(double x) {
    requireFinite(x);
    if (x < -1.0 || x > 1.0) {
        throw CalcError("Арккосинус определён только на отрезке [-1; 1].");
    }
    // Эта форма не теряет точность при x, близком к 1.
    return x >= 0.0 ? 2.0 * asin(sqrt((1.0 - x) * 0.5))
                    : Pi - 2.0 * asin(sqrt((1.0 + x) * 0.5));
}

double Math::pow(double x, double y) {
    requireFinite(x);
    requireFinite(y);
    // Принято вычислительное соглашение x^0 = 1, в том числе 0^0 = 1.
    if (y == 0.0) { return 1.0; }
    if (x == 0.0) {
        if (y < 0.0) {
            throw CalcError("Ноль нельзя возвести в отрицательную степень.");
        }
        return 0.0;
    }
    if (x < 0.0 && !isInteger(y)) {
        throw CalcError("Для отрицательного основания показатель должен быть целым.");
    }
    if (x == 1.0) { return 1.0; }
    if (x == -1.0) { return isOddInteger(y) ? -1.0 : 1.0; }
    if (isInteger(y) && absolute(y) <= 1024.0) {
        return integerPower(x, static_cast<int>(y));
    }

    const double exponent = y * ln(absolute(x));
    if (!isFinite(exponent)) {
        if (exponent < 0.0) { return 0.0; }
        throw CalcError("Переполнение при возведении в степень.");
    }
    const double magnitude = exp(exponent);
    return x < 0.0 && isOddInteger(y) ? -magnitude : magnitude;
}

double Math::factorial(double x) {
    requireFinite(x);
    if (x < 0.0 || x > 170.0 || !isInteger(x)) {
        throw CalcError("Факториал определён для целых чисел от 0 до 170.");
    }
    double result = 1.0;
    const int last = static_cast<int>(x);
    for (int factor = 2; factor <= last; ++factor) {
        result *= static_cast<double>(factor);
    }
    return result;
}

} // namespace calc
