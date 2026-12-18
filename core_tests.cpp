#include "calculator.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

unsigned checks = 0;
unsigned failures = 0;

void expect(bool condition, const std::string& label) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

void close(double actual, double expected, const std::string& label,
           double relativeTolerance = 3e-13, double absoluteTolerance = 1e-14) {
    const double difference = actual >= expected ? actual - expected : expected - actual;
    const double magnitude = expected < 0.0 ? -expected : expected;
    const bool success = calc::Math::isFinite(actual)
                      && difference <= absoluteTolerance + relativeTolerance * magnitude;
    expect(success, label);
    if (!success) {
        std::cerr.precision(17);
        std::cerr << "  actual=" << actual << " expected=" << expected << '\n';
    }
}

template<class Function>
void error(Function action, const std::string& label) {
    bool caught = false;
    try { action(); }
    catch (const calc::CalcError&) { caught = true; }
    catch (...) { std::cerr << "  Unexpected exception: " << label << '\n'; }
    expect(caught, label);
}

void mathTests() {
    using calc::Math;
    const double tiny = std::numeric_limits<double>::denorm_min();
    const double largest = std::numeric_limits<double>::max();

    close(Math::sqrt(2.0), 1.4142135623730950488, "sqrt(2)");
    close(Math::sqrt(1e-300), 1e-150, "sqrt tiny normal", 3e-13, 0.0);
    close(Math::sqrt(tiny), 2.2227587494850774834e-162, "sqrt smallest subnormal", 3e-13, 0.0);
    close(Math::sqrt(largest), 1.3407807929942596355e154, "sqrt largest");
    close(Math::sqrt(0.0), 0.0, "sqrt zero");
    close(Math::abs(-12.5), 12.5, "abs");
    close(Math::ln(1.0), 0.0, "ln(1)");
    close(Math::ln(2.0), 0.6931471805599453094, "ln(2)");
    close(Math::ln(1e-300), -690.7755278982137052, "ln tiny");
    close(Math::ln(tiny), -744.4400719213812181, "ln smallest subnormal");
    close(Math::ln(largest), 709.7827128933839731, "ln largest");
    close(Math::ln(1.0000000000000002), 2.2204460492503128e-16,
          "ln next representable after 1", 3e-13, 0.0);
    close(Math::log10(1000.0), 3.0, "log10(1000)");
    close(Math::exp(0.0), 1.0, "exp(0)");
    close(Math::exp(1.0), calc::E, "exp(1)");
    close(Math::exp(-1.0), 0.3678794411714423216, "exp(-1)");
    close(Math::exp(700.0), 1.0142320547350045095e304, "exp large");
    close(Math::exp(-700.0), 9.859676543759770857e-305, "exp tiny", 3e-13, 0.0);
    expect(Math::exp(-744.0) == 2.0 * tiny, "exp subnormal");
    expect(Math::exp(-745.0) == tiny, "exp smallest rounded");
    expect(Math::exp(-746.0) == 0.0, "exp underflow policy");
    expect(Math::isFinite(Math::exp(709.7827128933839731)), "exp upper boundary finite");

    close(Math::sin(calc::Pi / 6.0), 0.5, "sin(pi/6)");
    close(Math::cos(calc::Pi / 3.0), 0.5, "cos(pi/3)");
    close(Math::sin(-calc::Pi / 2.0), -1.0, "negative sine");
    close(Math::cos(calc::Pi), -1.0, "cos(pi)");
    close(Math::sin(1e8), 0.9316390271097260080, "sine large reduction");
    close(Math::cos(1e8), -0.3633850893556905270, "cosine large reduction");
    close(Math::tan(calc::Pi / 4.0), 1.0, "tan(pi/4)");
    close(Math::tan(186.92335358463572), 709.56966593531706,
          "tangent reduction near pole regression");
    close(Math::atan(1.0), calc::Pi / 4.0, "atan(1)");
    close(Math::atan(-1.0), -calc::Pi / 4.0, "atan(-1)");
    close(Math::atan(1e308), calc::Pi / 2.0, "atan huge");
    close(Math::atan(1e-300), 1e-300, "atan tiny", 3e-13, 0.0);
    close(Math::asin(0.5), calc::Pi / 6.0, "asin(0.5)");
    close(Math::asin(-1.0), -calc::Pi / 2.0, "asin endpoint");
    close(Math::acos(0.5), calc::Pi / 3.0, "acos(0.5)");
    close(Math::acos(-1.0), calc::Pi, "acos endpoint");
    close(Math::acos(0.9999999999999999), 1.4901161193847656e-8,
          "acos near endpoint", 3e-13, 0.0);

    close(Math::pow(2.0, 10.0), 1024.0, "integer power");
    close(Math::pow(2.0, -3.0), 0.125, "negative exponent");
    close(Math::pow(9.0, 0.5), 3.0, "fractional exponent");
    close(Math::pow(-2.0, 3.0), -8.0, "negative base odd");
    close(Math::pow(-2.0, 4.0), 16.0, "negative base even");
    close(Math::pow(-2.0, -3.0), -0.125, "negative base negative exponent");
    expect(Math::pow(-1.0, 9007199254740991.0) == -1.0, "large odd exponent");
    expect(Math::pow(-1.0, 9007199254740992.0) == 1.0, "large even exponent");
    expect(Math::pow(0.0, 0.0) == 1.0, "0^0 chosen convention");
    expect(Math::pow(0.0, 0.5) == 0.0, "0 positive exponent");
    expect(Math::pow(0.5, 1e308) == 0.0, "power huge underflow");
    close(Math::pow(1e308, -1.0), 1e-308, "power reciprocal huge", 3e-13, 0.0);
    close(Math::factorial(0.0), 1.0, "0!");
    close(Math::factorial(5.0), 120.0, "5!");
    close(Math::factorial(170.0), 7.2574156153079989674e306, "170!");

    error([] { Math::sqrt(-1.0); }, "negative sqrt rejected");
    error([] { Math::ln(0.0); }, "ln zero rejected");
    error([] { Math::ln(-1.0); }, "ln negative rejected");
    error([] { Math::exp(710.0); }, "exp overflow rejected");
    error([] { Math::sin(100000001.0); }, "large trig rejected");
    error([] { Math::tan(calc::Pi / 2.0); }, "tan singularity rejected");
    error([] { Math::asin(1.01); }, "asin outside domain rejected");
    error([] { Math::acos(-1.01); }, "acos outside domain rejected");
    error([] { Math::pow(-2.0, 0.5); }, "nonreal power rejected");
    error([] { Math::pow(0.0, -1.0); }, "zero negative power rejected");
    error([] { Math::pow(0.5, -1e308); }, "power overflow rejected");
    error([] { Math::factorial(171.0); }, "factorial overflow rejected");
    error([] { Math::factorial(-1.0); }, "negative factorial rejected");
    error([] { Math::factorial(2.5); }, "noninteger factorial rejected");
    error([] { Math::sqrt(std::numeric_limits<double>::infinity()); }, "infinity rejected");
    error([] { Math::sin(std::numeric_limits<double>::quiet_NaN()); }, "NaN rejected");
}

