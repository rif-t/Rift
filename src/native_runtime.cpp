#include "native_runtime.h"
#include "interpreter_internal.h"
#include "builtin_utils.h"
#include "fmt.h"

#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace rift::native {
using namespace rift::runtime;

[[noreturn]] void throwAt(std::size_t line, std::size_t column, const std::string& message)
{
    if (message.starts_with("at line ")) throw std::runtime_error(message);
    throw std::runtime_error("at line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + message);
}

[[noreturn]] void throwAt(std::size_t line, std::size_t column, const char* message)
{
    throwAt(line, column, std::string(message));
}

[[noreturn]] void failRuntime(const char* message)
{
    throw std::runtime_error(message);
}

namespace {
WideInteger integerFromBits(unsigned bits, bool isUnsigned, bool negative = false, bool maximum = true)
{
    WideInteger value;
    value.isUnsigned = isUnsigned;
    value.bitWidth = static_cast<std::uint8_t>(bits);
    if (isUnsigned && !maximum) return value;
    value.negative = negative && !isUnsigned;
    if (bits == 128) {
        if (isUnsigned) value.magnitude = {UINT64_MAX, UINT64_MAX};
        else value.magnitude = negative ? UInt128{UINT64_C(1) << 63, 0} : UInt128{(UINT64_C(1) << 63) - 1, UINT64_MAX};
    } else if (bits == 64) {
        if (isUnsigned) value.magnitude.low = UINT64_MAX;
        else value.magnitude.low = negative ? (UINT64_C(1) << 63) : (UINT64_C(1) << 63) - 1;
    } else {
        const unsigned magnitudeBits = isUnsigned ? bits : bits - 1;
        value.magnitude.low = (UINT64_C(1) << magnitudeBits) - (maximum ? 1 : 0);
    }
    return value;
}

std::size_t typeSize(const std::string& type)
{
    if (type.ends_with("[]")) return 8;
    if (type == "bool" || type == "int8" || type == "uint8") return 1;
    if (type == "char") return 2;
    if (type == "int16" || type == "uint16") return 2;
    if (type == "int" || type == "int32" || type == "uint32" || type == "float") return 4;
    if (type == "int64" || type == "uint64" || type == "double") return 8;
    if (type == "int128" || type == "uint128" || type == "decimal") return 16;
    if (type == "string") return 8;
    throw std::runtime_error("std.types.sizeof does not support type '" + type + "'");
}
}

RuntimeValue boxI8(std::int8_t value)
{
    return boxSigned(static_cast<std::int64_t>(value), 8);
}

RuntimeValue boxI16(std::int16_t value)
{
    return boxSigned(static_cast<std::int64_t>(value), 16);
}

RuntimeValue boxI32(std::int32_t value)
{
    const bool negative = value < 0;
    const std::uint64_t magnitude = negative
        ? static_cast<std::uint64_t>(-static_cast<std::int64_t>(value))
        : static_cast<std::uint64_t>(value);
    return WideInteger{UInt128{0, magnitude}, negative, false, 32};
}

RuntimeValue boxI64(std::int64_t value)
{
    const bool negative = value < 0;
    const std::uint64_t magnitude = negative
        ? (std::uint64_t{0} - static_cast<std::uint64_t>(value))
        : static_cast<std::uint64_t>(value);
    return WideInteger{UInt128{0, magnitude}, negative, false, 64};
}

RuntimeValue boxI128(NativeI128 value)
{
    return WideInteger{value.magnitude(), value.isNegative(), false, 128};
}

RuntimeValue boxU8(std::uint8_t value)
{
    return WideInteger{UInt128{0, value}, false, true, 8};
}

RuntimeValue boxU16(std::uint16_t value)
{
    return WideInteger{UInt128{0, value}, false, true, 16};
}

RuntimeValue boxU32(std::uint32_t value)
{
    return WideInteger{UInt128{0, value}, false, true, 32};
}

RuntimeValue boxU64(std::uint64_t value)
{
    return WideInteger{UInt128{0, value}, false, true, 64};
}

RuntimeValue boxU128(UInt128 value)
{
    return WideInteger{value, false, true, 128};
}

RuntimeValue boxSigned(std::int64_t value, unsigned bits)
{
    const bool negative = value < 0;
    const std::uint64_t magnitude = negative
        ? (std::uint64_t{0} - static_cast<std::uint64_t>(value))
        : static_cast<std::uint64_t>(value);
    return WideInteger{UInt128{0, magnitude}, negative, false, static_cast<std::uint8_t>(bits)};
}

RuntimeValue boxUnsigned(std::uint64_t value, unsigned bits)
{
    return WideInteger{UInt128{0, value}, false, true, static_cast<std::uint8_t>(bits)};
}

std::int8_t unboxI8(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int8", name);
    const auto& i = std::get<WideInteger>(checked);
    return i.negative
        ? static_cast<std::int8_t>(-static_cast<std::int64_t>(i.magnitude.low))
        : static_cast<std::int8_t>(i.magnitude.low);
}

std::int16_t unboxI16(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int16", name);
    const auto& i = std::get<WideInteger>(checked);
    return i.negative
        ? static_cast<std::int16_t>(-static_cast<std::int64_t>(i.magnitude.low))
        : static_cast<std::int16_t>(i.magnitude.low);
}

std::int32_t unboxI32(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int32", name);
    const auto& i = std::get<WideInteger>(checked);
    return i.negative
        ? static_cast<std::int32_t>(-static_cast<std::int64_t>(i.magnitude.low))
        : static_cast<std::int32_t>(i.magnitude.low);
}

std::int64_t unboxI64(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int64", name);
    const auto& i = std::get<WideInteger>(checked);
    return i.negative
        ? static_cast<std::int64_t>(std::uint64_t{0} - i.magnitude.low)
        : static_cast<std::int64_t>(i.magnitude.low);
}

NativeI128 unboxI128(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int128", name);
    const auto& i = std::get<WideInteger>(checked);
    return NativeI128::fromMagnitude(i.magnitude, i.negative);
}

std::uint8_t unboxU8(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "uint8", name);
    return static_cast<std::uint8_t>(std::get<WideInteger>(checked).magnitude.low);
}

