#include "calculator.hpp"

#include <charconv>
#include <iomanip>
#include <locale>
#include <sstream>
#include <system_error>

namespace calc {
namespace {

bool isDigit(char ch) { return ch >= '0' && ch <= '9'; }
bool isLetter(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}
bool isSpace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

// Остаток с усечением частного к нулю, как у fmod, но без математической библиотеки.
// Масштабирование степенями двойки исключает преобразование огромного частного в int.
double realRemainder(double numerator, double denominator) {
    if (denominator == 0.0) {
        throw CalcError("Остаток от деления на ноль не определён.");
    }
    double remainder = Math::abs(numerator);
    const double divisor = Math::abs(denominator);
    if (remainder < divisor) {
        return numerator;
    }
    double scaled = divisor;
    while (scaled <= remainder * 0.5) {
        scaled *= 2.0;
    }
    while (scaled >= divisor) {
        if (remainder >= scaled) {
            remainder -= scaled;
        }
        scaled *= 0.5;
    }
    return numerator < 0.0 ? -remainder : remainder;
}

class ScientificParser {
public:
    ScientificParser(const std::string& text, AngleUnit angle, double x, double ans)
        : text_(text), angle_(angle), x_(x), ans_(ans) {}

    double parse() {
        if (text_.size() > 4096) {
            fail("Выражение длиннее 4096 символов.", 4096);
        }
        if (!Math::isFinite(x_) || !Math::isFinite(ans_)) {
            fail("Значения x и ans должны быть конечными числами.");
        }
        skipSpace();
        if (position_ == text_.size()) {
            fail("Введите выражение.");
        }
        const double result = expression();
        skipSpace();
        if (position_ != text_.size()) {
            fail("Лишний символ или пропущен знак операции.");
        }
        return checked(result, position_);
    }

private:
    // Считаем только рекурсивные конструкции: скобки, функции, степени и знаки.
    class DepthGuard {
    public:
        explicit DepthGuard(ScientificParser& parser) : parser_(parser) {
            if (parser_.depth_ >= 128) {
                parser_.fail("Слишком глубокая вложенность: максимум 128 уровней.");
            }
            ++parser_.depth_;
        }
        ~DepthGuard() { --parser_.depth_; }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
    private:
        ScientificParser& parser_;
    };

    [[noreturn]] void fail(const std::string& message) const {
        throw CalcError(message, position_);
    }
    [[noreturn]] void fail(const std::string& message, std::size_t position) const {
        throw CalcError(message, position);
    }
    void skipSpace() {
        while (position_ < text_.size() && isSpace(text_[position_])) { ++position_; }
    }
    bool take(char ch) {
        skipSpace();
        if (position_ < text_.size() && text_[position_] == ch) {
            ++position_;
            return true;
        }
        return false;
    }
    double checked(double value, std::size_t position) const {
        if (!Math::isFinite(value)) {
            fail("Переполнение: результат слишком велик.", position);
        }
        return value;
    }

    double expression() {
        double result = product();
        while (true) {
            skipSpace();
            const std::size_t operation = position_;
            if (take('+')) { result = checked(result + product(), operation); }
            else if (take('-')) { result = checked(result - product(), operation); }
            else { return result; }
        }
    }

    double product() {
        double result = unary();
        while (true) {
            skipSpace();
            const std::size_t operation = position_;
            if (take('*')) {
                result = checked(result * unary(), operation);
            } else if (take('/')) {
                const double denominator = unary();
                if (denominator == 0.0) { fail("Деление на ноль.", operation); }
                result = checked(result / denominator, operation);
            } else if (take('%')) {
                const double denominator = unary();
                if (denominator == 0.0) {
                    fail("Остаток от деления на ноль не определён.", operation);
                }
                result = realRemainder(result, denominator);
            } else {
                return result;
            }
        }
    }

    double unary() {
        if (take('+')) {
            DepthGuard guard(*this);
            return unary();
        }
        if (take('-')) {
            DepthGuard guard(*this);
            return -unary();
        }
        return power();
    }

    double power() {
        const double base = postfix();
        skipSpace();
        const std::size_t operation = position_;
        if (take('^')) {
            DepthGuard guard(*this);
            const double exponent = unary();
            try {
                return Math::pow(base, exponent);
            } catch (const CalcError& error) {
                fail(error.what(), operation);
            }
        }
        return base;
    }

    double postfix() {
        double result = primary();
        while (true) {
            skipSpace();
            const std::size_t operation = position_;
            if (!take('!')) { return result; }
            try {
                result = Math::factorial(result);
            } catch (const CalcError& error) {
                fail(error.what(), operation);
            }
        }
    }