void scientificTests() {
    calc::ScientificCalculator scientific;
    const std::vector<std::pair<std::string, double>> examples{
        {"2+3*4", 14}, {"(2+3)*4", 20}, {"20/5/2", 2}, {"10-3-2", 5},
        {"-2^2", -4}, {"(-2)^2", 4}, {"2^-3", 0.125}, {"2^3^2", 512},
        {"2^-2^2", 0.0625}, {"-3!", -6}, {"2^3!", 64}, {"3!!", 720},
        {"sin(30)", 0.5}, {"cos(60)", 0.5}, {"tan(45)", 1},
        {"asin(0.5)", 30}, {"acos(0.5)", 60}, {"atan(1)", 45},
        {"sqrt(81)+abs(-4)", 13}, {"ln(e)", 1}, {"log(1000)", 3},
        {"log10(100)", 2}, {"exp(0)", 1}, {"factorial(5)", 120},
        {"pow(2, 3+1)", 16}, {"pow(2,pow(3,2))", 512},
        {"1.25e2 + .5E+1", 130}, {"1.", 1}, {".125", 0.125},
        {"-5.5 % 2", -1.5}, {"5.5 % -2", 1.5}, {"SIN(30)", 0.5},
        {"1e308 % 4.9406564584124654e-324", 0}
    };
    for (const auto& example : examples) {
        close(scientific.evaluate(example.first), example.second, "expression " + example.first);
    }
    close(scientific.evaluate("x^2+ans", 3.0, 2.0), 11.0, "variables");
    expect(scientific.evaluate("5e-324") == std::numeric_limits<double>::denorm_min(),
           "parse smallest rounded double");
    close(scientific.evaluate("1.7976931348623157e308"),
          std::numeric_limits<double>::max(), "parse largest double");
    scientific.setAngleUnit(calc::AngleUnit::Radians);
    close(scientific.evaluate("sin(pi/6)"), 0.5, "radian mode");
    close(scientific.evaluate("asin(0.5)"), calc::Pi / 6.0, "inverse radian mode");
    expect(scientific.angleUnit() == calc::AngleUnit::Radians, "angle getter");

    const std::vector<std::string> invalid{
        "", "  ", "1 2", "2x", "2(3)", "1e", "1e+", "2..3", ".", "sqrt()",
        "pow(2)", "pow(2,3,4)", "sin(1,2)", "sin 30", "unknown(2)", "pi(2)",
        "x+", ")", "(1+2", "1+2)", "1/0", "1%0", "1e309", "1e-9999",
        "1e308*10", "sqrt(-1)", "(-3)!", "0^-1", "1,5", "sin(1e9)"
    };
    for (const std::string& expression : invalid) {
        error([&] { scientific.evaluate(expression); }, "reject expression " + expression);
    }
    const std::string depth128 = std::string(128, '(') + "1" + std::string(128, ')');
    const std::string depth129 = std::string(129, '(') + "1" + std::string(129, ')');
    close(scientific.evaluate(depth128), 1.0, "128 nesting allowed");
    error([&] { scientific.evaluate(depth129); }, "129 nesting rejected");
    close(scientific.evaluate("1" + std::string(4095, ' ')), 1.0, "4096 bytes allowed");
    error([&] { scientific.evaluate("1" + std::string(4096, ' ')); }, "4097 bytes rejected");
    error([&] { scientific.evaluate(std::string(129, '-') + "1"); }, "deep unary rejected");
    try { scientific.evaluate("1/0"); }
    catch (const calc::CalcError& exception) { expect(exception.position() == 1, "error position"); }
    expect(calc::formatNumber(-0.0) == "0", "format negative zero");
    expect(calc::formatNumber(1.25) == "1.25", "format decimal point");
    expect(calc::formatNumber(1.0) == "1", "format integer");
}