std::uint16_t unboxU16(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "uint16", name);
    return static_cast<std::uint16_t>(std::get<WideInteger>(checked).magnitude.low);
}

std::uint32_t unboxU32(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "uint32", name);
    return static_cast<std::uint32_t>(std::get<WideInteger>(checked).magnitude.low);
}

std::uint64_t unboxU64(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "uint64", name);
    return std::get<WideInteger>(checked).magnitude.low;
}

UInt128 unboxU128(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "uint128", name);
    return std::get<WideInteger>(checked).magnitude;
}

float unboxF32(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "float", name);
    return std::get<float>(checked);
}

double unboxF64(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "double", name);
    return std::get<double>(checked);
}

Decimal unboxDecimal(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "decimal", name);
    return std::get<Decimal>(checked);
}

Decimal decimalFromSigned(std::int64_t value)
{
    const bool negative = value < 0;
    const std::uint64_t mag = negative ? (std::uint64_t{0} - static_cast<std::uint64_t>(value)) : static_cast<std::uint64_t>(value);
    return Decimal{UInt128{0, mag}, negative, 0};
}

Decimal decimalFromUnsigned(std::uint64_t value)
{
    return Decimal{UInt128{0, value}, false, 0};
}

Decimal decimalFromI128(NativeI128 value)
{
    const UInt128 mag = value.magnitude();
    if (mag.high) return Decimal::parse((value.isNegative() ? "-" : "") + mag.toString());
    return Decimal{mag, value.isNegative() && mag != UInt128{}, 0};
}