    double primary() {
        skipSpace();
        if (take('(')) {
            DepthGuard guard(*this);
            const double result = expression();
            if (!take(')')) { fail("Не хватает закрывающей скобки."); }
            return result;
        }
        if (position_ >= text_.size()) { fail("Ожидалось число, имя или открывающая скобка."); }
        if (isDigit(text_[position_]) || text_[position_] == '.') { return number(); }
        if (isLetter(text_[position_])) { return identifier(); }
        fail("Ожидалось число, имя или открывающая скобка.");
    }

    double number() {
        const std::size_t start = position_;
        bool haveDigits = false;
        while (position_ < text_.size() && isDigit(text_[position_])) {
            haveDigits = true;
            ++position_;
        }
        if (position_ < text_.size() && text_[position_] == '.') {
            ++position_;
            while (position_ < text_.size() && isDigit(text_[position_])) {
                haveDigits = true;
                ++position_;
            }
        }
        if (!haveDigits) { fail("В записи числа нужны цифры.", start); }
        if (position_ < text_.size() && (text_[position_] == 'e' || text_[position_] == 'E')) {
            ++position_;
            if (position_ < text_.size() && (text_[position_] == '+' || text_[position_] == '-')) {
                ++position_;
            }
            const std::size_t exponentStart = position_;
            while (position_ < text_.size() && isDigit(text_[position_])) { ++position_; }
            if (exponentStart == position_) {
                fail("После e нужно указать целый показатель степени.");
            }
        }

        // Лексика проверена собственным кодом. from_chars только переводит готовую
        // десятичную запись в double с корректным округлением и без зависимости от языка ОС.
        double value = 0.0;
        const char* first = text_.data() + start;
        const char* last = text_.data() + position_;
        const auto conversion = std::from_chars(first, last, value, std::chars_format::general);
        if (conversion.ec == std::errc::result_out_of_range) {
            fail("Число вне диапазона double: переполнение или слишком малый модуль.", start);
        }
        if (conversion.ec != std::errc() || conversion.ptr != last) {
            fail("Неверная запись числа.", start);
        }
        return checked(value, start);
    }

    double identifier() {
        const std::size_t start = position_;
        std::string name;
        while (position_ < text_.size()
               && (isLetter(text_[position_]) || isDigit(text_[position_]))) {
            char ch = text_[position_++];
            if (ch >= 'A' && ch <= 'Z') { ch = static_cast<char>(ch - 'A' + 'a'); }
            name += ch;
        }
        if (!take('(')) {
            if (name == "pi") { return Pi; }
            if (name == "e") { return E; }
            if (name == "x") { return x_; }
            if (name == "ans") { return ans_; }
            fail("Неизвестное имя или после функции пропущена открывающая скобка.", start);
        }

        DepthGuard guard(*this);
        const double first = expression();
        double second = 0.0;
        const bool hasSecond = take(',');
        if (hasSecond) { second = expression(); }
        if (!take(')')) {
            fail("Не хватает закрывающей скобки или передано слишком много аргументов.");
        }
        try {
            if (name == "pow") {
                if (!hasSecond) { fail("Функции pow нужны два аргумента через запятую.", start); }
                return Math::pow(first, second);
            }
            if (hasSecond) { fail("Этой функции нужен один аргумент.", start); }
            if (name == "sqrt") { return Math::sqrt(first); }
            if (name == "sin") { return Math::sin(toRadians(first)); }
            if (name == "cos") { return Math::cos(toRadians(first)); }
            if (name == "tan") { return Math::tan(toRadians(first)); }
            if (name == "asin") { return fromRadians(Math::asin(first)); }
            if (name == "acos") { return fromRadians(Math::acos(first)); }
            if (name == "atan") { return fromRadians(Math::atan(first)); }
            if (name == "ln") { return Math::ln(first); }
            if (name == "log" || name == "log10") { return Math::log10(first); }
            if (name == "exp") { return Math::exp(first); }
            if (name == "abs") { return Math::abs(first); }
            if (name == "factorial") { return Math::factorial(first); }
            fail("Неизвестная функция.", start);
        } catch (const CalcError& error) {
            fail(error.what(), start);
        }
    }

    double toRadians(double value) const {
        return angle_ == AngleUnit::Degrees ? value * (Pi / 180.0) : value;
    }
    double fromRadians(double value) const {
        return angle_ == AngleUnit::Degrees ? value * (180.0 / Pi) : value;
    }

    const std::string& text_;
    AngleUnit angle_;
    double x_;
    double ans_;
    std::size_t position_ = 0;
    unsigned depth_ = 0;
};

} // namespace

double ScientificCalculator::evaluate(const std::string& expression, double x, double ans) const {
    return ScientificParser(expression, angle_, x, ans).parse();
}

std::string formatNumber(double value) {
    if (!Math::isFinite(value)) {
        throw CalcError("Невозможно вывести бесконечность или неопределённое число.");
    }
    if (value == 0.0) { return "0"; }
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(15) << value;
    return stream.str();
}

} // namespace calc
