#include "calculator.hpp"

#include <limits>

namespace calc {
namespace {

constexpr std::size_t MaximumExpressionLength = 4096;
constexpr unsigned MaximumDepth = 128;

// Для 64 бит нельзя вычислять (1 << 64): такой сдвиг не определён.
std::uint64_t wordMask(unsigned bits) {
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64) {
        throw CalcError("Допустимая разрядность: 8, 16, 32 или 64 бита.");
    }
    if (bits == 64) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return (std::uint64_t{1} << bits) - 1;
}

void checkBase(unsigned base) {
    if (base != 2 && base != 8 && base != 10 && base != 16) {
        throw CalcError("Допустимые системы счисления: 2, 8, 10 и 16.");
    }
}

bool isSpace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' ||
           ch == '\f' || ch == '\v';
}

bool isWordCharacter(char ch) {
    return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') || ch == '_';
}

char lowerAscii(char ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

int digitValue(char ch) {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    return -1;
}

// Рекурсивный спуск: каждый уровень соответствует приоритету операций C++.
// or -> xor -> and -> shift -> sum -> product -> unary -> primary.
class IntegerParser {
public:
    IntegerParser(const std::string& text, unsigned bits, unsigned base)
        : text_(text), bits_(bits), base_(base), mask_(wordMask(bits)) {
        checkBase(base);
        if (text.size() > MaximumExpressionLength) {
            throw CalcError("Выражение длиннее 4096 символов.", MaximumExpressionLength);
        }
    }

    std::uint64_t parse() {
        skipSpace();
        if (position_ == text_.size()) {
            fail("Введите выражение.");
        }
        const std::uint64_t value = parseOr();
        skipSpace();
        if (position_ != text_.size()) {
            fail("Лишний символ или пропущен знак операции.");
        }
        return value;
    }

private:
    // Учитываются и скобки, и цепочки унарных операций. Все остальные
    // уровни используют циклы, поэтому длинная сумма не расходует стек.
    class DepthGuard {
    public:
        explicit DepthGuard(IntegerParser& parser) : parser_(parser) {
            if (parser_.depth_ >= MaximumDepth) {
                parser_.fail("Глубина вложенности превышает 128.");
            }
            ++parser_.depth_;
        }
        ~DepthGuard() { --parser_.depth_; }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
    private:
        IntegerParser& parser_;
    };

    [[noreturn]] void fail(const char* message) const {
        throw CalcError(message, position_);
    }

    void skipSpace() {
        while (position_ < text_.size() && isSpace(text_[position_])) {
            ++position_;
        }
    }

    bool take(char ch) {
        skipSpace();
        if (position_ < text_.size() && text_[position_] == ch) {
            ++position_;
            return true;
        }
        return false;
    }

    bool takeShift(char direction) {
        skipSpace();
        if (position_ + 1 < text_.size() && text_[position_] == direction &&
            text_[position_ + 1] == direction) {
            position_ += 2;
            return true;
        }
        return false;
    }

    bool takeXor() {
        if (take('^')) {
            return true;
        }
        if (position_ + 3 <= text_.size() &&
            lowerAscii(text_[position_]) == 'x' &&
            lowerAscii(text_[position_ + 1]) == 'o' &&
            lowerAscii(text_[position_ + 2]) == 'r' &&
            (position_ + 3 == text_.size() || !isWordCharacter(text_[position_ + 3]))) {
            position_ += 3;
            return true;
        }
        return false;
    }

    std::uint64_t parseOr() {
        std::uint64_t value = parseXor();
        while (take('|')) {
            value = (value | parseXor()) & mask_;
        }
        return value;
    }

    std::uint64_t parseXor() {
        std::uint64_t value = parseAnd();
        while (takeXor()) {
            value = (value ^ parseAnd()) & mask_;
        }
        return value;
    }

    std::uint64_t parseAnd() {
        std::uint64_t value = parseShift();
        while (take('&')) {
            value = (value & parseShift()) & mask_;
        }
        return value;
    }

    std::uint64_t parseShift() {
        std::uint64_t value = parseSum();
        while (true) {
            skipSpace();
            const std::size_t operationPosition = position_;
            bool left = false;
            if (takeShift('<')) {
                left = true;
            } else if (!takeShift('>')) {
                break;
            }
            // Количество сдвига — обычное выражение в текущей базе.
            // Как и остальные промежуточные значения, оно уже ограничено маской.
            const std::uint64_t amount = parseSum();
            if (amount >= bits_) {
                throw CalcError("Количество сдвига должно быть от 0 до разрядности минус 1.",
                                operationPosition);
            }
            value = (left ? (value << amount) : (value >> amount)) & mask_;
        }
        return value;
    }

    std::uint64_t parseSum() {
        std::uint64_t value = parseProduct();
        while (true) {
            if (take('+')) {
                value = (value + parseProduct()) & mask_;
            } else if (take('-')) {
                value = (value - parseProduct()) & mask_;
            } else {
                break;
            }
        }
        return value;
    }

    std::uint64_t parseProduct() {
        std::uint64_t value = parseUnary();
        while (true) {
            skipSpace();
            const std::size_t operationPosition = position_;
            if (take('*')) {
                // Беззнаковое переполнение определено стандартом: modulo 2^64.
                value = (value * parseUnary()) & mask_;
            } else if (take('/')) {
                const std::uint64_t divisor = parseUnary();
                if (divisor == 0) {
                    throw CalcError("Деление на ноль.", operationPosition);
                }
                value = (value / divisor) & mask_;
            } else if (take('%')) {
                const std::uint64_t divisor = parseUnary();
                if (divisor == 0) {
                    throw CalcError("Остаток от деления на ноль не определён.", operationPosition);
                }
                value = (value % divisor) & mask_;
            } else {
                break;
            }
        }
        return value;
    }

    std::uint64_t parseUnary() {
        if (take('+')) {
            DepthGuard guard(*this);
            return parseUnary();
        }
        if (take('-')) {
            DepthGuard guard(*this);
            return (std::uint64_t{0} - parseUnary()) & mask_;
        }
        if (take('~')) {
            DepthGuard guard(*this);
            return (~parseUnary()) & mask_;
        }
        return parsePrimary();
    }

    std::uint64_t parsePrimary() {
        if (take('(')) {
            DepthGuard guard(*this);
            const std::uint64_t value = parseOr();
            if (!take(')')) {
                fail("Ожидается закрывающая скобка.");
            }
            return value;
        }
        return parseNumber();
    }

    std::uint64_t parseNumber() {
        skipSpace();
        unsigned literalBase = base_;
        if (position_ + 1 < text_.size() && text_[position_] == '0') {
            const char prefix = lowerAscii(text_[position_ + 1]);
            if (prefix == 'x' || prefix == 'b' || prefix == 'o') {
                literalBase = prefix == 'x' ? 16U : (prefix == 'b' ? 2U : 8U);
                position_ += 2;
            }
        }
        const std::size_t firstDigit = position_;
        std::uint64_t value = 0;
        while (position_ < text_.size() && isWordCharacter(text_[position_])) {
            const int digit = digitValue(text_[position_]);
            if (digit < 0 || static_cast<unsigned>(digit) >= literalBase) {
                fail("Недопустимая цифра в выбранной системе счисления.");
            }
            const std::uint64_t unsignedDigit = static_cast<std::uint64_t>(digit);
            // Проверяем ДО умножения, иначе переполнение уже потеряет старшие биты.
            if (value > (mask_ - unsignedDigit) / literalBase) {
                fail("Число не помещается в выбранную разрядность.");
            }
            value = value * literalBase + unsignedDigit;
            ++position_;
        }
        if (position_ == firstDigit) {
            fail("Ожидается целое число или открывающая скобка.");
        }
        return value;
    }

    const std::string& text_;
    unsigned bits_;
    unsigned base_;
    std::uint64_t mask_;
    std::size_t position_ = 0;
    unsigned depth_ = 0;
};

} // namespace