Decimal decimalFromU128(UInt128 value)
{
    if (value.high) return Decimal::parse(value.toString());
    return Decimal{value, false, 0};
}

double i128ToDouble(NativeI128 value)
{
    const RuntimeValue v = validateValue(boxI128(value), "double", "conversion");
    return std::get<double>(v);
}

double u128ToDouble(UInt128 value)
{
    const RuntimeValue v = validateValue(boxU128(value), "double", "conversion");
    return std::get<double>(v);
}

float i128ToFloat(NativeI128 value, const char* name)
{
    const RuntimeValue v = validateValue(boxI128(value), "float", name);
    return std::get<float>(v);
}

float u128ToFloat(UInt128 value, const char* name)
{
    const RuntimeValue v = validateValue(boxU128(value), "float", name);
    return std::get<float>(v);
}

float decimalToFloat(const Decimal& value, const char* name)
{
    const float converted = static_cast<float>(value.toLongDouble());
    if (!std::isfinite(converted)) throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of float");
    return converted;
}

double decimalToDouble(const Decimal& value, const char* name)
{
    const double converted = static_cast<double>(value.toLongDouble());
    if (!std::isfinite(converted)) throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of double");
    return converted;
}

bool unboxBool(const RuntimeValue& value, const char* context)
{
    return requireBoolean(value, context);
}

char16_t unboxChar(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "char", name);
    return std::get<char16_t>(checked);
}

std::u16string unboxString(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "string", name);
    return std::get<std::u16string>(checked);
}

RuntimeValue validate(RuntimeValue value, std::string_view type, const char* name)
{
    return validateValue(std::move(value), type, name);
}

RuntimeValue applyNumeric(Operator op, const RuntimeValue& left, const RuntimeValue& right)
{
    return applyNumericArithmetic(op, left, right);
}

RuntimeValue addValues(Operator op, RuntimeValue left, RuntimeValue right)
{
    if (op == Operator::Add &&
        (std::holds_alternative<std::u16string>(left) || std::holds_alternative<char16_t>(left)) &&
        (std::holds_alternative<std::u16string>(right) || std::holds_alternative<char16_t>(right))) {
        std::u16string combined;
        if (auto* text = std::get_if<std::u16string>(&left)) combined = std::move(*text);
        else combined.push_back(std::get<char16_t>(left));
        if (const auto* text = std::get_if<std::u16string>(&right)) {
            combined.reserve(combined.size() + text->size());
            combined.append(*text);
        } else {
            combined.push_back(std::get<char16_t>(right));
        }
        return combined;
    }
    return applyNumericArithmetic(op, left, right);
}

RuntimeValue compoundAddAssign(RuntimeValue current, RuntimeValue right)
{
    if (std::holds_alternative<std::u16string>(current) &&
        (std::holds_alternative<std::u16string>(right) || std::holds_alternative<char16_t>(right))) {
        std::u16string combined = std::move(std::get<std::u16string>(current));
        if (const auto* text = std::get_if<std::u16string>(&right)) {
            combined.reserve(combined.size() + text->size());
            combined.append(*text);
        } else {
            combined.push_back(std::get<char16_t>(right));
        }
        return combined;
    }
    return applyNumericArithmetic(Operator::Add, current, right);
}

RuntimeValue negateVal(const RuntimeValue& value)
{
    if (std::holds_alternative<float>(value)) return -std::get<float>(value);
    if (std::holds_alternative<double>(value)) return -std::get<double>(value);
    if (std::holds_alternative<Decimal>(value)) {
        auto decimal = std::get<Decimal>(value);
        if (!(decimal.coefficient == UInt128{})) decimal.negative = !decimal.negative;
        return decimal;
    }
    if (!std::holds_alternative<WideInteger>(value))
        throw std::runtime_error("Only numeric values can be negated");
    auto integer = std::get<WideInteger>(value);
    if (integer.isUnsigned) throw std::runtime_error("Unsigned integer values cannot be negated");
    return negate(integer);
}

