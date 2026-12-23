#include "ir.h"

#include <cctype>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace rift::ir {
namespace {

constexpr std::string_view kGeneratedIncludes =
    "#include <rift/native_runtime.h>\n"
    "#include <cmath>\n"
    "#include <cstdint>\n"
    "#include <cstdio>\n"
    "#include <exception>\n"
    "#include <limits>\n"
    "#include <string>\n"
    "#include <utility>\n"
    "#include <vector>\n";

std::string escapeCppString(std::string_view input)
{
    std::string out = "\"";
    for (unsigned char c : input) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20 || c >= 0x7f) {
                static constexpr char hex[] = "0123456789abcdef";
                out += "\\x";
                out.push_back(hex[(c >> 4) & 0xf]);
                out.push_back(hex[c & 0xf]);
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out += "\"";
    return out;
}

std::string escapeCppU16String(const std::u16string& input)
{
    if (input.empty()) return "std::u16string{}";
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "std::u16string(u\"";
    out.reserve(input.size() + 28);
    bool afterHex = false;
    for (char16_t ch : input) {
        const auto code = static_cast<unsigned>(ch);
        switch (code) {
        case '\\': out += "\\\\"; afterHex = false; break;
        case '"': out += "\\\""; afterHex = false; break;
        case '\n': out += "\\n"; afterHex = false; break;
        case '\r': out += "\\r"; afterHex = false; break;
        case '\t': out += "\\t"; afterHex = false; break;
        default:
            if (code >= 0x20 && code < 0x7f) {
                if (afterHex && std::isxdigit(static_cast<unsigned char>(code))) {
                    out += "\" u\"";
                }
                out.push_back(static_cast<char>(code));
                afterHex = false;
            } else {
                out += "\\x";
                out.push_back(hex[(code >> 12) & 0xf]);
                out.push_back(hex[(code >> 8) & 0xf]);
                out.push_back(hex[(code >> 4) & 0xf]);
                out.push_back(hex[code & 0xf]);
                afterHex = true;
            }
            break;
        }
    }
    out += "\", ";
    out += std::to_string(input.size());
    out += ')';
    return out;
}

std::string formatFloatLiteral(float value)
{
    std::ostringstream oss;
    oss << std::setprecision(std::numeric_limits<float>::max_digits10) << value;
    std::string text = oss.str();
    if (text.find('.') == std::string::npos && text.find('e') == std::string::npos && text.find('E') == std::string::npos)
        text += ".0";
    text += 'f';
    return text;
}

std::string formatDoubleLiteral(double value)
{
    std::ostringstream oss;
    oss << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    std::string text = oss.str();
    if (text.find('.') == std::string::npos && text.find('e') == std::string::npos && text.find('E') == std::string::npos)
        text += ".0";
    return text;
}

const char* operatorEnumFromIr(IrBinaryOp op)
{
    switch (op) {
    case IrBinaryOp::Add: return "rift::Operator::Add";
    case IrBinaryOp::Subtract: return "rift::Operator::Subtract";
    case IrBinaryOp::Multiply: return "rift::Operator::Multiply";
    case IrBinaryOp::Divide: return "rift::Operator::Divide";
    case IrBinaryOp::Remainder: return "rift::Operator::Remainder";
    case IrBinaryOp::Power: return "rift::Operator::Power";
    case IrBinaryOp::Equal: return "rift::Operator::Equal";
    case IrBinaryOp::NotEqual: return "rift::Operator::NotEqual";
    case IrBinaryOp::Less: return "rift::Operator::Less";
    case IrBinaryOp::LessEqual: return "rift::Operator::LessEqual";
    case IrBinaryOp::Greater: return "rift::Operator::Greater";
    case IrBinaryOp::GreaterEqual: return "rift::Operator::GreaterEqual";
    case IrBinaryOp::LogicalAnd: return "rift::Operator::LogicalAnd";
    case IrBinaryOp::LogicalOr: return "rift::Operator::LogicalOr";
    }
    return "rift::Operator::None";
}

const char* fastCallEnumFromIr(IrBuiltin b)
{
    switch (b) {
    case IrBuiltin::SizeOf: return "rift::FastCall::SizeOf";
    case IrBuiltin::Sizeof: return "rift::FastCall::Sizeof";
    case IrBuiltin::MaxValue: return "rift::FastCall::MaxValue";
    case IrBuiltin::MinValue: return "rift::FastCall::MinValue";
    case IrBuiltin::ToString: return "rift::FastCall::ToString";
    case IrBuiltin::TypeOf: return "rift::FastCall::TypeOf";
    case IrBuiltin::Typeof: return "rift::FastCall::Typeof";
    case IrBuiltin::IsInteger: return "rift::FastCall::IsInteger";
    case IrBuiltin::IsNumeric: return "rift::FastCall::IsNumeric";
    case IrBuiltin::IsBool: return "rift::FastCall::IsBool";
    case IrBuiltin::ToInt: return "rift::FastCall::ToInt";
    case IrBuiltin::ToUint: return "rift::FastCall::ToUint";
    case IrBuiltin::ToFloat: return "rift::FastCall::ToFloat";
    case IrBuiltin::ToDouble: return "rift::FastCall::ToDouble";
    case IrBuiltin::ToDecimal: return "rift::FastCall::ToDecimal";
    case IrBuiltin::ToInt8: return "rift::FastCall::ToInt8";
    case IrBuiltin::ToInt16: return "rift::FastCall::ToInt16";
    case IrBuiltin::ToInt32: return "rift::FastCall::ToInt32";
    case IrBuiltin::ToInt64: return "rift::FastCall::ToInt64";
    case IrBuiltin::ToInt128: return "rift::FastCall::ToInt128";
    case IrBuiltin::ToUInt8: return "rift::FastCall::ToUInt8";
    case IrBuiltin::ToUInt16: return "rift::FastCall::ToUInt16";
    case IrBuiltin::ToUInt32: return "rift::FastCall::ToUInt32";
    case IrBuiltin::ToUInt64: return "rift::FastCall::ToUInt64";
    case IrBuiltin::ToUInt128: return "rift::FastCall::ToUInt128";
    default: return "rift::FastCall::None";
    }
}

std::string defaultExpr(IrType type)
{
    if (type.isTypedArray()) return type.cppTypeName() + "{}";
    if (type.arrayDepth > 0 || type.isAny() || type.kind == TypeKind::TypeName || type.kind == TypeKind::UntypedArray)
        return "std::monostate{}";
    switch (type.kind) {
    case TypeKind::Bool: return "false";
    case TypeKind::I8: return "std::int8_t{0}";
    case TypeKind::I16: return "std::int16_t{0}";
    case TypeKind::I32: return "std::int32_t{0}";
    case TypeKind::I64: return "std::int64_t{0}";
    case TypeKind::I128: return "rift::NativeI128{}";
    case TypeKind::U8: return "std::uint8_t{0}";
    case TypeKind::U16: return "std::uint16_t{0}";
    case TypeKind::U32: return "std::uint32_t{0}";
    case TypeKind::U64: return "std::uint64_t{0}";
    case TypeKind::U128: return "rift::UInt128{}";
    case TypeKind::F32: return "0.0f";
    case TypeKind::F64: return "0.0";
    case TypeKind::Decimal: return "rift::Decimal{}";
    case TypeKind::Char: return "char16_t{0}";
    case TypeKind::String: return "std::u16string{}";
    default: return "std::monostate{}";
    }
}

std::string intHelperPrefix(IrBinaryOp op)
{
    switch (op) {
    case IrBinaryOp::Add: return "add";
    case IrBinaryOp::Subtract: return "sub";
    case IrBinaryOp::Multiply: return "mul";
    case IrBinaryOp::Divide: return "div";
    case IrBinaryOp::Remainder: return "mod";
    default: return "";
    }
}

std::string intWidthSuffix(TypeKind kind)
{
    switch (kind) {
    case TypeKind::I8: return "I8";
    case TypeKind::I16: return "I16";
    case TypeKind::I32: return "I32";
    case TypeKind::I64: return "I64";
    case TypeKind::I128: return "I128";
    case TypeKind::U8: return "U8";
    case TypeKind::U16: return "U16";
    case TypeKind::U32: return "U32";
    case TypeKind::U64: return "U64";
    case TypeKind::U128: return "U128";
    default: return "";
    }
}

std::string cmpFuncSuffix(IrBinaryOp op)
{
    switch (op) {
    case IrBinaryOp::Equal: return "Eq";
    case IrBinaryOp::NotEqual: return "Ne";
    case IrBinaryOp::Less: return "Lt";
    case IrBinaryOp::LessEqual: return "Le";
    case IrBinaryOp::Greater: return "Gt";
    case IrBinaryOp::GreaterEqual: return "Ge";
    default: return "Eq";
    }
}

std::string cmpSymbol(IrBinaryOp op)
{
    switch (op) {
    case IrBinaryOp::Equal: return "==";
    case IrBinaryOp::NotEqual: return "!=";
    case IrBinaryOp::Less: return "<";
    case IrBinaryOp::LessEqual: return "<=";
    case IrBinaryOp::Greater: return ">";
    case IrBinaryOp::GreaterEqual: return ">=";
    default: return "==";
    }
}

class IrCppEmitter {
public:
    explicit IrCppEmitter(const IrProgram& program) : program_(program) {}

