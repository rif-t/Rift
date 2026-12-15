#include "interpreter_internal.h"
#include "operator_utils.h"

#include <iomanip>
#include <limits>
#include <cmath>
#include <bit>
#include <sstream>
#include <stdexcept>

namespace rift::runtime {
namespace {
unsigned effectiveWidth(const WideInteger& value)
{
    return value.bitWidth ? value.bitWidth : 32;
}

bool fitsIntegerWidth(const WideInteger& value)
{
    const unsigned bits = effectiveWidth(value);
    UInt128 limit{};
    if (value.isUnsigned) {
        if (value.negative) return false;
        if (bits >= 128) return true;
        if (bits >= 64) {
            limit.low = UINT64_MAX;
            limit.high = bits == 64 ? 0 : (UINT64_C(1) << (bits - 64)) - 1;
        } else {
            limit.low = (UINT64_C(1) << bits) - 1;
        }
    } else {
        if (bits > 128) return true;
        const unsigned highestBit = bits - 1;
        if (highestBit < 64) {
            limit.low = (UINT64_C(1) << highestBit) - (value.negative ? 0 : 1);
        } else {
            const std::uint64_t signBit = UINT64_C(1) << (highestBit - 64);
            limit.high = value.negative ? signBit : signBit - 1;
            limit.low = value.negative ? 0 : UINT64_MAX;
        }
    }
    return !(limit < value.magnitude);
}

bool add64(std::uint64_t left, std::uint64_t right, std::uint64_t& result)
{
#if defined(_MSC_VER) && defined(_M_X64)
    return _addcarry_u64(0, left, right, &result) != 0;
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_add_overflow(left, right, &result);
#else
    result = left + right;
    return result < left;
#endif
}

bool subtract64(std::uint64_t left, std::uint64_t right, std::uint64_t& result)
{
#if defined(_MSC_VER) && defined(_M_X64)
    return _subborrow_u64(0, left, right, &result) != 0;
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_sub_overflow(left, right, &result);
#else
    result = left - right;
    return left < right;
#endif
}

UInt128 multiply64(std::uint64_t left, std::uint64_t right)
{
#if defined(_MSC_VER) && defined(_M_X64)
    std::uint64_t high = 0;
    const std::uint64_t low = _umul128(left, right, &high);
    return {high, low};
#elif defined(__GNUC__) || defined(__clang__)
    std::uint64_t low = 0;
    if (!__builtin_mul_overflow(left, right, &low)) return {0, low};
#if defined(__SIZEOF_INT128__)
    using NativeUInt128 = unsigned __int128;
    const NativeUInt128 product = static_cast<NativeUInt128>(left) * right;
    return {static_cast<std::uint64_t>(product >> 64), static_cast<std::uint64_t>(product)};
#else
    bool overflow = false;
    return UInt128::multiply({0, left}, {0, right}, overflow);
#endif
#else
    bool overflow = false;
    return UInt128::multiply({0, left}, {0, right}, overflow);
#endif
}

bool anyMagnitudeBitsBelow(UInt128 value, unsigned count)
{
    if (count == 0) return false;
    if (count < 64) return (value.low & ((UINT64_C(1) << count) - 1)) != 0;
    if (count == 64) return value.low != 0;
    const unsigned highBits = count - 64;
    const std::uint64_t highMask = highBits == 64 ? UINT64_MAX : (UINT64_C(1) << highBits) - 1;
    return value.low != 0 || (value.high & highMask) != 0;
}

bool magnitudeBit(UInt128 value, unsigned bit)
{
    return bit < 64 ? ((value.low >> bit) & 1) != 0 : ((value.high >> (bit - 64)) & 1) != 0;
}

template <class Float>
Float wideIntegerToFloat(const WideInteger& value)
{
    const UInt128 magnitude = value.magnitude;
    if (magnitude == UInt128{}) return Float{};
    constexpr unsigned precision = std::numeric_limits<Float>::digits;
    if constexpr (precision > 64) {
        Float result = std::ldexp(static_cast<Float>(magnitude.high), 64) + static_cast<Float>(magnitude.low);
        return value.negative ? -result : result;
    } else {
        const unsigned bits = magnitude.high
            ? 128 - std::countl_zero(magnitude.high)
            : 64 - std::countl_zero(magnitude.low);
        unsigned shift = bits > precision ? bits - precision : 0;
        std::uint64_t significand;
        if (shift == 0) significand = magnitude.low;
        else if (shift < 64) significand = (magnitude.high << (64 - shift)) | (magnitude.low >> shift);
        else significand = magnitude.high >> (shift - 64);

        if (shift && magnitudeBit(magnitude, shift - 1) &&
            (anyMagnitudeBitsBelow(magnitude, shift - 1) || (significand & 1))) {
            ++significand;
            if constexpr (precision == 64) {
                if (significand == 0) { significand = UINT64_C(1) << 63; ++shift; }
            } else if (significand == (UINT64_C(1) << precision)) {
                significand >>= 1;
                ++shift;
            }
        }

        Float result = std::ldexp(static_cast<Float>(significand), static_cast<int>(shift));
        return value.negative ? -result : result;
    }
}

Decimal wideIntegerToDecimal(const WideInteger& value)
{
    // Preserve Decimal::parse's current overflow behavior for multi-limb values.
    if (value.magnitude.high) return Decimal::parse(value.toString());
    return {value.magnitude, value.negative && !(value.magnitude == UInt128{}), 0};
}

void checkIntegerWidth(const WideInteger& value)
{
    if (fitsIntegerWidth(value)) return;
    const std::string type = std::string(value.isUnsigned ? "uint" : "int") + std::to_string(effectiveWidth(value));
    throw std::runtime_error("Integer overflow for " + type);
}
}

WideInteger addIntegers(WideInteger a, WideInteger b)
{
    WideInteger result;
    result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
    result.isUnsigned = a.isUnsigned || b.isUnsigned;
    if (result.isUnsigned && (a.negative || b.negative)) throw std::runtime_error("Cannot mix negative and unsigned integer values");
    if (a.magnitude.high == 0 && b.magnitude.high == 0) {
        if (a.negative == b.negative) {
            std::uint64_t low = 0;
            const bool carry = add64(a.magnitude.low, b.magnitude.low, low);
            result.magnitude = {static_cast<std::uint64_t>(carry), low};
            result.negative = a.negative;
        } else if (a.magnitude.low < b.magnitude.low) {
            result.magnitude = {0, b.magnitude.low - a.magnitude.low};
            result.negative = b.negative;
        } else {
            result.magnitude = {0, a.magnitude.low - b.magnitude.low};
            result.negative = a.negative;
        }
        checkIntegerWidth(result);
        return result;
    }
    if (a.negative == b.negative) {
        bool overflow = false;
        result.magnitude = UInt128::add(a.magnitude, b.magnitude, overflow);
        if (overflow) throw std::runtime_error("128-bit integer overflow");
        result.negative = a.negative;
    } else if (a.magnitude < b.magnitude) {
        result.magnitude = UInt128::subtract(b.magnitude, a.magnitude);
        result.negative = b.negative;
    } else {
        result.magnitude = UInt128::subtract(a.magnitude, b.magnitude);
        result.negative = a.negative;
    }
    checkIntegerWidth(result);
    return result;
}

WideInteger negate(WideInteger value)
{
    if (!(value.magnitude == UInt128{})) value.negative = !value.negative;
    if (value.bitWidth) checkIntegerWidth(value);
    return value;
}

WideInteger multiplyIntegers(WideInteger a, WideInteger b)
{
    WideInteger result;
    result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
    if (a.magnitude.high == 0 && b.magnitude.high == 0) {
        result.magnitude = multiply64(a.magnitude.low, b.magnitude.low);
    } else {
        bool overflow = false;
        result.magnitude = UInt128::multiply(a.magnitude, b.magnitude, overflow);
        if (overflow) throw std::runtime_error("128-bit integer overflow");
    }
    result.negative = a.negative != b.negative;
    result.isUnsigned = a.isUnsigned || b.isUnsigned;
    if (result.isUnsigned && (a.negative || b.negative)) throw std::runtime_error("Cannot mix negative and unsigned integer values");
    checkIntegerWidth(result);
    return result;
}

WideInteger integerPower(WideInteger base, WideInteger exponent)
{
    if (exponent.negative) throw std::runtime_error("Exponent must be non-negative for integer values");
    WideInteger result{UInt128{0, 1}, false, base.isUnsigned, static_cast<std::uint8_t>(effectiveWidth(base))};
    checkIntegerWidth(result);
    while (!(exponent.magnitude == UInt128{})) {
        if (exponent.magnitude.low & 1) result = multiplyIntegers(result, base);
        UInt128 remainder{};
        exponent.magnitude = UInt128::divide(exponent.magnitude, {0, 2}, remainder);
        if (!(exponent.magnitude == UInt128{})) base = multiplyIntegers(base, base);
    }
    return result;
}

WideInteger applyArithmetic(Operator operation, WideInteger a, WideInteger b)
{
    if (operation == Operator::Add) return addIntegers(a, b);
    if (operation == Operator::Subtract) {
        if (a.magnitude.high == 0 && b.magnitude.high == 0) {
            WideInteger result;
            result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
            result.isUnsigned = a.isUnsigned || b.isUnsigned;
            if (result.isUnsigned && !a.negative && !b.negative) {
                if (a.magnitude.low < b.magnitude.low) throw std::runtime_error("Unsigned integer underflow");
                subtract64(a.magnitude.low, b.magnitude.low, result.magnitude.low);
                checkIntegerWidth(result);
                return result;
            }
            if (a.isUnsigned || b.isUnsigned) throw std::runtime_error("Cannot mix negative and unsigned integer values");
            if (a.negative != b.negative) {
                std::uint64_t low = 0;
                const bool carry = add64(a.magnitude.low, b.magnitude.low, low);
                result.magnitude = {static_cast<std::uint64_t>(carry), low};
                result.negative = a.negative;
            } else if (a.magnitude.low < b.magnitude.low) {
                subtract64(b.magnitude.low, a.magnitude.low, result.magnitude.low);
                result.negative = !a.negative;
            } else {
                subtract64(a.magnitude.low, b.magnitude.low, result.magnitude.low);
                result.negative = a.negative;
            }
            if (result.magnitude == UInt128{}) result.negative = false;
            checkIntegerWidth(result);
            return result;
        }
        if ((a.isUnsigned || b.isUnsigned) && !a.negative && !b.negative) {
            if (a.magnitude < b.magnitude) throw std::runtime_error("Unsigned integer underflow");
            WideInteger result;
            result.magnitude = UInt128::subtract(a.magnitude, b.magnitude);
            result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
            result.isUnsigned = a.isUnsigned || b.isUnsigned;
            checkIntegerWidth(result);
            return result;
        }
        if (a.isUnsigned || b.isUnsigned) throw std::runtime_error("Cannot mix negative and unsigned integer values");
        WideInteger result;
        result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
        if (a.negative != b.negative) {
            bool overflow = false;
            result.magnitude = UInt128::add(a.magnitude, b.magnitude, overflow);
            if (overflow) throw std::runtime_error("128-bit integer overflow");
            result.negative = a.negative;
        } else if (a.magnitude < b.magnitude) {
            result.magnitude = UInt128::subtract(b.magnitude, a.magnitude);
            result.negative = !a.negative;
        } else {
            result.magnitude = UInt128::subtract(a.magnitude, b.magnitude);
            result.negative = a.negative;
        }
        if (result.magnitude == UInt128{}) result.negative = false;
        checkIntegerWidth(result);
        return result;
    }
    if (operation == Operator::Multiply) return multiplyIntegers(a, b);
    if (operation == Operator::Divide) {
        if (b.magnitude == UInt128{}) throw std::runtime_error("Division by zero");
        WideInteger result;
        result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
        UInt128 remainder{};
        result.magnitude = UInt128::divide(a.magnitude, b.magnitude, remainder);
        result.negative = a.negative != b.negative;
        result.isUnsigned = a.isUnsigned || b.isUnsigned;
        if (result.isUnsigned && (a.negative || b.negative)) throw std::runtime_error("Cannot mix negative and unsigned integer values");
        checkIntegerWidth(result);
        return result;
    }
    if (operation == Operator::Remainder) {
        if (b.magnitude == UInt128{}) throw std::runtime_error("Remainder by zero");
        WideInteger result;
        result.bitWidth = static_cast<std::uint8_t>(std::max(effectiveWidth(a), effectiveWidth(b)));
        UInt128 remainder{};
        UInt128::divide(a.magnitude, b.magnitude, remainder);
        result.magnitude = remainder;
        result.negative = a.negative;
        result.isUnsigned = a.isUnsigned || b.isUnsigned;
        if (result.isUnsigned && (a.negative || b.negative)) throw std::runtime_error("Cannot mix negative and unsigned integer values");
        checkIntegerWidth(result);
        return result;
    }
    if (operation == Operator::Power) return integerPower(a, b);
    throw std::runtime_error("Unknown operator");
}

RuntimeValue applyNumericArithmetic(Operator operation, const RuntimeValue& left, const RuntimeValue& right)
{
    const auto* leftInteger = std::get_if<WideInteger>(&left);
    const auto* rightInteger = std::get_if<WideInteger>(&right);
    const auto* leftFloat = std::get_if<float>(&left);
    const auto* rightFloat = std::get_if<float>(&right);
    const auto* leftDouble = std::get_if<double>(&left);
    const auto* rightDouble = std::get_if<double>(&right);
    const auto* leftDecimal = std::get_if<Decimal>(&left);
    const auto* rightDecimal = std::get_if<Decimal>(&right);
    if ((!leftInteger && !leftFloat && !leftDouble && !leftDecimal) || (!rightInteger && !rightFloat && !rightDouble && !rightDecimal))
        throw std::runtime_error("Arithmetic operators require numeric values");
    if (leftInteger && rightInteger) return applyArithmetic(operation, *leftInteger, *rightInteger);

    auto asDecimal = [](const RuntimeValue& value) {
        if (const auto* d = std::get_if<Decimal>(&value)) return *d;
        if (const auto* i = std::get_if<WideInteger>(&value)) return wideIntegerToDecimal(*i);
        if (const auto* f = std::get_if<float>(&value)) return Decimal::fromFloat(*f);
        return Decimal::fromDouble(std::get<double>(value));
    };
    if (leftDecimal || rightDecimal) return decimalArithmetic(operation, asDecimal(left), asDecimal(right));

    const bool useDouble = leftDouble || rightDouble;
    auto asDouble = [](const RuntimeValue& value) {
        if (const auto* d = std::get_if<double>(&value)) return *d;
        if (const auto* f = std::get_if<float>(&value)) return static_cast<double>(*f);
        if (const auto* i = std::get_if<WideInteger>(&value)) return wideIntegerToFloat<double>(*i);
        throw std::runtime_error("Invalid floating-point operand");
    };
    if (!useDouble) {
        const float a = leftFloat ? *leftFloat : static_cast<float>(wideIntegerToFloat<long double>(*leftInteger));
        const float b = rightFloat ? *rightFloat : static_cast<float>(wideIntegerToFloat<long double>(*rightInteger));
        float result;
        if (operation == Operator::Add) result = a + b;
        else if (operation == Operator::Subtract) result = a - b;
        else if (operation == Operator::Multiply) result = a * b;
        else if (operation == Operator::Divide) { if (b == 0) throw std::runtime_error("Division by zero"); result = a / b; }
        else if (operation == Operator::Remainder) { if (b == 0) throw std::runtime_error("Remainder by zero"); result = std::fmod(a, b); }
        else if (operation == Operator::Power) result = std::pow(a, b);
        else throw std::runtime_error("Unknown floating-point operator");
        if (!std::isfinite(result)) throw std::runtime_error("Floating-point overflow");
        return result;
    }
    const double a = asDouble(left), b = asDouble(right);
    double result;
    if (operation == Operator::Add) result = a + b;
    else if (operation == Operator::Subtract) result = a - b;
    else if (operation == Operator::Multiply) result = a * b;
    else if (operation == Operator::Divide) { if (b == 0) throw std::runtime_error("Division by zero"); result = a / b; }
    else if (operation == Operator::Remainder) { if (b == 0) throw std::runtime_error("Remainder by zero"); result = std::fmod(a, b); }
    else if (operation == Operator::Power) result = std::pow(a, b);
    else throw std::runtime_error("Operator '" + std::string(operatorText(operation)) + "' is not supported for floating-point values");
    if (!std::isfinite(result)) throw std::runtime_error("Floating-point overflow");
    return result;
}

int compareIntegers(const WideInteger& a, const WideInteger& b)
{
    if (a.negative != b.negative) return a.negative ? -1 : 1;
    if (a.magnitude.high == 0 && b.magnitude.high == 0) {
        if (a.magnitude.low == b.magnitude.low) return 0;
        const int order = a.magnitude.low < b.magnitude.low ? -1 : 1;
        return a.negative ? -order : order;
    }
    if (a.magnitude == b.magnitude) return 0;
    const int magnitudeOrder = a.magnitude < b.magnitude ? -1 : 1;
    return a.negative ? -magnitudeOrder : magnitudeOrder;
}

bool compareValues(const RuntimeValue& left, const RuntimeValue& right, Operator operation)
{
    int order = 0;
    bool comparable = true;
    const auto isNumeric = [](const RuntimeValue& v) { return std::holds_alternative<WideInteger>(v) || std::holds_alternative<float>(v) || std::holds_alternative<double>(v) || std::holds_alternative<Decimal>(v); };
    if (isNumeric(left) && isNumeric(right) && (std::holds_alternative<Decimal>(left) || std::holds_alternative<Decimal>(right))) {
        auto asDecimal = [](const RuntimeValue& v) {
            if (const auto* d = std::get_if<Decimal>(&v)) return *d;
            if (const auto* i = std::get_if<WideInteger>(&v)) return wideIntegerToDecimal(*i);
            if (const auto* f = std::get_if<float>(&v)) return Decimal::fromFloat(*f);
            return Decimal::fromDouble(std::get<double>(v));
        };
        order = asDecimal(left).compare(asDecimal(right));
    } else if (isNumeric(left) && isNumeric(right) && (std::holds_alternative<float>(left) || std::holds_alternative<double>(left) || std::holds_alternative<float>(right) || std::holds_alternative<double>(right))) {
        auto asDouble = [](const RuntimeValue& v) {
            if (const auto* d = std::get_if<double>(&v)) return *d;
            if (const auto* f = std::get_if<float>(&v)) return static_cast<double>(*f);
            return wideIntegerToFloat<double>(std::get<WideInteger>(v));
        };
        const double a = asDouble(left), b = asDouble(right);
        order = a == b ? 0 : (a < b ? -1 : 1);
    } else if ((isNumeric(left) || isNumeric(right)) &&
               !(std::holds_alternative<WideInteger>(left) && std::holds_alternative<WideInteger>(right))) comparable = false;
    else if (const auto* a = std::get_if<WideInteger>(&left)) {
        if (const auto* b = std::get_if<WideInteger>(&right)) order = compareIntegers(*a, *b);
        else comparable = false;
    } else if (const auto* a = std::get_if<std::u16string>(&left)) {
        if (const auto* b = std::get_if<std::u16string>(&right)) order = a->compare(*b);
        else comparable = false;
    } else if (const auto* a = std::get_if<char16_t>(&left)) {
        if (const auto* b = std::get_if<char16_t>(&right)) order = *a == *b ? 0 : (*a < *b ? -1 : 1);
        else comparable = false;
    } else if (const auto* a = std::get_if<bool>(&left)) {
        if (const auto* b = std::get_if<bool>(&right)) order = *a == *b ? 0 : (*a ? 1 : -1);
        else comparable = false;
    }
    if (operation == Operator::Equal) return comparable && order == 0;
    if (operation == Operator::NotEqual) return !comparable || order != 0;
    if (!comparable || std::holds_alternative<bool>(left)) throw std::runtime_error("Values do not support ordered comparison");
    if (operation == Operator::Less) return order < 0;
    if (operation == Operator::LessEqual) return order <= 0;
    if (operation == Operator::Greater) return order > 0;
    if (operation == Operator::GreaterEqual) return order >= 0;
    throw std::runtime_error("Unknown comparison operator");
}

bool requireBoolean(const RuntimeValue& value, const std::string& context)
{
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean;
    throw std::runtime_error(context + " must be bool");
}

RuntimeValue validateValue(RuntimeValue value, std::string_view type, const std::string& name)
{
    if (type == "any") return cloneValue(value);
    if (type == "array") {
        if (!std::holds_alternative<std::shared_ptr<RuntimeArray>>(value)) throw std::runtime_error("Value for '" + name + "' must be an array");
        return value;
    }
    if (type.ends_with("[]")) {
        auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&value);
        if (!array || !*array) throw std::runtime_error("Value for '" + name + "' must be " + std::string(type));
        const std::string elementType(type.substr(0, type.size() - 2));
        if ((*array)->elementType == elementType) return value;
        ensureUniqueArray(*array);
        for (auto& element : (*array)->elements) element = validateValue(std::move(element), elementType, name + " element");
        (*array)->elementType = elementType;
        return value;
    }
    const bool numeric = std::holds_alternative<WideInteger>(value) || std::holds_alternative<float>(value) ||
        std::holds_alternative<double>(value) || std::holds_alternative<Decimal>(value);
    if (type == "float" || type == "double" || type == "decimal") {
        if (!numeric) throw std::runtime_error("Value for '" + name + "' must be numeric");
        if (type == "float") {
            float converted;
            if (const auto* i = std::get_if<WideInteger>(&value)) converted = static_cast<float>(wideIntegerToFloat<long double>(*i));
            else if (const auto* f = std::get_if<float>(&value)) converted = *f;
            else if (const auto* d = std::get_if<double>(&value)) converted = static_cast<float>(*d);
            else converted = static_cast<float>(std::get<Decimal>(value).toLongDouble());
            if (!std::isfinite(converted)) throw std::runtime_error("Value for '" + name + "' is outside the range of float");
            return converted;
        }
        if (type == "double") {
            double converted;
            if (const auto* i = std::get_if<WideInteger>(&value)) converted = wideIntegerToFloat<double>(*i);
            else if (const auto* f = std::get_if<float>(&value)) converted = *f;
            else if (const auto* d = std::get_if<double>(&value)) converted = *d;
            else converted = static_cast<double>(std::get<Decimal>(value).toLongDouble());
            if (!std::isfinite(converted)) throw std::runtime_error("Value for '" + name + "' is outside the range of double");
            return converted;
        }
        if (const auto* d = std::get_if<Decimal>(&value)) return *d;
        if (const auto* i = std::get_if<WideInteger>(&value)) return wideIntegerToDecimal(*i);
        if (const auto* f = std::get_if<float>(&value)) return Decimal::fromFloat(*f);
        return Decimal::fromDouble(std::get<double>(value));
    }
    if (type == "string") {
        if (const auto* typeName = std::get_if<std::string>(&value)) return utf8ToUtf16(*typeName);
        if (!std::holds_alternative<std::u16string>(value)) throw std::runtime_error("Value for '" + name + "' must be string");
        return value;
    }
    if (type == "char") {
        if (!std::holds_alternative<char16_t>(value)) throw std::runtime_error("Value for '" + name + "' must be char");
        return value;
    }
    if (type == "bool") {
        if (!std::holds_alternative<bool>(value)) throw std::runtime_error("Value for '" + name + "' must be bool");
        return value;
    }
    WideInteger integer;
    if (const auto* source = std::get_if<WideInteger>(&value)) {
        integer = *source;
    } else if (const auto* decimal = std::get_if<Decimal>(&value)) {
        integer.magnitude = decimal->coefficient;
        for (unsigned i = 0; i < decimal->scale; ++i) {
            UInt128 remainder{};
            integer.magnitude = UInt128::divide(integer.magnitude, {0, 10}, remainder);
        }
        integer.negative = decimal->negative && !(integer.magnitude == UInt128{});
    } else if (const auto* floating = std::get_if<float>(&value)) {
        const long double number = std::trunc(static_cast<long double>(*floating));
        const long double upper = std::ldexp(1.0L, type.starts_with("uint") ? 128 : 127);
        if (!std::isfinite(number) || (type.starts_with("uint") ? (number < 0 || number >= upper) : (number < -upper || number >= upper)))
            throw std::runtime_error("Numeric conversion is outside the 128-bit integer range");
        std::ostringstream text; text << std::fixed << std::setprecision(0) << number;
        const std::string digits = text.str();
        const bool negative = !digits.empty() && digits.front() == '-';
        integer.magnitude = UInt128::parse(negative ? digits.substr(1) : digits);
        integer.negative = negative && !(integer.magnitude == UInt128{});
    } else if (const auto* floating = std::get_if<double>(&value)) {
        const long double number = std::trunc(static_cast<long double>(*floating));
        const long double upper = std::ldexp(1.0L, type.starts_with("uint") ? 128 : 127);
        if (!std::isfinite(number) || (type.starts_with("uint") ? (number < 0 || number >= upper) : (number < -upper || number >= upper)))
            throw std::runtime_error("Numeric conversion is outside the 128-bit integer range");
        std::ostringstream text; text << std::fixed << std::setprecision(0) << number;
        const std::string digits = text.str();
        const bool negative = !digits.empty() && digits.front() == '-';
        integer.magnitude = UInt128::parse(negative ? digits.substr(1) : digits);
        integer.negative = negative && !(integer.magnitude == UInt128{});
    } else {
        throw std::runtime_error("Value for '" + name + "' must be numeric");
    }
    const bool isUnsigned = type.starts_with("uint");
    if (integer.negative && isUnsigned) throw std::runtime_error("Unsigned integer cannot be negative");
    const unsigned width = type == "int" || type == "uint" ? 32 : detail::integerTypeWidth(type, isUnsigned);
    integer.isUnsigned = isUnsigned;
    integer.bitWidth = static_cast<std::uint8_t>(width);
    if (!fitsIntegerWidth(integer))
        throw std::runtime_error("Value for '" + name + "' is outside the range of " + std::string(type));
    return integer;
}