bool compare(const RuntimeValue& left, const RuntimeValue& right, Operator op)
{
    return compareValues(left, right, op);
}

bool requireBool(const RuntimeValue& value, const char* context)
{
    return requireBoolean(value, context);
}

RuntimeValue cloneVal(const RuntimeValue& value)
{
    return cloneValue(value);
}

std::string valueTypeName(const RuntimeValue& value)
{
    if (const auto* integer = std::get_if<WideInteger>(&value)) {
        const unsigned bits = integer->bitWidth ? integer->bitWidth : 32;
        return std::string(integer->isUnsigned ? "uint" : "int") + std::to_string(bits);
    }
    if (std::holds_alternative<float>(value)) return "float";
    if (std::holds_alternative<double>(value)) return "double";
    if (std::holds_alternative<Decimal>(value)) return "decimal";
    if (std::holds_alternative<bool>(value)) return "bool";
    if (const auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&value)) return (*array)->elementType + "[]";
    if (std::holds_alternative<std::u16string>(value)) return "string";
    if (std::holds_alternative<char16_t>(value)) return "char";
    return "void";
}

std::string inferType(const RuntimeValue& value)
{
    if (const auto* integer = std::get_if<WideInteger>(&value)) {
        const unsigned bits = integer->bitWidth ? integer->bitWidth : 32;
        if (integer->isUnsigned) {
            switch (bits) {
            case 8: return "uint8";
            case 16: return "uint16";
            case 32: return "uint32";
            case 64: return "uint64";
            case 128: return "uint128";
            default: return "uint" + std::to_string(bits);
            }
        }
        switch (bits) {
        case 8: return "int8";
        case 16: return "int16";
        case 32: return "int";
        case 64: return "int64";
        case 128: return "int128";
        default: return "int" + std::to_string(bits);
        }
    }
    if (std::holds_alternative<float>(value)) return "float";
    if (std::holds_alternative<double>(value)) return "double";
    if (std::holds_alternative<Decimal>(value)) return "decimal";
    if (std::holds_alternative<bool>(value)) return "bool";
    if (const auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&value))
        return (*array)->elementType + "[]";
    if (std::holds_alternative<std::u16string>(value)) return "string";
    if (std::holds_alternative<char16_t>(value)) return "char";
    throw std::runtime_error("Cannot infer a type from a void value");
}

RuntimeValue makeArray(std::string_view elementType, std::vector<RuntimeValue> items)
{
    auto array = std::make_shared<RuntimeArray>();
    array->elementType = std::string(elementType);
    array->elements.reserve(items.size());
    for (auto& item : items) {
        if (array->elementType.empty()) array->elementType = valueTypeName(item);
        array->elements.push_back(validateValue(std::move(item), array->elementType, "array element"));
    }
    return array;
}

std::uint64_t toLoopCount(const RuntimeValue& value, const char* purpose)
{
    const auto* integer = std::get_if<WideInteger>(&value);
    if (!integer || integer->negative || integer->magnitude.high != 0)
        throw std::runtime_error(std::string(purpose) + " must be a non-negative integer no larger than uint64");
    return integer->magnitude.low;
}

void setLoopLimit(std::vector<LoopState>& loops, std::string_view target, const RuntimeValue& value)
{
    const std::uint64_t count = toLoopCount(value, "Loop limit");
    auto& state = findLoop(loops, target, "limit");
    state.hasLimit = true;
    state.limit = count;
}

void skipLoop(std::vector<LoopState>& loops, std::string_view target, const RuntimeValue& value)
{
    auto& state = findLoop(loops, target, "skip");
    if (!state.supportsRestartSkip) throw std::runtime_error("skip is only available for for loops");
    const std::uint64_t count = toLoopCount(value, "loop.skip count");
    if (count > std::numeric_limits<std::uint64_t>::max() - state.skipsRemaining)
        throw std::runtime_error("loop.skip count overflow");
    state.skipsRemaining += count;
}