    std::string emit(bool usePch)
    {
        if (usePch) {
            out_ << "#include \"rift_pch.h\"\n\n";
        } else {
            out_ << kGeneratedIncludes << '\n';
        }
        out_ << "namespace rift_gen {\n";
        out_ << "using namespace rift::native;\n\n";

        for (const auto& fn : program_.functions) {
            emitSignature(fn);
            out_ << ";\n";
        }
        out_ << '\n';

        for (const auto& fn : program_.functions) {
            emitFunction(fn);
        }

        out_ << "} // namespace rift_gen\n\n";
        out_ << "int main() {\n";
        out_ << "    try {\n";
        if (program_.mainFunc != kInvalidFunc) {
            out_ << "        rift_gen::rf_fn_" << program_.mainFunc << "();\n";
        }
        out_ << "    } catch (const std::exception& e) {\n";
        out_ << "        std::fprintf(stderr, \"Error: %s\\n\", e.what());\n";
        out_ << "        return 1;\n";
        out_ << "    }\n";
        out_ << "    return 0;\n";
        out_ << "}\n";
        return out_.str();
    }

private:
    const IrProgram& program_;
    std::ostringstream out_;
    const IrFunction* fn_ = nullptr;
    std::size_t tmpCounter_ = 0;

    static std::string localName(LocalId id) { return "v" + std::to_string(id); }
    static std::string initName(LocalId id) { return "_in_" + std::to_string(id); }
    static std::string labelName(BlockId id) { return "B" + std::to_string(id); }

    IrType typeOf(const IrOperand& op) const
    {
        if (op.isLocal()) return fn_->locals[op.local].type;
        if (op.isConst()) return op.constant.type;
        return {TypeKind::Void};
    }

    std::string emitConst(const IrConst& c) const
    {
        if (std::holds_alternative<std::monostate>(c.value)) return "rift::RuntimeValue{std::monostate{}}";
        if (const auto* b = std::get_if<bool>(&c.value)) return *b ? "true" : "false";
        if (const auto* i = std::get_if<std::int64_t>(&c.value)) {
            if (c.type.kind == TypeKind::I64) {
                if (*i == std::numeric_limits<std::int64_t>::min()) return "std::numeric_limits<std::int64_t>::min()";
                return "std::int64_t{" + std::to_string(*i) + "}";
            }
            if (c.type.kind == TypeKind::I32) {
                if (*i == std::numeric_limits<std::int32_t>::min()) return "std::numeric_limits<std::int32_t>::min()";
                return "std::int32_t{" + std::to_string(*i) + "}";
            }
            return c.type.cppTypeName() + "{" + std::to_string(*i) + "}";
        }
        if (const auto* u = std::get_if<std::uint64_t>(&c.value)) {
            return c.type.cppTypeName() + "{" + std::to_string(*u) + "ULL}";
        }
        if (const auto* i128 = std::get_if<NativeI128>(&c.value)) {
            return "rift::NativeI128{" + std::to_string(i128->lo) + "ULL, static_cast<std::int64_t>(" +
                   std::to_string(static_cast<std::uint64_t>(i128->hi)) + "ULL)}";
        }
        if (const auto* u128 = std::get_if<UInt128>(&c.value)) {
            return "rift::UInt128{" + std::to_string(u128->high) + "ULL, " + std::to_string(u128->low) + "ULL}";
        }
        if (const auto* f = std::get_if<float>(&c.value)) return formatFloatLiteral(*f);
        if (const auto* d = std::get_if<double>(&c.value)) return formatDoubleLiteral(*d);
        if (const auto* dec = std::get_if<Decimal>(&c.value)) {
            return "rift::Decimal{rift::UInt128{" + std::to_string(dec->coefficient.high) + "ULL, " +
                   std::to_string(dec->coefficient.low) + "ULL}, " +
                   (dec->negative ? "true" : "false") + ", " +
                   std::to_string(dec->scale) + "u}";
        }
        if (const auto* ch = std::get_if<char16_t>(&c.value)) {
            return "char16_t{" + std::to_string(static_cast<unsigned>(*ch)) + "}";
        }
        if (const auto* s = std::get_if<std::u16string>(&c.value)) {
            return escapeCppU16String(*s);
        }
        if (const auto* tn = std::get_if<std::string>(&c.value)) {
            return "rift::RuntimeValue{std::string{" + escapeCppString(*tn) + "}}";
        }
        return "rift::RuntimeValue{std::monostate{}}";
    }