void programmerTests() {
    using calc::ProgrammerCalculator;
    ProgrammerCalculator programmer;
    const std::uint64_t maximum = std::numeric_limits<std::uint64_t>::max();
    const std::vector<unsigned> widths{8, 16, 32, 64};
    for (unsigned bits : widths) {
        const std::uint64_t mask = bits == 64 ? maximum : (std::uint64_t{1} << bits) - 1;
        const std::string last = ProgrammerCalculator::format(mask, 10, bits);
        expect(programmer.evaluate(last + "+1", bits) == 0, "word addition wraps " + std::to_string(bits));
        expect(programmer.evaluate("0-1", bits) == mask, "word subtraction wraps " + std::to_string(bits));
        expect(programmer.evaluate("~0", bits) == mask, "word complement " + std::to_string(bits));
        expect(programmer.evaluate(last + "*2", bits) == mask - 1, "word multiplication wraps " + std::to_string(bits));
        expect(programmer.evaluate("1<<" + std::to_string(bits - 1), bits)
               == (std::uint64_t{1} << (bits - 1)), "largest valid shift " + std::to_string(bits));
        error([&] { programmer.evaluate("1<<" + std::to_string(bits), bits); },
              "word-size shift rejected " + std::to_string(bits));
        for (unsigned base : {2U, 8U, 10U, 16U}) {
            const std::string representation = ProgrammerCalculator::format(mask, base, bits);
            expect(programmer.evaluate(representation, bits, base) == mask,
                   "base roundtrip " + std::to_string(bits) + "/" + std::to_string(base));
        }
    }
    expect(programmer.evaluate("2+3*4") == 14, "integer priority");
    expect(programmer.evaluate("1<<1+2") == 8, "shift lower priority than sum");
    expect(programmer.evaluate("8>>1>>1") == 2, "shift left associativity");
    expect(programmer.evaluate("1|2^3&1") == 3, "bitwise priority");
    expect(programmer.evaluate("15 xor 3") == 12, "xor word");
    expect(programmer.evaluate("(15)XOR(3)") == 12, "xor uppercase");
    expect(programmer.evaluate("0xff & 0b1010") == 10, "mixed prefixes");
    expect(programmer.evaluate("0o17 + 1") == 16, "octal prefix");
    expect(programmer.evaluate("FF + 1", 16, 16) == 256, "hex letters");
    expect(programmer.evaluate("0010", 8, 10) == 10, "leading zero remains decimal");
    expect(programmer.evaluate("10 / 3 + 10 % 3") == 4, "integer division remainder");
    expect(programmer.evaluate("-1", 64) == maximum, "unary negative modulo");
    expect(programmer.evaluate("18446744073709551615*18446744073709551615") == 1,
           "full-width multiply modulo");
    expect(programmer.evaluate("0x8000000000000000>>63") == 1, "logical right shift");
    expect(ProgrammerCalculator::signedDecimal(128, 8) == "-128", "signed 8 min");
    expect(ProgrammerCalculator::signedDecimal(maximum, 64) == "-1", "signed 64 minus one");
    expect(ProgrammerCalculator::signedDecimal(std::uint64_t{1} << 63, 64)
           == "-9223372036854775808", "signed 64 min without signed overflow");
    expect(ProgrammerCalculator::format(maximum, 16) == "FFFFFFFFFFFFFFFF", "format uint64 max");
    expect(ProgrammerCalculator::format(0, 2) == "0", "format zero");

    for (const std::string expression : {"", "1 2", "1+", "1/0", "1%0", "(1", "1)",
                                         "0x", "0b2", "12.5", "15xor3", "1<<64", "1<<-1",
                                         "18446744073709551616"}) {
        error([&] { programmer.evaluate(expression); }, "reject integer " + expression);
    }
    error([&] { programmer.evaluate("256", 8); }, "8 bit literal overflow");
    error([&] { programmer.evaluate("65536", 16); }, "16 bit literal overflow");
    error([&] { programmer.evaluate("4294967296", 32); }, "32 bit literal overflow");
    error([&] { programmer.evaluate("2", 8, 2); }, "invalid binary digit");
    error([&] { programmer.evaluate("8", 8, 8); }, "invalid octal digit");
    error([&] { programmer.evaluate("1", 7); }, "invalid word size");
    error([&] { programmer.evaluate("1", 8, 3); }, "invalid base");
    error([&] { programmer.evaluate("1/(255+1)", 8); }, "wrapped denominator zero");
    const std::string nested = std::string(128, '(') + "1" + std::string(128, ')');
    expect(programmer.evaluate(nested) == 1, "integer 128 nesting allowed");
    error([&] { programmer.evaluate("(" + nested + ")"); }, "integer 129 nesting rejected");
    error([&] { programmer.evaluate(std::string(129, '~') + "1"); }, "integer deep unary rejected");
    error([&] { programmer.evaluate("1" + std::string(4096, ' ')); }, "integer length rejected");
}

} // namespace

int main() {
    try {
        mathTests();
        scientificTests();
        programmerTests();
    } catch (const std::exception& exception) {
        ++failures;
        std::cerr << "Unexpected fatal test exception: " << exception.what() << '\n';
    }
    std::cout << "Checks: " << checks << ", failures: " << failures << '\n';
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