RuntimeValue indexGet(const RuntimeValue& arrayValue, const std::vector<RuntimeValue>& indices)
{
    RuntimeValue value = cloneValue(arrayValue);
    for (const auto& indexValue : indices) {
        auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&value);
        if (!array || !*array) throw std::runtime_error("Cannot index a non-array value");
        const auto index = toLoopCount(indexValue, "Array index");
        if (index >= (*array)->elements.size()) throw std::runtime_error("Array index out of range");
        value = cloneValue((*array)->elements[static_cast<std::size_t>(index)]);
    }
    return value;
}

RuntimeValue indexGet1(const RuntimeValue& arrayValue, const RuntimeValue& indexValue)
{
    const auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    if (!array || !*array) throw std::runtime_error("Cannot index a non-array value");
    const auto index = toLoopCount(indexValue, "Array index");
    if (index >= (*array)->elements.size()) throw std::runtime_error("Array index out of range");
    return cloneValue((*array)->elements[static_cast<std::size_t>(index)]);
}

void indexSet(RuntimeValue& arrayValue, const std::vector<RuntimeValue>& indices, RuntimeValue assigned)
{
    auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    if (!array || !*array) throw std::runtime_error("Cannot index a non-array value");
    for (std::size_t i = 0; i < indices.size(); ++i) {
        ensureUniqueArray(*array);
        const auto index = toLoopCount(indices[i], "Array index");
        if (index >= (*array)->elements.size()) throw std::runtime_error("Array index out of range");
        auto& element = (*array)->elements[static_cast<std::size_t>(index)];
        if (i + 1 == indices.size()) {
            element = validateValue(std::move(assigned), (*array)->elementType, "array element");
        } else {
            array = std::get_if<std::shared_ptr<RuntimeArray>>(&element);
            if (!array || !*array) throw std::runtime_error("Cannot index a non-array value");
        }
    }
}

void indexSet1(RuntimeValue& arrayValue, const RuntimeValue& indexValue, RuntimeValue assigned)
{
    auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    if (!array || !*array) throw std::runtime_error("Cannot index a non-array value");
    ensureUniqueArray(*array);
    const auto index = toLoopCount(indexValue, "Array index");
    if (index >= (*array)->elements.size()) throw std::runtime_error("Array index out of range");
    (*array)->elements[static_cast<std::size_t>(index)] = validateValue(std::move(assigned), (*array)->elementType, "array element");
}

RuntimeValue boxArrayI32(const CowArray<std::int32_t>& arr)
{
    if (!arr.block) return std::monostate{};
    auto out = std::make_shared<RuntimeArray>();
    out->elementType = "int32";
    out->elements.reserve(arr.block->elements.size());
    for (std::int32_t v : arr.block->elements) out->elements.push_back(boxI32(v));
    return out;
}

RuntimeValue boxArrayI64(const CowArray<std::int64_t>& arr)
{
    if (!arr.block) return std::monostate{};
    auto out = std::make_shared<RuntimeArray>();
    out->elementType = "int64";
    out->elements.reserve(arr.block->elements.size());
    for (std::int64_t v : arr.block->elements) out->elements.push_back(boxI64(v));
    return out;
}

RuntimeValue boxArrayF64(const CowArray<double>& arr)
{
    if (!arr.block) return std::monostate{};
    auto out = std::make_shared<RuntimeArray>();
    out->elementType = "double";
    out->elements.reserve(arr.block->elements.size());
    for (double v : arr.block->elements) out->elements.push_back(v);
    return out;
}