    std::string emitOp(const IrOperand& op) const
    {
        if (op.isLocal()) return localName(op.local);
        if (op.isConst()) return emitConst(op.constant);
        return "rift::RuntimeValue{std::monostate{}}";
    }

    std::string emitBoxed(const IrOperand& op) const
    {
        const IrType t = typeOf(op);
        if (t.isAny() || t.kind == TypeKind::TypeName) return emitOp(op);
        if (t.isVoid()) return "rift::RuntimeValue{std::monostate{}}";
        if (t.isTypedArray()) {
            return "boxCowArray(" + emitOp(op) + ", " + escapeCppString(t.elementRiftName()) + ")";
        }
        if (op.isConst() && t.isInteger() && op.constant.isUntypedIntLiteral && t.kind == TypeKind::I32) {
            const auto v = std::get<std::int64_t>(op.constant.value);
            return "boxI32(std::int32_t{" + std::to_string(v) + "})";
        }
        return "boxVal(" + emitOp(op) + ")";
    }

    std::string emitIndexExpr(const IrOperand& idx) const
    {
        const IrType it = typeOf(idx);
        if (it.isSignedInt() && it.intBitWidth() <= 64) {
            return "static_cast<std::int64_t>(" + emitOp(idx) + ")";
        }
        if (it.isUnsignedInt() && it.intBitWidth() <= 64) {
            return "static_cast<std::uint64_t>(" + emitOp(idx) + ")";
        }
        return "toLoopCount(" + emitBoxed(idx) + ", \"Array index\")";
    }

    std::string emitArrayGetExpr(const IrOperand& base, const std::vector<IrOperand>& indices) const
    {
        std::string expr = emitOp(base);
        for (std::size_t i = 0; i < indices.size(); ++i) {
            const IrType it = typeOf(indices[i]);
            const bool isSigned = it.isSignedInt() && it.intBitWidth() <= 64;
            const bool isLast = (i + 1 == indices.size());
            const char* fn = isLast ? (isSigned ? ".getSigned(" : ".get(")
                                    : (isSigned ? ".crefAtSigned(" : ".crefAt(");
            expr = "(" + expr + ")" + fn + emitIndexExpr(indices[i]) + ")";
        }
        return expr;
    }

