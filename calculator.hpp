#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace calc {

constexpr double Pi = 3.1415926535897932384626433832795;
constexpr double E = 2.7182818284590452353602874713527;
enum class AngleUnit { Radians, Degrees };

class CalcError : public std::runtime_error {
public:
    explicit CalcError(const std::string& message, std::size_t position = 0)
        : std::runtime_error(message), position_(position) {}
    std::size_t position() const noexcept { return position_; }
private:
    std::size_t position_;
};

class Math {
public:
    static double abs(double x);
    static double sqrt(double x);
    static double exp(double x);
    static double ln(double x);
    static double log10(double x);
    static double sin(double x);
    static double cos(double x);
    static double tan(double x);
    static double asin(double x);
    static double acos(double x);
    static double atan(double x);
    static double pow(double x, double y);
    static double factorial(double x);
    static bool isFinite(double x);
};

class ScientificCalculator {
public:
    explicit ScientificCalculator(AngleUnit unit = AngleUnit::Degrees) : angle_(unit) {}
    void setAngleUnit(AngleUnit unit) { angle_ = unit; }
    AngleUnit angleUnit() const { return angle_; }
    double evaluate(const std::string& expression, double x = 0.0, double ans = 0.0) const;
private:
    AngleUnit angle_;
};

class ProgrammerCalculator {
public:
    std::uint64_t evaluate(const std::string& expression, unsigned wordBits = 64,
                           unsigned inputBase = 10) const;
    static std::string format(std::uint64_t value, unsigned base, unsigned wordBits = 64);
    static std::string signedDecimal(std::uint64_t value, unsigned wordBits = 64);
};

std::string formatNumber(double value);

} // namespace calc