CowArray<std::int32_t> unboxArrayI32(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int32[]", name);
    const auto& arr = std::get<std::shared_ptr<RuntimeArray>>(checked);
    std::vector<std::int32_t> items;
    items.reserve(arr->elements.size());
    for (const auto& elem : arr->elements) items.push_back(unboxI32(elem, "array element"));
    return CowArray<std::int32_t>(std::move(items));
}

CowArray<std::int64_t> unboxArrayI64(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "int64[]", name);
    const auto& arr = std::get<std::shared_ptr<RuntimeArray>>(checked);
    std::vector<std::int64_t> items;
    items.reserve(arr->elements.size());
    for (const auto& elem : arr->elements) items.push_back(unboxI64(elem, "array element"));
    return CowArray<std::int64_t>(std::move(items));
}

CowArray<double> unboxArrayF64(const RuntimeValue& value, const char* name)
{
    const RuntimeValue checked = validateValue(value, "double[]", name);
    const auto& arr = std::get<std::shared_ptr<RuntimeArray>>(checked);
    std::vector<double> items;
    items.reserve(arr->elements.size());
    for (const auto& elem : arr->elements) items.push_back(unboxF64(elem, "array element"));
    return CowArray<double>(std::move(items));
}

void appendItem(RuntimeValue& arrayValue, std::string_view varType, bool isConst, const char* varName, RuntimeValue item)
{
    if (isConst) throw std::runtime_error(std::string("Cannot mutate const array: ") + varName);
    auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    if ((!array || !*array) && std::holds_alternative<std::monostate>(arrayValue) && varType.ends_with("[]")) {
        auto initialized = std::make_shared<RuntimeArray>();
        initialized->elementType = std::string(varType.substr(0, varType.size() - 2));
        arrayValue = std::move(initialized);
        array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    }
    if (!array || !*array) throw std::runtime_error("append receiver must be an array");
    if ((*array)->elementType.empty()) (*array)->elementType = valueTypeName(item);
    item = validateValue(std::move(item), (*array)->elementType, "array element");
    ensureUniqueArray(*array);
    (*array)->elements.push_back(std::move(item));
}

RuntimeValue arrayLength(const RuntimeValue& arrayValue)
{
    const auto* array = std::get_if<std::shared_ptr<RuntimeArray>>(&arrayValue);
    if (!array || !*array) throw std::runtime_error("length requires an array");
    return WideInteger{UInt128{0, (*array)->elements.size()}, false, false};
}