RuntimeValue cloneValue(const RuntimeValue& value)
{
    return value;
}

void ensureUniqueArray(std::shared_ptr<RuntimeArray>& array)
{
    if (array && array.use_count() != 1) array = std::make_shared<RuntimeArray>(*array);
}

std::string stringify(const RuntimeValue& value)
{
    if (const auto* integer = std::get_if<WideInteger>(&value)) return integer->toString();
    if (const auto* f = std::get_if<float>(&value)) { std::ostringstream output; output << std::setprecision(std::numeric_limits<float>::max_digits10) << *f; return output.str(); }
    if (const auto* d = std::get_if<double>(&value)) { std::ostringstream output; output << std::setprecision(std::numeric_limits<double>::max_digits10) << *d; return output.str(); }
    if (const auto* decimal = std::get_if<Decimal>(&value)) return decimal->toString();
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean ? "true" : "false";
    if (const auto* typeName = std::get_if<std::string>(&value)) return *typeName;
    if (const auto* string = std::get_if<std::u16string>(&value)) return utf16ToUtf8(*string);
    if (const auto* character = std::get_if<char16_t>(&value)) return utf16ToUtf8(std::u16string(1, *character));
    if (const auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&value)) {
        if (!*array) return "[]";
        std::string result = "[";
        for (std::size_t i = 0; i < (*array)->elements.size(); ++i) {
            if (i) result += ", ";
            result += stringify((*array)->elements[i]);
        }
        return result + "]";
    }
    throw std::runtime_error("Void function has no printable value");
}

rift::fmt::Argument formatArgument(const RuntimeValue& value)
{
    if (const auto* integer = std::get_if<WideInteger>(&value)) return {integer->toString(), true, *integer};
    return {stringify(value), false, {}};
}
}
