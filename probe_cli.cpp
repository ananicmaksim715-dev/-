// Служебный интерфейс независимой проверки. В приложение не входит.
// Одна строка на запрос, поля разделены табуляцией; ответ OK или ERR.
#include "calculator.hpp"
#include <charconv>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
double readDouble(const std::string& value) {
    double result = 0.0;
    const auto parsed = std::from_chars(value.data(), value.data()+value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data()+value.size())
        throw calc::CalcError("Неверное число в протоколе проверки");
    return result;
}
}

int main() {
    std::string line;
    while (std::getline(std::cin, line)) {
        try {
            std::vector<std::string> p;
            std::istringstream input(line);
            for (std::string value; std::getline(input, value, '\t');) p.push_back(value);
            double result = 0.0;
            if (p.at(0) == "M") {
                const double x = readDouble(p.at(2));
                const std::string& f = p.at(1);
                if (f == "sqrt") result = calc::Math::sqrt(x);
                else if (f == "sin") result = calc::Math::sin(x);
                else if (f == "cos") result = calc::Math::cos(x);
                else if (f == "tan") result = calc::Math::tan(x);
                else if (f == "asin") result = calc::Math::asin(x);
                else if (f == "acos") result = calc::Math::acos(x);
                else if (f == "atan") result = calc::Math::atan(x);
                else if (f == "exp") result = calc::Math::exp(x);
                else if (f == "ln") result = calc::Math::ln(x);
                else if (f == "log") result = calc::Math::log10(x);
                else if (f == "pow") result = calc::Math::pow(x, readDouble(p.at(3)));
                else if (f == "factorial") result = calc::Math::factorial(x);
                else throw calc::CalcError("Неизвестный метод проверки");
            } else if (p.at(0) == "S") {
                calc::ScientificCalculator c(p.at(1) == "RAD" ? calc::AngleUnit::Radians : calc::AngleUnit::Degrees);
                result = c.evaluate(p.at(4), readDouble(p.at(2)), readDouble(p.at(3)));
            } else if (p.at(0) == "P") {
                const unsigned bits = static_cast<unsigned>(std::stoul(p.at(1)));
                const unsigned base = static_cast<unsigned>(std::stoul(p.at(2)));
                const std::uint64_t value = calc::ProgrammerCalculator().evaluate(p.at(3), bits, base);
                std::cout << "OK\t" << value << '\t'
                          << calc::ProgrammerCalculator::format(value, 16, bits) << '\t'
                          << calc::ProgrammerCalculator::signedDecimal(value, bits) << '\n';
                continue;
            } else throw calc::CalcError("Неизвестный запрос проверки");
            std::cout << "OK\t" << std::setprecision(17) << result << '\n';
        } catch (const calc::CalcError& e) {
            std::cout << "ERR\t" << e.position() << '\t' << e.what() << '\n';
        } catch (const std::exception& e) {
            std::cout << "ERR\t0\t" << e.what() << '\n';
        }
    }
}