RuntimeValue typeBuiltin(FastCall call, const std::vector<RuntimeValue>& args)
{
    const std::string_view name = typeBuiltinName(call);
    const auto requireCount = [&args, name](std::size_t count) {
        if (args.size() != count)
            throw std::runtime_error("std.types." + std::string(name) + " expects " + std::to_string(count) + " argument(s)");
    };
    const auto requireType = [&args]() -> std::string {
        if (!std::holds_alternative<std::string>(args[0])) throw std::runtime_error("Expected a type name or string");
        return std::get<std::string>(args[0]);
    };
    if (call == FastCall::ToString) { requireCount(1); return utf8ToUtf16(stringify(args[0])); }
    if (isTypeOfBuiltin(call)) { requireCount(1); return valueTypeName(args[0]); }
    if (call == FastCall::IsInteger) { requireCount(1); return std::holds_alternative<WideInteger>(args[0]); }
    if (call == FastCall::IsNumeric) {
        requireCount(1);
        return std::holds_alternative<WideInteger>(args[0]) || std::holds_alternative<float>(args[0]) ||
            std::holds_alternative<double>(args[0]) || std::holds_alternative<Decimal>(args[0]);
    }
    if (call == FastCall::IsBool) { requireCount(1); return std::holds_alternative<bool>(args[0]); }
    if (call == FastCall::SizeOf || call == FastCall::Sizeof) {
        requireCount(1);
        const std::string type = std::holds_alternative<std::string>(args[0]) ? requireType() : valueTypeName(args[0]);
        return WideInteger{UInt128{0, typeSize(type)}, false, true};
    }
    if (call == FastCall::MaxValue || call == FastCall::MinValue) {
        requireCount(1);
        const bool maximum = call == FastCall::MaxValue;
        const std::string type = std::holds_alternative<std::string>(args[0]) ? requireType() : valueTypeName(args[0]);
        if (type == "bool") return maximum;
        if (type == "char") return WideInteger{UInt128{0, maximum ? 0xffffu : 0u}, false, true};
        if (type == "string") return WideInteger{UInt128{0, maximum ? UINT32_MAX : 0u}, false, true};
        if (type == "float") return maximum ? std::numeric_limits<float>::max() : -std::numeric_limits<float>::max();
        if (type == "double") return maximum ? std::numeric_limits<double>::max() : -std::numeric_limits<double>::max();
        if (type == "decimal") return Decimal{{maximum ? (UINT64_C(1) << 63) - 1 : UINT64_C(1) << 63, maximum ? UINT64_MAX : 0}, !maximum, 0};
        const bool isUnsigned = type.starts_with("uint");
        if (type == "int") return integerFromBits(32, false, !maximum, maximum);
        if (type != "uint8" && type != "uint16" && type != "uint32" && type != "uint64" && type != "uint128" &&
            type != "int8" && type != "int16" && type != "int32" && type != "int64" && type != "int128")
            throw std::runtime_error("Unknown numeric type: " + type);
        const unsigned bits = static_cast<unsigned>(std::stoi(type.substr(isUnsigned ? 4 : 3)));
        return integerFromBits(bits, isUnsigned, !maximum, maximum);
    }
    std::string_view conversionType;
    switch (call) {
    case FastCall::ToInt: conversionType = "int"; break;
    case FastCall::ToUint: conversionType = "uint32"; break;
    case FastCall::ToFloat: conversionType = "float"; break;
    case FastCall::ToDouble: conversionType = "double"; break;
    case FastCall::ToDecimal: conversionType = "decimal"; break;
    case FastCall::ToInt8: conversionType = "int8"; break;
    case FastCall::ToInt16: conversionType = "int16"; break;
    case FastCall::ToInt32: conversionType = "int32"; break;
    case FastCall::ToInt64: conversionType = "int64"; break;
    case FastCall::ToInt128: conversionType = "int128"; break;
    case FastCall::ToUInt8: conversionType = "uint8"; break;
    case FastCall::ToUInt16: conversionType = "uint16"; break;
    case FastCall::ToUInt32: conversionType = "uint32"; break;
    case FastCall::ToUInt64: conversionType = "uint64"; break;
    case FastCall::ToUInt128: conversionType = "uint128"; break;
    default: break;
    }
    if (!conversionType.empty()) {
        requireCount(1);
        return validateValue(args[0], conversionType, "conversion");
    }
    throw std::runtime_error("Unknown std.types function: " + std::string(name));
}

void printValues(bool newline, const std::vector<RuntimeValue>& values)
{
    std::string output;
    if (!values.empty() && std::holds_alternative<std::u16string>(values.front())) {
        std::vector<rift::fmt::Argument> formatArguments;
        formatArguments.reserve(values.size() - 1);
        for (std::size_t i = 1; i < values.size(); ++i) formatArguments.push_back(formatArgument(values[i]));
        output = rift::fmt::format(utf16ToUtf8(std::get<std::u16string>(values.front())), formatArguments);
    } else {
        for (const auto& value : values) output += stringify(value);
    }
    rift::fmt::write(output, newline);
}

void printEmpty(bool newline)
{
    rift::fmt::write("", newline);
}

void printBool(bool newline, bool value)
{
    rift::fmt::write(value ? "true" : "false", newline);
}

void printI8(bool newline, std::int8_t value)
{
    rift::fmt::write(std::to_string(static_cast<int>(value)), newline);
}