    std::string emitConvertExpr(const IrOperand& src, IrType dst, const std::string& errName,
                                bool mixedSignPromotion, const std::string& explicitRiftType) const
    {
        const IrType st = typeOf(src);
        const std::string riftType = explicitRiftType.empty() ? dst.riftName() : explicitRiftType;

        if (dst.isAny()) {
            if (riftType == "any" || riftType.empty()) return emitBoxed(src);
            return "validate(" + emitBoxed(src) + ", " + escapeCppString(riftType) + ", " + escapeCppString(errName) + ")";
        }
        if (st.sameStorage(dst)) return emitOp(src);

        // Typed array <-> RuntimeValue
        if (dst.isTypedArray()) {
            if (st.kind == TypeKind::UntypedArray) return dst.cppTypeName() + "{}";
            return "unboxCowArray<" + dst.elementType().cppTypeName() + ">(" + emitBoxed(src) + ", " +
                   escapeCppString(riftType) + ", " + escapeCppString(errName) + ")";
        }

        // Fast direct scalar-to-scalar conversions (zero RuntimeValue boxing!)
        if (!st.isAny() && st.isNativeScalar() && dst.isNativeScalar()) {
            if (dst.isInteger() && st.isInteger()) {
                if (dst.kind == TypeKind::I128) {
                    if (st.isSignedInt()) return "rift::NativeI128::fromSigned(static_cast<std::int64_t>(" + emitOp(src) + "))";
                    if (st.kind == TypeKind::U128) {
                        return "([&](rift::UInt128 _u) -> rift::NativeI128 { "
                               "constexpr rift::UInt128 _mx{(UINT64_C(1) << 63) - 1, UINT64_MAX}; "
                               "if (_mx < _u) throw std::runtime_error(" +
                               escapeCppString("Value for '" + errName + "' is outside the range of int128") +
                               "); return rift::NativeI128::fromMagnitude(_u, false); }(" + emitOp(src) + "))";
                    }
                    return "rift::NativeI128::fromUnsigned(static_cast<std::uint64_t>(" + emitOp(src) + "))";
                }
                if (dst.kind == TypeKind::U128) {
                    if (st.kind == TypeKind::I128) {
                        return mixedSignPromotion
                            ? "mixedToU128(" + emitOp(src) + ")"
                            : "([&](rift::NativeI128 _s) -> rift::UInt128 { "
                              "if (_s.isNegative()) throw std::runtime_error(\"Unsigned integer cannot be negative\"); "
                              "return _s.magnitude(); }(" + emitOp(src) + "))";
                    }
                    if (st.isSignedInt()) {
                        return mixedSignPromotion
                            ? "rift::UInt128{0, mixedToUnsigned<std::uint64_t, 64>(" + emitOp(src) + ")}"
                            : "rift::UInt128{0, convertUnsignedFromInt<std::uint64_t, 64>(" + emitOp(src) + ", " + escapeCppString(errName) + ")}";
                    }
                    return "rift::UInt128{0, static_cast<std::uint64_t>(" + emitOp(src) + ")}";
                }
                if (st.kind == TypeKind::I128 || st.kind == TypeKind::U128) {
                    // Fall through to exact checked unboxer for narrowing from 128-bit.
                } else if (dst.isSignedInt()) {
                    if (st.isSignedInt() && st.intBitWidth() <= dst.intBitWidth()) {
                        return "static_cast<" + dst.cppTypeName() + ">(" + emitOp(src) + ")";
                    }
                    if (st.isUnsignedInt() && st.intBitWidth() < dst.intBitWidth()) {
                        return "static_cast<" + dst.cppTypeName() + ">(" + emitOp(src) + ")";
                    }
                    return "convertSignedFromInt<" + dst.cppTypeName() + ", " + std::to_string(dst.intBitWidth()) +
                           ">(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
                } else if (dst.isUnsignedInt()) {
                    if (st.isUnsignedInt() && st.intBitWidth() <= dst.intBitWidth()) {
                        return "static_cast<" + dst.cppTypeName() + ">(" + emitOp(src) + ")";
                    }
                    if (mixedSignPromotion && st.isSignedInt()) {
                        return "mixedToUnsigned<" + dst.cppTypeName() + ", " + std::to_string(dst.intBitWidth()) +
                               ">(" + emitOp(src) + ")";
                    }
                    return "convertUnsignedFromInt<" + dst.cppTypeName() + ", " + std::to_string(dst.intBitWidth()) +
                           ">(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
                }
            }
            if (dst.kind == TypeKind::F64) {
                if (st.kind == TypeKind::F32) return "static_cast<double>(" + emitOp(src) + ")";
                if (st.isInteger() && st.intBitWidth() <= 64) return "static_cast<double>(" + emitOp(src) + ")";
                if (st.kind == TypeKind::I128) return "i128ToDouble(" + emitOp(src) + ")";
                if (st.kind == TypeKind::U128) return "u128ToDouble(" + emitOp(src) + ")";
                if (st.isDecimal()) return "decimalToDouble(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
            }
            if (dst.kind == TypeKind::F32) {
                if (st.kind == TypeKind::F64) return "checkFloatRange(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
                if (st.isInteger() && st.intBitWidth() <= 64) return "static_cast<float>(" + emitOp(src) + ")";
                if (st.kind == TypeKind::I128) return "i128ToFloat(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
                if (st.kind == TypeKind::U128) return "u128ToFloat(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
                if (st.isDecimal()) return "decimalToFloat(" + emitOp(src) + ", " + escapeCppString(errName) + ")";
            }
            if (dst.isDecimal()) {
                if (st.isSignedInt() && st.intBitWidth() <= 64) return "decimalFromSigned(static_cast<std::int64_t>(" + emitOp(src) + "))";
                if (st.isUnsignedInt() && st.intBitWidth() <= 64) return "decimalFromUnsigned(static_cast<std::uint64_t>(" + emitOp(src) + "))";
                if (st.kind == TypeKind::I128) return "decimalFromI128(" + emitOp(src) + ")";
                if (st.kind == TypeKind::U128) return "decimalFromU128(" + emitOp(src) + ")";
                if (st.kind == TypeKind::F32) return "rift::Decimal::fromFloat(" + emitOp(src) + ")";
                if (st.kind == TypeKind::F64) return "rift::Decimal::fromDouble(" + emitOp(src) + ")";
            }
        }

        // Fallback via exact runtime unboxer (handles Any, TypeName->String, Float->Int, 128-bit narrowing).
        const std::string boxed = emitBoxed(src);
        const std::string ename = escapeCppString(errName);
        switch (dst.kind) {
        case TypeKind::Bool: return "unboxBool(" + boxed + ", " + ename + ")";
        case TypeKind::I8: return "unboxI8(" + boxed + ", " + ename + ")";
        case TypeKind::I16: return "unboxI16(" + boxed + ", " + ename + ")";
        case TypeKind::I32: return "unboxI32(" + boxed + ", " + ename + ")";
        case TypeKind::I64: return "unboxI64(" + boxed + ", " + ename + ")";
        case TypeKind::I128: return "unboxI128(" + boxed + ", " + ename + ")";
        case TypeKind::U8: return "unboxU8(" + boxed + ", " + ename + ")";
        case TypeKind::U16: return "unboxU16(" + boxed + ", " + ename + ")";
        case TypeKind::U32: return "unboxU32(" + boxed + ", " + ename + ")";
        case TypeKind::U64: return "unboxU64(" + boxed + ", " + ename + ")";
        case TypeKind::U128: return "unboxU128(" + boxed + ", " + ename + ")";
        case TypeKind::F32: return "unboxF32(" + boxed + ", " + ename + ")";
        case TypeKind::F64: return "unboxF64(" + boxed + ", " + ename + ")";
        case TypeKind::Decimal: return "unboxDecimal(" + boxed + ", " + ename + ")";
        case TypeKind::Char: return "unboxChar(" + boxed + ", " + ename + ")";
        case TypeKind::String: return "unboxString(" + boxed + ", " + ename + ")";
        default: return boxed;
        }
    }

    void emitSignature(const IrFunction& fn)
    {
        out_ << fn.returnType.cppTypeName() << " rf_fn_" << fn.id << '(';
        for (std::size_t i = 0; i < fn.params.size(); ++i) {
            if (i) out_ << ", ";
            const auto& loc = fn.locals[fn.params[i]];
            if (loc.type.isTrivialCopy()) {
                out_ << loc.type.cppTypeName() << " p" << i;
            } else {
                out_ << "const " << loc.type.cppTypeName() << "& p" << i;
            }
        }
        out_ << ')';
    }

    void emitFunction(const IrFunction& fn)
    {
        fn_ = &fn;
        tmpCounter_ = 0;

        emitSignature(fn);
        out_ << " {\n";
        out_ << "    std::size_t _el = 1, _ec = 1;\n";

        // Collect referenced locals so we only declare locals that are actually used.
        std::vector<bool> liveLocal(fn.locals.size(), false);
        for (LocalId p : fn.params) liveLocal[p] = true;
        for (const auto& bb : fn.blocks) {
            for (const auto& inst : bb.insts) {
                if (inst.dst != kInvalidLocal) liveLocal[inst.dst] = true;
                if (inst.auxLocal != kInvalidLocal) liveLocal[inst.auxLocal] = true;
                for (const auto& a : inst.args) {
                    if (a.isLocal()) liveLocal[a.local] = true;
                }
            }
            if (bb.term.value.isLocal()) liveLocal[bb.term.value.local] = true;
        }

        // Declare ALL live locals (including mutable parameter copies) BEFORE any label
        // so `goto` never crosses initialization!
        for (const auto& loc : fn.locals) {
            if (loc.type.isVoid() || !liveLocal[loc.id]) continue;
            out_ << "    " << loc.type.cppTypeName() << ' ' << localName(loc.id) << " = " << defaultExpr(loc.type) << ";\n";
            if (loc.trackInit) {
                out_ << "    bool " << initName(loc.id) << " = false;\n";
            }
        }

        out_ << "    try {\n";

        // Copy parameters into local slots (validating `any` / dynamic types if needed).
        for (std::size_t i = 0; i < fn.params.size(); ++i) {
            const auto& loc = fn.locals[fn.params[i]];
            if (loc.type.isAny()) {
                out_ << "        " << localName(loc.id) << " = p" << i << ";\n";
            } else {
                out_ << "        " << localName(loc.id) << " = p" << i << ";\n";
            }
        }

        // Emit basic blocks in order.
        for (std::size_t bi = 0; bi < fn.blocks.size(); ++bi) {
            const auto& bb = fn.blocks[bi];
            out_ << labelName(bb.id) << ":;\n";
            for (const auto& inst : bb.insts) {
                emitInst(inst);
            }
            emitTerminator(bb, bi + 1 < fn.blocks.size() ? fn.blocks[bi + 1].id : kInvalidBlock);
        }

        out_ << "    } catch (const std::runtime_error& _e) {\n";
        out_ << "        throwAt(_el, _ec, _e.what());\n";
        out_ << "    }\n";
        out_ << "}\n\n";
        fn_ = nullptr;
    }