std::uint64_t ProgrammerCalculator::evaluate(const std::string& expression,
                                             unsigned wordBits, unsigned inputBase) const {
    return IntegerParser(expression, wordBits, inputBase).parse();
}

std::string ProgrammerCalculator::format(std::uint64_t value, unsigned base, unsigned wordBits) {
    value &= wordMask(wordBits);
    checkBase(base);
    constexpr char digits[] = "0123456789ABCDEF";
    char buffer[64];
    std::size_t count = 0;
    do {
        buffer[count++] = digits[value % base];
        value /= base;
    } while (value != 0);

    std::string result;
    result.reserve(count);
    while (count != 0) {
        result.push_back(buffer[--count]);
    }
    return result;
}

std::string ProgrammerCalculator::signedDecimal(std::uint64_t value, unsigned wordBits) {
    const std::uint64_t mask = wordMask(wordBits);
    value &= mask;
    const std::uint64_t signBit = std::uint64_t{1} << (wordBits - 1);
    if ((value & signBit) == 0) {
        return format(value, 10, wordBits);
    }
    // Дополнительный код: модуль отрицательного числа вычисляется без int64_t.
    // Это безопасно даже для -9223372036854775808.
    const std::uint64_t magnitude = (std::uint64_t{0} - value) & mask;
    return "-" + format(magnitude, 10, wordBits);
}

} // namespace calc