void printI16(bool newline, std::int16_t value)
{
    rift::fmt::write(std::to_string(static_cast<int>(value)), newline);
}

void printI32(bool newline, std::int32_t value)
{
    rift::fmt::write(std::to_string(value), newline);
}

void printI64(bool newline, std::int64_t value)
{
    rift::fmt::write(std::to_string(value), newline);
}

void printI128(bool newline, NativeI128 value)
{
    const UInt128 mag = value.magnitude();
    std::string text = (value.isNegative() && mag != UInt128{} ? "-" : "") + mag.toString();
    rift::fmt::write(text, newline);
}

void printU8(bool newline, std::uint8_t value)
{
    rift::fmt::write(std::to_string(static_cast<unsigned>(value)), newline);
}

void printU16(bool newline, std::uint16_t value)
{
    rift::fmt::write(std::to_string(static_cast<unsigned>(value)), newline);
}

void printU32(bool newline, std::uint32_t value)
{
    rift::fmt::write(std::to_string(value), newline);
}

void printU64(bool newline, std::uint64_t value)
{
    rift::fmt::write(std::to_string(value), newline);
}

void printU128(bool newline, UInt128 value)
{
    rift::fmt::write(value.toString(), newline);
}

void printF32(bool newline, float value)
{
    rift::fmt::write(stringify(value), newline);
}

void printF64(bool newline, double value)
{
    rift::fmt::write(stringify(value), newline);
}

void printDecimal(bool newline, const Decimal& value)
{
    rift::fmt::write(value.toString(), newline);
}

void printChar(bool newline, char16_t value)
{
    rift::fmt::write(utf16ToUtf8(std::u16string(1, value)), newline);
}

void printStr(bool newline, const std::u16string& value)
{
    std::vector<rift::fmt::Argument> noArgs;
    rift::fmt::write(rift::fmt::format(utf16ToUtf8(value), noArgs), newline);
}

PrintArgs::PrintArgs(std::size_t reserve)
{
    auto* vec = new std::vector<RuntimeValue>();
    if (reserve) vec->reserve(reserve);
    data = vec;
}

PrintArgs::~PrintArgs()
{
    delete static_cast<std::vector<RuntimeValue>*>(data);
}

void PrintArgs::push(bool value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(std::int8_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxI8(value)); }
void PrintArgs::push(std::int16_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxI16(value)); }
void PrintArgs::push(std::int32_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxI32(value)); }
void PrintArgs::push(std::int64_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxI64(value)); }
void PrintArgs::push(NativeI128 value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxI128(value)); }
void PrintArgs::push(std::uint8_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxU8(value)); }
void PrintArgs::push(std::uint16_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxU16(value)); }
void PrintArgs::push(std::uint32_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxU32(value)); }
void PrintArgs::push(std::uint64_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxU64(value)); }
void PrintArgs::push(UInt128 value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(boxU128(value)); }
void PrintArgs::push(float value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(double value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(const Decimal& value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(char16_t value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(const std::u16string& value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }
void PrintArgs::push(const RuntimeValue& value) { static_cast<std::vector<RuntimeValue>*>(data)->push_back(value); }

void PrintArgs::emit(bool newline) const
{
    printValues(newline, *static_cast<const std::vector<RuntimeValue>*>(data));
}

void ensureInitialized(const RuntimeValue& value, const char* name)
{
    if (std::holds_alternative<std::monostate>(value))
        throw std::runtime_error(std::string("Variable used before initialization: ") + name);
}

RuntimeValue makeIntFromLiteral(std::uint64_t high, std::uint64_t low, bool negative, bool isUnsigned, std::uint8_t bitWidth)
{
    return WideInteger{UInt128{high, low}, negative, isUnsigned, bitWidth};
}

RuntimeValue makeDecimalFromParts(std::uint64_t high, std::uint64_t low, bool negative, std::uint32_t scale)
{
    return Decimal{UInt128{high, low}, negative, scale};
}

}