    void emitInst(const IrInst& inst)
    {
        const std::string ind = "        ";
        switch (inst.op) {
        case IrInstOp::SetSourcePos:
            out_ << ind << "_el = " << inst.source.line << "; _ec = " << inst.source.column << ";\n";
            return;
        case IrInstOp::Assign:
            if (inst.dst != kInvalidLocal) {
                out_ << ind << localName(inst.dst) << " = " << emitOp(inst.args[0]) << ";\n";
            }
            return;
        case IrInstOp::SetUninitialized:
            if (fn_->locals[inst.dst].trackInit) {
                out_ << ind << initName(inst.dst) << " = false;\n";
            } else if (fn_->locals[inst.dst].type.isAny()) {
                out_ << ind << localName(inst.dst) << " = std::monostate{};\n";
            }
            return;
        case IrInstOp::SetInitialized:
            if (fn_->locals[inst.dst].trackInit) {
                out_ << ind << initName(inst.dst) << " = true;\n";
            }
            return;
        case IrInstOp::EnsureInit: {
            const LocalId lid = inst.args[0].local;
            if (fn_->locals[lid].trackInit) {
                out_ << ind << "if (!" << initName(lid) << ") throw std::runtime_error(" << escapeCppString(inst.text) << ");\n";
            } else if (fn_->locals[lid].type.isAny()) {
                out_ << ind << "if (std::holds_alternative<std::monostate>(" << localName(lid) << ")) throw std::runtime_error(" << escapeCppString(inst.text) << ");\n";
            }
            return;
        }
        case IrInstOp::ResetSlot:
            if (fn_->locals[inst.dst].type.isNonTrivial()) {
                out_ << ind << localName(inst.dst) << " = " << defaultExpr(fn_->locals[inst.dst].type) << ";\n";
            }
            return;
        case IrInstOp::InferType:
            out_ << ind << localName(inst.dst) << " = rift::RuntimeValue{inferType(" << emitBoxed(inst.args[0]) << ")};\n";
            return;
        case IrInstOp::Validate: {
            const std::string tyExpr = inst.auxLocal != kInvalidLocal
                ? "std::get<std::string>(" + localName(inst.auxLocal) + ")"
                : escapeCppString(inst.auxText);
            out_ << ind << localName(inst.dst) << " = validate(" << emitBoxed(inst.args[0]) << ", " << tyExpr
                 << ", " << escapeCppString(inst.text) << ");\n";
            return;
        }
        case IrInstOp::Convert:
            out_ << ind << localName(inst.dst) << " = "
                 << emitConvertExpr(inst.args[0], inst.resultType, inst.text, inst.flag, inst.auxText) << ";\n";
            return;
        case IrInstOp::Binary: {
            const IrType rt = inst.resultType;
            const std::string l = emitOp(inst.args[0]);
            const std::string r = emitOp(inst.args[1]);
            out_ << ind << localName(inst.dst) << " = ";
            if (rt.isInteger()) {
                if (inst.binaryOp == IrBinaryOp::Power) {
                    if (rt.kind == TypeKind::I128) out_ << "powI128(" << l << ", " << emitConvertExpr(inst.args[1], {TypeKind::I128}, "exponent", false, "int128") << ")";
                    else if (rt.kind == TypeKind::U128) out_ << "powU128(" << l << ", " << emitConvertExpr(inst.args[1], {TypeKind::U128}, "exponent", false, "uint128") << ")";
                    else if (rt.isSignedInt()) {
                        const std::string sfx = intWidthSuffix(rt.kind);
                        out_ << "intPowSigned(" << l << ", static_cast<std::int64_t>(" << r << "), mul" << sfx << ")";
                    } else {
                        const std::string sfx = intWidthSuffix(rt.kind);
                        if (typeOf(inst.args[1]).isSignedInt()) {
                            out_ << "intPowUnsigned(" << l << ", ([&](std::int64_t _e) -> std::uint64_t { if (_e < 0) throw std::runtime_error(\"Exponent must be non-negative for integer values\"); return static_cast<std::uint64_t>(_e); }(static_cast<std::int64_t>(" << r << "))), mul" << sfx << ")";
                        } else {
                            out_ << "intPowUnsigned(" << l << ", static_cast<std::uint64_t>(" << r << "), mul" << sfx << ")";
                        }
                    }
                } else {
                    out_ << intHelperPrefix(inst.binaryOp) << intWidthSuffix(rt.kind) << '(' << l << ", " << r << ')';
                }
            } else if (rt.kind == TypeKind::F64) {
                switch (inst.binaryOp) {
                case IrBinaryOp::Add: out_ << "checkFinite((" << l << ") + (" << r << "))"; break;
                case IrBinaryOp::Subtract: out_ << "checkFinite((" << l << ") - (" << r << "))"; break;
                case IrBinaryOp::Multiply: out_ << "checkFinite((" << l << ") * (" << r << "))"; break;
                case IrBinaryOp::Divide: out_ << "divF64(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Remainder: out_ << "modF64(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Power: out_ << "checkFinite(std::pow(" << l << ", " << r << "))"; break;
                default: break;
                }
            } else if (rt.kind == TypeKind::F32) {
                switch (inst.binaryOp) {
                case IrBinaryOp::Add: out_ << "checkFiniteF32((" << l << ") + (" << r << "))"; break;
                case IrBinaryOp::Subtract: out_ << "checkFiniteF32((" << l << ") - (" << r << "))"; break;
                case IrBinaryOp::Multiply: out_ << "checkFiniteF32((" << l << ") * (" << r << "))"; break;
                case IrBinaryOp::Divide: out_ << "divF32(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Remainder: out_ << "modF32(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Power: out_ << "checkFiniteF32(std::pow(" << l << ", " << r << "))"; break;
                default: break;
                }
            } else if (rt.isDecimal()) {
                switch (inst.binaryOp) {
                case IrBinaryOp::Add: out_ << "addDec(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Subtract: out_ << "subDec(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Multiply: out_ << "mulDec(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Divide: out_ << "divDec(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Remainder: out_ << "modDec(" << l << ", " << r << ")"; break;
                case IrBinaryOp::Power: out_ << "powDec(" << l << ", " << r << ")"; break;
                default: break;
                }
            }
            out_ << ";\n";
            return;
        }
        case IrInstOp::Unary: {
            const std::string v = emitOp(inst.args[0]);
            out_ << ind << localName(inst.dst) << " = ";
            if (inst.unaryOp == IrUnaryOp::LogicalNot) {
                out_ << "!(" << v << ")";
            } else if (inst.resultType.isSignedInt()) {
                out_ << "neg" << intWidthSuffix(inst.resultType.kind) << '(' << v << ')';
            } else if (inst.resultType.isDecimal()) {
                out_ << "negDec(" << v << ')';
            } else {
                out_ << "-(" << v << ')';
            }
            out_ << ";\n";
            return;
        }
        case IrInstOp::Compare: {
            const IrType lt = typeOf(inst.args[0]);
            const IrType rt = typeOf(inst.args[1]);
            const std::string l = emitOp(inst.args[0]);
            const std::string r = emitOp(inst.args[1]);
            out_ << ind << localName(inst.dst) << " = ";
            if (lt.isInteger() && rt.isInteger()) {
                if (lt.intBitWidth() <= 64 && rt.intBitWidth() <= 64) {
                    if (lt.isSignedInt() == rt.isSignedInt()) {
                        out_ << "((" << l << ") " << cmpSymbol(inst.binaryOp) << " (" << r << "))";
                    } else {
                        out_ << "cmpInt" << cmpFuncSuffix(inst.binaryOp) << '(' << l << ", " << r << ')';
                    }
                } else {
                    out_ << "compare(" << emitBoxed(inst.args[0]) << ", " << emitBoxed(inst.args[1]) << ", " << operatorEnumFromIr(inst.binaryOp) << ')';
                }
            } else if (lt.isDecimal() && rt.isDecimal()) {
                out_ << "((" << l << ").compare(" << r << ") " << cmpSymbol(inst.binaryOp) << " 0)";
            } else {
                out_ << "((" << l << ") " << cmpSymbol(inst.binaryOp) << " (" << r << "))";
            }
            out_ << ";\n";
            return;
        }
        case IrInstOp::StringConcat: {
            const IrType lt = typeOf(inst.args[0]);
            const IrType rt = typeOf(inst.args[1]);
            const std::string l = emitOp(inst.args[0]);
            const std::string r = emitOp(inst.args[1]);
            out_ << ind;
            if (lt.isString() && rt.isString()) {
                if (inst.args[0].isLocal() && inst.args[0].local == inst.dst) {
                    if (inst.args[1].isConst() && std::holds_alternative<std::u16string>(inst.args[1].constant.value)) {
                        const auto& s = std::get<std::u16string>(inst.args[1].constant.value);
                        if (s.empty()) {
                            out_ << "/* no-op empty append */\n";
                        } else {
                            const std::string expr = escapeCppU16String(s);
                            constexpr std::string_view prefix = "std::u16string(";
                            if (expr.starts_with(prefix) && expr.back() == ')') {
                                out_ << localName(inst.dst) << ".append("
                                     << expr.substr(prefix.size(), expr.size() - prefix.size() - 1) << ");\n";
                            } else {
                                out_ << localName(inst.dst) << " += " << expr << ";\n";
                            }
                        }
                    } else {
                        out_ << localName(inst.dst) << " += " << r << ";\n";
                    }
                } else {
                    out_ << localName(inst.dst) << " = (" << l << ") + (" << r << ");\n";
                }
            } else if (lt.isString() && rt.isChar()) {
                if (inst.args[0].isLocal() && inst.args[0].local == inst.dst) {
                    out_ << localName(inst.dst) << ".push_back(" << r << ");\n";
                } else {
                    out_ << localName(inst.dst) << " = " << l << "; " << localName(inst.dst) << ".push_back(" << r << ");\n";
                }
            } else if (lt.isChar() && rt.isString()) {
                out_ << localName(inst.dst) << ".assign(1, " << l << "); " << localName(inst.dst) << " += " << r << ";\n";
            } else {
                out_ << localName(inst.dst) << ".assign(1, " << l << "); " << localName(inst.dst) << ".push_back(" << r << ");\n";
            }
            return;
        }
        case IrInstOp::DynamicBinary:
            out_ << ind << localName(inst.dst) << " = addValues(" << operatorEnumFromIr(inst.binaryOp)
                 << ", " << emitBoxed(inst.args[0]) << ", " << emitBoxed(inst.args[1]) << ");\n";
            return;
        case IrInstOp::DynamicUnary:
            if (inst.unaryOp == IrUnaryOp::LogicalNot) {
                out_ << ind << localName(inst.dst) << " = !requireBool(" << emitBoxed(inst.args[0]) << ", \"Logical negation operand\");\n";
            } else {
                out_ << ind << localName(inst.dst) << " = negateVal(" << emitBoxed(inst.args[0]) << ");\n";
            }
            return;
        case IrInstOp::DynamicCompare:
            out_ << ind << localName(inst.dst) << " = compare(" << emitBoxed(inst.args[0]) << ", "
                 << emitBoxed(inst.args[1]) << ", " << operatorEnumFromIr(inst.binaryOp) << ");\n";
            return;
        case IrInstOp::Call: {
            out_ << ind;
            if (inst.dst != kInvalidLocal) out_ << localName(inst.dst) << " = ";
            out_ << "rf_fn_" << inst.callee << '(';
            for (std::size_t i = 0; i < inst.args.size(); ++i) {
                if (i) out_ << ", ";
                out_ << emitOp(inst.args[i]);
            }
            out_ << ");\n";
            return;
        }
        case IrInstOp::TypeBuiltin: {
            if (inst.flag && (inst.builtin == IrBuiltin::TypeOf || inst.builtin == IrBuiltin::Typeof)) {
                out_ << ind << "{\n";
                out_ << ind << "    const auto& _tv = " << emitOp(inst.args[0]) << ";\n";
                out_ << ind << "    " << localName(inst.dst)
                     << " = std::holds_alternative<std::string>(_tv) ? _tv : typeBuiltin("
                     << fastCallEnumFromIr(inst.builtin) << ", std::vector<rift::RuntimeValue>{_tv});\n";
                out_ << ind << "}\n";
                return;
            }
            out_ << ind << localName(inst.dst) << " = typeBuiltin(" << fastCallEnumFromIr(inst.builtin)
                 << ", std::vector<rift::RuntimeValue>{";
            for (std::size_t i = 0; i < inst.args.size(); ++i) {
                if (i) out_ << ", ";
                const auto& arg = inst.args[i];
                if (arg.isLocal() && fn_->locals[arg.local].type.isString() &&
                    (inst.builtin == IrBuiltin::SizeOf || inst.builtin == IrBuiltin::Sizeof)) {
                    out_ << "rift::RuntimeValue{rift::utf16ToUtf8(" << emitOp(arg) << ")}";
                } else {
                    out_ << emitBoxed(arg);
                }
            }
            out_ << "});\n";
            return;
        }
        case IrInstOp::Print: {
            const char* nl = inst.flag ? "true" : "false";
            if (inst.args.empty()) {
                out_ << ind << "printEmpty(" << nl << ");\n";
                return;
            }
            if (inst.args.size() == 1) {
                const IrType t = typeOf(inst.args[0]);
                const std::string v = emitOp(inst.args[0]);
                if (!t.isArray() && !t.isAny() && t.kind != TypeKind::TypeName) {
                    switch (t.kind) {
                    case TypeKind::Bool: out_ << ind << "printBool(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::I8: out_ << ind << "printI8(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::I16: out_ << ind << "printI16(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::I32: out_ << ind << "printI32(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::I64: out_ << ind << "printI64(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::I128: out_ << ind << "printI128(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::U8: out_ << ind << "printU8(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::U16: out_ << ind << "printU16(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::U32: out_ << ind << "printU32(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::U64: out_ << ind << "printU64(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::U128: out_ << ind << "printU128(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::F32: out_ << ind << "printF32(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::F64: out_ << ind << "printF64(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::Decimal: out_ << ind << "printDecimal(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::Char: out_ << ind << "printChar(" << nl << ", " << v << ");\n"; return;
                    case TypeKind::String: out_ << ind << "printStr(" << nl << ", " << v << ");\n"; return;
                    default: break;
                    }
                }
            }
            const std::string pa = "_pa" + std::to_string(tmpCounter_++);
            out_ << ind << "{\n";
            out_ << ind << "    PrintArgs " << pa << '(' << inst.args.size() << ");\n";
            for (const auto& a : inst.args) {
                const IrType t = typeOf(a);
                if (t.isNativeScalar()) out_ << ind << "    " << pa << ".push(" << emitOp(a) << ");\n";
                else out_ << ind << "    " << pa << ".push(" << emitBoxed(a) << ");\n";
            }
            out_ << ind << "    " << pa << ".emit(" << nl << ");\n";
            out_ << ind << "}\n";
            return;
        }
        case IrInstOp::ArrayNew: {
            if (inst.resultType.isTypedArray()) {
                out_ << ind << localName(inst.dst) << " = " << inst.resultType.cppTypeName()
                     << "(std::vector<" << inst.resultType.elementType().cppTypeName() << ">{";
                for (std::size_t i = 0; i < inst.args.size(); ++i) {
                    if (i) out_ << ", ";
                    out_ << emitOp(inst.args[i]);
                }
                out_ << "});\n";
            } else {
                out_ << ind << localName(inst.dst) << " = makeArray(" << escapeCppString(inst.auxText)
                     << ", std::vector<rift::RuntimeValue>{";
                for (std::size_t i = 0; i < inst.args.size(); ++i) {
                    if (i) out_ << ", ";
                    out_ << emitBoxed(inst.args[i]);
                }
                out_ << "});\n";
            }
            return;
        }
        case IrInstOp::ArrayGet: {
            const auto& base = inst.args[0];
            std::vector<IrOperand> indices(inst.args.begin() + 1, inst.args.end());
            if (inst.isTyped) {
                out_ << ind << localName(inst.dst) << " = " << emitArrayGetExpr(base, indices) << ";\n";
            } else if (indices.size() == 1) {
                out_ << ind << localName(inst.dst) << " = indexGet1(" << emitBoxed(base) << ", " << emitBoxed(indices[0]) << ");\n";
            } else {
                out_ << ind << localName(inst.dst) << " = indexGet(" << emitBoxed(base) << ", std::vector<rift::RuntimeValue>{";
                for (std::size_t i = 0; i < indices.size(); ++i) {
                    if (i) out_ << ", ";
                    out_ << emitBoxed(indices[i]);
                }
                out_ << "});\n";
            }
            return;
        }
        case IrInstOp::ArraySet: {
            const auto& base = inst.args[0];
            const auto& val = inst.args.back();
            std::vector<IrOperand> indices(inst.args.begin() + 1, inst.args.end() - 1);
            if (inst.isTyped) {
                std::string target = emitOp(base);
                for (std::size_t i = 0; i + 1 < indices.size(); ++i) {
                    const IrType it = typeOf(indices[i]);
                    const bool isSigned = it.isSignedInt() && it.intBitWidth() <= 64;
                    target = "(" + target + ")" + (isSigned ? ".refAtSigned(" : ".refAt(") + emitIndexExpr(indices[i]) + ")";
                }
                const auto& lastIdx = indices.back();
                const IrType lit = typeOf(lastIdx);
                const bool isSigned = lit.isSignedInt() && lit.intBitWidth() <= 64;
                out_ << ind << target << (isSigned ? ".setSigned(" : ".set(") << emitIndexExpr(lastIdx) << ", " << emitOp(val) << ");\n";
            } else if (indices.size() == 1) {
                out_ << ind << "indexSet1(" << emitOp(base) << ", " << emitBoxed(indices[0]) << ", " << emitBoxed(val) << ");\n";
            } else {
                const std::string iv = "_iv" + std::to_string(tmpCounter_++);
                out_ << ind << "std::vector<rift::RuntimeValue> " << iv << "{";
                for (std::size_t i = 0; i < indices.size(); ++i) {
                    if (i) out_ << ", ";
                    out_ << emitBoxed(indices[i]);
                }
                out_ << "};\n";
                out_ << ind << "indexSet(" << emitOp(base) << ", " << iv << ", " << emitBoxed(val) << ");\n";
            }
            return;
        }
        case IrInstOp::ArrayAppend: {
            if (inst.isTyped) {
                out_ << ind << emitOp(inst.args[0]) << ".append(" << emitOp(inst.args[1]) << ", "
                     << (inst.flag ? "true" : "false") << ", " << escapeCppString(inst.text) << ");\n";
            } else {
                const std::string tyExpr = inst.auxLocal != kInvalidLocal
                    ? "std::get<std::string>(" + localName(inst.auxLocal) + ")"
                    : escapeCppString(inst.auxText);
                out_ << ind << "appendItem(" << emitOp(inst.args[0]) << ", " << tyExpr << ", "
                     << (inst.flag ? "true" : "false") << ", " << escapeCppString(inst.text) << ", "
                     << emitBoxed(inst.args[1]) << ");\n";
            }
            return;
        }
        case IrInstOp::ArrayLength:
            if (inst.isTyped) {
                out_ << ind << localName(inst.dst) << " = (" << emitOp(inst.args[0]) << ").lengthI32();\n";
            } else {
                out_ << ind << localName(inst.dst) << " = arrayLength(" << emitBoxed(inst.args[0]) << ");\n";
            }
            return;
        case IrInstOp::LoopCheckLimit:
            out_ << ind << localName(inst.dst) << " = " << emitOp(inst.args[0]) << " && ("
                 << emitOp(inst.args[1]) << " >= " << emitOp(inst.args[2]) << ");\n";
            return;
        case IrInstOp::LoopGetLimit:
            out_ << ind << "if (!" << emitOp(inst.args[0]) << ") throw std::runtime_error(\"Loop has no iteration limit\");\n";
            out_ << ind << localName(inst.dst) << " = " << emitOp(inst.args[1]) << ";\n";
            return;
        case IrInstOp::LoopSetLimit: {
            const IrType vt = typeOf(inst.args[2]);
            out_ << ind;
            if (vt.isUnsignedInt() && vt.intBitWidth() <= 64) {
                out_ << emitOp(inst.args[1]) << " = static_cast<std::uint64_t>(" << emitOp(inst.args[2]) << "); ";
            } else if (vt.isSignedInt() && vt.intBitWidth() <= 64) {
                out_ << "{ const std::int64_t _lv = static_cast<std::int64_t>(" << emitOp(inst.args[2])
                     << "); if (_lv < 0) throw std::runtime_error(\"Loop limit must be a non-negative integer no larger than uint64\"); "
                     << emitOp(inst.args[1]) << " = static_cast<std::uint64_t>(_lv); } ";
            } else {
                out_ << emitOp(inst.args[1]) << " = toLoopCount(" << emitBoxed(inst.args[2]) << ", \"Loop limit\"); ";
            }
            out_ << emitOp(inst.args[0]) << " = true;\n";
            return;
        }
        case IrInstOp::LoopAddSkip: {
            const IrType vt = typeOf(inst.args[1]);
            out_ << ind << "{\n";
            if (vt.isUnsignedInt() && vt.intBitWidth() <= 64) {
                out_ << ind << "    const std::uint64_t _sc = static_cast<std::uint64_t>(" << emitOp(inst.args[1]) << ");\n";
            } else if (vt.isSignedInt() && vt.intBitWidth() <= 64) {
                out_ << ind << "    const std::int64_t _sv = static_cast<std::int64_t>(" << emitOp(inst.args[1]) << ");\n";
                out_ << ind << "    if (_sv < 0) throw std::runtime_error(\"loop.skip count must be a non-negative integer no larger than uint64\");\n";
                out_ << ind << "    const std::uint64_t _sc = static_cast<std::uint64_t>(_sv);\n";
            } else {
                out_ << ind << "    const std::uint64_t _sc = toLoopCount(" << emitBoxed(inst.args[1]) << ", \"loop.skip count\");\n";
            }
            out_ << ind << "    if (_sc > std::numeric_limits<std::uint64_t>::max() - " << emitOp(inst.args[0])
                 << ") throw std::runtime_error(\"loop.skip count overflow\");\n";
            out_ << ind << "    " << emitOp(inst.args[0]) << " += _sc;\n";
            out_ << ind << "}\n";
            return;
        }
        case IrInstOp::LoopIncIter:
            out_ << ind << "if (" << emitOp(inst.args[0]) << " == std::numeric_limits<std::uint64_t>::max()) throw std::runtime_error(\"Loop iteration counter overflow\");\n";
            out_ << ind << "++" << emitOp(inst.args[0]) << ";\n";
            return;
        case IrInstOp::RuntimeError:
            out_ << ind << "throw std::runtime_error(" << escapeCppString(inst.text) << ");\n";
            return;
        }
    }

    void emitTerminator(const IrBlock& bb, BlockId nextBlockId)
    {
        const std::string ind = "        ";
        switch (bb.term.kind) {
        case IrTerminator::Kind::Jump:
            if (bb.term.target != nextBlockId) {
                out_ << ind << "goto " << labelName(bb.term.target) << ";\n";
            }
            return;
        case IrTerminator::Kind::Branch:
            if (bb.term.target == nextBlockId) {
                out_ << ind << "if (!(" << emitOp(bb.term.value) << ")) goto " << labelName(bb.term.falseTarget) << ";\n";
            } else if (bb.term.falseTarget == nextBlockId) {
                out_ << ind << "if (" << emitOp(bb.term.value) << ") goto " << labelName(bb.term.target) << ";\n";
            } else {
                out_ << ind << "if (" << emitOp(bb.term.value) << ") goto " << labelName(bb.term.target)
                     << "; else goto " << labelName(bb.term.falseTarget) << ";\n";
            }
            return;
        case IrTerminator::Kind::Return:
            if (bb.term.value.isNone()) out_ << ind << "return;\n";
            else out_ << ind << "return " << emitOp(bb.term.value) << ";\n";
            return;
        case IrTerminator::Kind::Throw:
            out_ << ind << "throw std::runtime_error(" << escapeCppString(bb.term.text) << ");\n";
            return;
        case IrTerminator::Kind::Unreachable:
            return;
        }
    }
};

} // namespace

std::string emitCppFromIr(const IrProgram& program, bool usePch)
{
    IrCppEmitter emitter(program);
    return emitter.emit(usePch);
}

} // namespace rift::ir
