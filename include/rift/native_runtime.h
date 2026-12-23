#pragma once

#include "ast.h"
#include "decimal.h"
#include "integer.h"
#include "utf.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace rift::native {

enum class FlowKind : std::uint8_t {
    Break,
    Continue,
    Restart
};

struct FlowSignal {
    FlowKind kind = FlowKind::Break;
    std::string target;
};

struct LoopState {
    std::string name;
    std::uint64_t iterations = 0;
    bool hasLimit = false;
    std::uint64_t limit = 0;
    std::uint64_t skipsRemaining = 0;
    bool supportsRestartSkip = true;
};

struct LoopGuard {
    std::vector<LoopState>& stack;
    ~LoopGuard() { stack.pop_back(); }
};

[[noreturn]] void throwAt(std::size_t line, std::size_t column, const std::string& message);
[[noreturn]] void throwAt(std::size_t line, std::size_t column, const char* message);

template <typename T>
[[noreturn]] inline T fail(const char* message)
{
    throw std::runtime_error(message);
}

[[noreturn]] inline void failVoid(const char* message)
{
    throw std::runtime_error(message);
}

[[noreturn]] void failRuntime(const char* message);

inline LoopState& findLoop(std::vector<LoopState>& loops, std::string_view target, std::string_view member)
{
    if (target == "loop") {
        if (loops.empty()) throw std::runtime_error("No active loop for 'loop." + std::string(member) + "'");
        return loops.back();
    }
    for (auto it = loops.rbegin(); it != loops.rend(); ++it) {
        if (it->name == target) return *it;
    }
    throw std::runtime_error("No active loop named '" + std::string(target) + "'");
}

inline bool matchesLoopTarget(const LoopState& state, const std::string& target)
{
    return target.empty() || state.name == target;
}

inline std::uint64_t loopIteration(std::vector<LoopState>& loops, std::string_view target)
{
    return findLoop(loops, target, "iteration").iterations;
}

inline std::uint64_t loopLimit(std::vector<LoopState>& loops, std::string_view target)
{
    const auto& state = findLoop(loops, target, "limit");
    if (!state.hasLimit) throw std::runtime_error("Loop has no iteration limit");
    return state.limit;
}

void setLoopLimit(std::vector<LoopState>& loops, std::string_view target, const RuntimeValue& value);
void skipLoop(std::vector<LoopState>& loops, std::string_view target, const RuntimeValue& value);
[[noreturn]] inline void emitLoopFlow(std::vector<LoopState>& loops, std::string_view target, FlowKind kind)
{
    const std::string_view member = kind == FlowKind::Break ? "break" : (kind == FlowKind::Continue ? "continue" : "restart");
    auto& state = findLoop(loops, target, member);
    if (kind == FlowKind::Restart && !state.supportsRestartSkip)
        throw std::runtime_error("restart is only available for for loops");
    throw FlowSignal{kind, target == "loop" ? std::string{} : std::string(target)};
}

// Fast native checked arithmetic for all fixed-width scalar types.
namespace detail {

[[noreturn]] inline void throwIntOverflow(unsigned bits, bool isUnsigned)
{
    throw std::runtime_error(std::string("Integer overflow for ") + (isUnsigned ? "uint" : "int") + std::to_string(bits));
}

template <typename T, unsigned Bits>
inline T addSigned(T a, T b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) + static_cast<std::int64_t>(b);
    if (r < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        r > static_cast<std::int64_t>(std::numeric_limits<T>::max()))
        throwIntOverflow(Bits, false);
    return static_cast<T>(r);
}

template <typename T, unsigned Bits>
inline T subSigned(T a, T b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b);
    if (r < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        r > static_cast<std::int64_t>(std::numeric_limits<T>::max()))
        throwIntOverflow(Bits, false);
    return static_cast<T>(r);
}

template <typename T, unsigned Bits>
inline T mulSigned(T a, T b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) * static_cast<std::int64_t>(b);
    if (r < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        r > static_cast<std::int64_t>(std::numeric_limits<T>::max()))
        throwIntOverflow(Bits, false);
    return static_cast<T>(r);
}

template <typename T, unsigned Bits>
inline T divSigned(T a, T b)
{
    if (b == 0) throw std::runtime_error("Division by zero");
    if (a == std::numeric_limits<T>::min() && b == static_cast<T>(-1))
        throwIntOverflow(Bits, false);
    return static_cast<T>(a / b);
}

template <typename T>
inline T modSigned(T a, T b)
{
    if (b == 0) throw std::runtime_error("Remainder by zero");
    if (a == std::numeric_limits<T>::min() && b == static_cast<T>(-1)) return 0;
    return static_cast<T>(a % b);
}

template <typename T, unsigned Bits>
inline T negSigned(T a)
{
    if (a == std::numeric_limits<T>::min()) throwIntOverflow(Bits, false);
    return static_cast<T>(-static_cast<std::int64_t>(a));
}

template <typename T, unsigned Bits>
inline T addUnsigned(T a, T b)
{
    const std::uint64_t r = static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b);
    if (r > static_cast<std::uint64_t>(std::numeric_limits<T>::max()))
        throwIntOverflow(Bits, true);
    return static_cast<T>(r);
}

template <typename T>
inline T subUnsigned(T a, T b)
{
    if (a < b) throw std::runtime_error("Unsigned integer underflow");
    return static_cast<T>(a - b);
}

template <typename T, unsigned Bits>
inline T mulUnsigned(T a, T b)
{
    const std::uint64_t r = static_cast<std::uint64_t>(a) * static_cast<std::uint64_t>(b);
    if (r > static_cast<std::uint64_t>(std::numeric_limits<T>::max()))
        throwIntOverflow(Bits, true);
    return static_cast<T>(r);
}

template <typename T>
inline T divUnsigned(T a, T b)
{
    if (b == 0) throw std::runtime_error("Division by zero");
    return static_cast<T>(a / b);
}

template <typename T>
inline T modUnsigned(T a, T b)
{
    if (b == 0) throw std::runtime_error("Remainder by zero");
    return static_cast<T>(a % b);
}

} // namespace detail

inline std::int8_t addI8(std::int8_t a, std::int8_t b) { return detail::addSigned<std::int8_t, 8>(a, b); }
inline std::int8_t subI8(std::int8_t a, std::int8_t b) { return detail::subSigned<std::int8_t, 8>(a, b); }
inline std::int8_t mulI8(std::int8_t a, std::int8_t b) { return detail::mulSigned<std::int8_t, 8>(a, b); }
inline std::int8_t divI8(std::int8_t a, std::int8_t b) { return detail::divSigned<std::int8_t, 8>(a, b); }
inline std::int8_t modI8(std::int8_t a, std::int8_t b) { return detail::modSigned<std::int8_t>(a, b); }
inline std::int8_t negI8(std::int8_t a) { return detail::negSigned<std::int8_t, 8>(a); }

inline std::int16_t addI16(std::int16_t a, std::int16_t b) { return detail::addSigned<std::int16_t, 16>(a, b); }
inline std::int16_t subI16(std::int16_t a, std::int16_t b) { return detail::subSigned<std::int16_t, 16>(a, b); }
inline std::int16_t mulI16(std::int16_t a, std::int16_t b) { return detail::mulSigned<std::int16_t, 16>(a, b); }
inline std::int16_t divI16(std::int16_t a, std::int16_t b) { return detail::divSigned<std::int16_t, 16>(a, b); }
inline std::int16_t modI16(std::int16_t a, std::int16_t b) { return detail::modSigned<std::int16_t>(a, b); }
inline std::int16_t negI16(std::int16_t a) { return detail::negSigned<std::int16_t, 16>(a); }

inline std::int32_t addI32(std::int32_t a, std::int32_t b) { return detail::addSigned<std::int32_t, 32>(a, b); }
inline std::int32_t subI32(std::int32_t a, std::int32_t b) { return detail::subSigned<std::int32_t, 32>(a, b); }
inline std::int32_t mulI32(std::int32_t a, std::int32_t b) { return detail::mulSigned<std::int32_t, 32>(a, b); }
inline std::int32_t divI32(std::int32_t a, std::int32_t b) { return detail::divSigned<std::int32_t, 32>(a, b); }
inline std::int32_t modI32(std::int32_t a, std::int32_t b) { return detail::modSigned<std::int32_t>(a, b); }
inline std::int32_t negI32(std::int32_t a) { return detail::negSigned<std::int32_t, 32>(a); }

inline std::uint8_t addU8(std::uint8_t a, std::uint8_t b) { return detail::addUnsigned<std::uint8_t, 8>(a, b); }
inline std::uint8_t subU8(std::uint8_t a, std::uint8_t b) { return detail::subUnsigned<std::uint8_t>(a, b); }
inline std::uint8_t mulU8(std::uint8_t a, std::uint8_t b) { return detail::mulUnsigned<std::uint8_t, 8>(a, b); }
inline std::uint8_t divU8(std::uint8_t a, std::uint8_t b) { return detail::divUnsigned<std::uint8_t>(a, b); }
inline std::uint8_t modU8(std::uint8_t a, std::uint8_t b) { return detail::modUnsigned<std::uint8_t>(a, b); }

inline std::uint16_t addU16(std::uint16_t a, std::uint16_t b) { return detail::addUnsigned<std::uint16_t, 16>(a, b); }
inline std::uint16_t subU16(std::uint16_t a, std::uint16_t b) { return detail::subUnsigned<std::uint16_t>(a, b); }
inline std::uint16_t mulU16(std::uint16_t a, std::uint16_t b) { return detail::mulUnsigned<std::uint16_t, 16>(a, b); }
inline std::uint16_t divU16(std::uint16_t a, std::uint16_t b) { return detail::divUnsigned<std::uint16_t>(a, b); }
inline std::uint16_t modU16(std::uint16_t a, std::uint16_t b) { return detail::modUnsigned<std::uint16_t>(a, b); }

inline std::uint32_t addU32(std::uint32_t a, std::uint32_t b) { return detail::addUnsigned<std::uint32_t, 32>(a, b); }
inline std::uint32_t subU32(std::uint32_t a, std::uint32_t b) { return detail::subUnsigned<std::uint32_t>(a, b); }
inline std::uint32_t mulU32(std::uint32_t a, std::uint32_t b) { return detail::mulUnsigned<std::uint32_t, 32>(a, b); }
inline std::uint32_t divU32(std::uint32_t a, std::uint32_t b) { return detail::divUnsigned<std::uint32_t>(a, b); }
inline std::uint32_t modU32(std::uint32_t a, std::uint32_t b) { return detail::modUnsigned<std::uint32_t>(a, b); }

inline std::uint64_t addU64(std::uint64_t a, std::uint64_t b)
{
#if defined(__GNUC__) || defined(__clang__)
    std::uint64_t r = 0;
    if (__builtin_add_overflow(a, b, &r)) detail::throwIntOverflow(64, true);
    return r;
#else
    const std::uint64_t r = a + b;
    if (r < a) detail::throwIntOverflow(64, true);
    return r;
#endif
}

inline std::uint64_t subU64(std::uint64_t a, std::uint64_t b) { return detail::subUnsigned<std::uint64_t>(a, b); }

inline std::uint64_t mulU64(std::uint64_t a, std::uint64_t b)
{
#if defined(__GNUC__) || defined(__clang__)
    std::uint64_t r = 0;
    if (__builtin_mul_overflow(a, b, &r)) detail::throwIntOverflow(64, true);
    return r;
#elif defined(_MSC_VER) && defined(_M_X64)
    std::uint64_t hi = 0;
    const std::uint64_t lo = _umul128(a, b, &hi);
    if (hi != 0) detail::throwIntOverflow(64, true);
    return lo;
#else
    if (b != 0 && a > std::numeric_limits<std::uint64_t>::max() / b) detail::throwIntOverflow(64, true);
    return a * b;
#endif
}

inline std::uint64_t divU64(std::uint64_t a, std::uint64_t b) { return detail::divUnsigned<std::uint64_t>(a, b); }
inline std::uint64_t modU64(std::uint64_t a, std::uint64_t b) { return detail::modUnsigned<std::uint64_t>(a, b); }

inline std::int64_t addI64(std::int64_t a, std::int64_t b)
{
#if defined(__GNUC__) || defined(__clang__)
    std::int64_t r = 0;
    if (__builtin_add_overflow(a, b, &r)) throw std::runtime_error("Integer overflow for int64");
    return r;
#else
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b))
        throw std::runtime_error("Integer overflow for int64");
    return a + b;
#endif
}

inline std::int64_t subI64(std::int64_t a, std::int64_t b)
{
#if defined(__GNUC__) || defined(__clang__)
    std::int64_t r = 0;
    if (__builtin_sub_overflow(a, b, &r)) throw std::runtime_error("Integer overflow for int64");
    return r;
#else
    if ((b < 0 && a > std::numeric_limits<std::int64_t>::max() + b) ||
        (b > 0 && a < std::numeric_limits<std::int64_t>::min() + b))
        throw std::runtime_error("Integer overflow for int64");
    return a - b;
#endif
}

inline std::int64_t mulI64(std::int64_t a, std::int64_t b)
{
#if defined(__GNUC__) || defined(__clang__)
    std::int64_t r = 0;
    if (__builtin_mul_overflow(a, b, &r)) throw std::runtime_error("Integer overflow for int64");
    return r;
#else
    if (a == 0 || b == 0) return 0;
    if (a == -1 && b == std::numeric_limits<std::int64_t>::min()) throw std::runtime_error("Integer overflow for int64");
    if (b == -1 && a == std::numeric_limits<std::int64_t>::min()) throw std::runtime_error("Integer overflow for int64");
    const std::int64_t r = static_cast<std::int64_t>(static_cast<std::uint64_t>(a) * static_cast<std::uint64_t>(b));
    if (r / b != a) throw std::runtime_error("Integer overflow for int64");
    return r;
#endif
}

inline std::int64_t divI64(std::int64_t a, std::int64_t b)
{
    if (b == 0) throw std::runtime_error("Division by zero");
    if (a == std::numeric_limits<std::int64_t>::min() && b == -1)
        throw std::runtime_error("Integer overflow for int64");
    return a / b;
}

inline std::int64_t modI64(std::int64_t a, std::int64_t b)
{
    if (b == 0) throw std::runtime_error("Remainder by zero");
    if (a == std::numeric_limits<std::int64_t>::min() && b == -1) return 0;
    return a % b;
}

inline std::int64_t negI64(std::int64_t a)
{
    if (a == std::numeric_limits<std::int64_t>::min())
        throw std::runtime_error("Integer overflow for int64");
    return -a;
}

// 128-bit integer checked arithmetic (two's-complement NativeI128, UInt128).
inline NativeI128 addI128(NativeI128 a, NativeI128 b)
{
#if defined(__SIZEOF_INT128__)
    __int128 av = (static_cast<__int128>(a.hi) << 64) | a.lo;
    __int128 bv = (static_cast<__int128>(b.hi) << 64) | b.lo;
    __int128 rv = 0;
    if (__builtin_add_overflow(av, bv, &rv)) throw std::runtime_error("Integer overflow for int128");
    return {static_cast<std::uint64_t>(rv), static_cast<std::int64_t>(rv >> 64)};
#else
    const std::uint64_t lo = a.lo + b.lo;
    const std::uint64_t carry = lo < a.lo ? 1 : 0;
    const std::uint64_t ahi = static_cast<std::uint64_t>(a.hi);
    const std::uint64_t bhi = static_cast<std::uint64_t>(b.hi);
    const std::uint64_t hi = ahi + bhi + carry;
    const bool signA = a.hi < 0;
    const bool signB = b.hi < 0;
    const bool signR = static_cast<std::int64_t>(hi) < 0;
    if (signA == signB && signR != signA) throw std::runtime_error("Integer overflow for int128");
    return {lo, static_cast<std::int64_t>(hi)};
#endif
}

inline NativeI128 subI128(NativeI128 a, NativeI128 b)
{
#if defined(__SIZEOF_INT128__)
    __int128 av = (static_cast<__int128>(a.hi) << 64) | a.lo;
    __int128 bv = (static_cast<__int128>(b.hi) << 64) | b.lo;
    __int128 rv = 0;
    if (__builtin_sub_overflow(av, bv, &rv)) throw std::runtime_error("Integer overflow for int128");
    return {static_cast<std::uint64_t>(rv), static_cast<std::int64_t>(rv >> 64)};
#else
    const std::uint64_t lo = a.lo - b.lo;
    const std::uint64_t borrow = a.lo < b.lo ? 1 : 0;
    const std::uint64_t hi = static_cast<std::uint64_t>(a.hi) - static_cast<std::uint64_t>(b.hi) - borrow;
    const bool signA = a.hi < 0;
    const bool signB = b.hi < 0;
    const bool signR = static_cast<std::int64_t>(hi) < 0;
    if (signA != signB && signR != signA) throw std::runtime_error("Integer overflow for int128");
    return {lo, static_cast<std::int64_t>(hi)};
#endif
}

inline NativeI128 mulI128(NativeI128 a, NativeI128 b)
{
    const bool neg = a.isNegative() != b.isNegative();
    bool overflow = false;
    const UInt128 mag = UInt128::multiply(a.magnitude(), b.magnitude(), overflow);
    if (overflow) throw std::runtime_error("128-bit integer overflow");
    if (neg) {
        constexpr UInt128 maxNeg{UINT64_C(1) << 63, 0};
        if (maxNeg < mag) throw std::runtime_error("Integer overflow for int128");
    } else {
        constexpr UInt128 maxPos{(UINT64_C(1) << 63) - 1, UINT64_MAX};
        if (maxPos < mag) throw std::runtime_error("Integer overflow for int128");
    }
    return NativeI128::fromMagnitude(mag, neg);
}

inline NativeI128 divI128(NativeI128 a, NativeI128 b)
{
    const UInt128 bm = b.magnitude();
    if (bm == UInt128{}) throw std::runtime_error("Division by zero");
    const bool neg = a.isNegative() != b.isNegative();
    UInt128 rem{};
    const UInt128 q = UInt128::divide(a.magnitude(), bm, rem);
    if (!neg) {
        constexpr UInt128 maxPos{(UINT64_C(1) << 63) - 1, UINT64_MAX};
        if (maxPos < q) throw std::runtime_error("Integer overflow for int128");
    }
    return NativeI128::fromMagnitude(q, neg && q != UInt128{});
}

inline NativeI128 modI128(NativeI128 a, NativeI128 b)
{
    const UInt128 bm = b.magnitude();
    if (bm == UInt128{}) throw std::runtime_error("Remainder by zero");
    UInt128 rem{};
    UInt128::divide(a.magnitude(), bm, rem);
    return NativeI128::fromMagnitude(rem, a.isNegative() && rem != UInt128{});
}

inline NativeI128 negI128(NativeI128 a)
{
    if (a.hi == std::numeric_limits<std::int64_t>::min() && a.lo == 0)
        throw std::runtime_error("Integer overflow for int128");
    return NativeI128::fromMagnitude(a.magnitude(), !a.isNegative() && (a.hi != 0 || a.lo != 0));
}

inline UInt128 addU128(UInt128 a, UInt128 b)
{
    bool overflow = false;
    const UInt128 r = UInt128::add(a, b, overflow);
    if (overflow) throw std::runtime_error("128-bit integer overflow");
    return r;
}

inline UInt128 subU128(UInt128 a, UInt128 b)
{
    if (a < b) throw std::runtime_error("Unsigned integer underflow");
    return UInt128::subtract(a, b);
}

inline UInt128 mulU128(UInt128 a, UInt128 b)
{
    bool overflow = false;
    const UInt128 r = UInt128::multiply(a, b, overflow);
    if (overflow) throw std::runtime_error("128-bit integer overflow");
    return r;
}

inline UInt128 divU128(UInt128 a, UInt128 b)
{
    if (b == UInt128{}) throw std::runtime_error("Division by zero");
    UInt128 rem{};
    return UInt128::divide(a, b, rem);
}

inline UInt128 modU128(UInt128 a, UInt128 b)
{
    if (b == UInt128{}) throw std::runtime_error("Remainder by zero");
    UInt128 rem{};
    UInt128::divide(a, b, rem);
    return rem;
}

template <typename T, typename MulFn>
inline T intPowSigned(T base, std::int64_t exp, MulFn mulFn)
{
    if (exp < 0) throw std::runtime_error("Exponent must be non-negative for integer values");
    T result = static_cast<T>(1);
    std::uint64_t e = static_cast<std::uint64_t>(exp);
    while (e != 0) {
        if (e & 1) result = mulFn(result, base);
        e >>= 1;
        if (e != 0) base = mulFn(base, base);
    }
    return result;
}

template <typename T, typename MulFn>
inline T intPowUnsigned(T base, std::uint64_t exp, MulFn mulFn)
{
    T result = static_cast<T>(1);
    while (exp != 0) {
        if (exp & 1) result = mulFn(result, base);
        exp >>= 1;
        if (exp != 0) base = mulFn(base, base);
    }
    return result;
}

inline NativeI128 powI128(NativeI128 base, NativeI128 exp)
{
    if (exp.isNegative()) throw std::runtime_error("Exponent must be non-negative for integer values");
    NativeI128 result = NativeI128::fromSigned(1);
    UInt128 e = exp.magnitude();
    while (e != UInt128{}) {
        if (e.low & 1) result = mulI128(result, base);
        UInt128 rem{};
        e = UInt128::divide(e, {0, 2}, rem);
        if (e != UInt128{}) base = mulI128(base, base);
    }
    return result;
}

inline UInt128 powU128(UInt128 base, UInt128 exp)
{
    UInt128 result{0, 1};
    while (exp != UInt128{}) {
        if (exp.low & 1) result = mulU128(result, base);
        UInt128 rem{};
        exp = UInt128::divide(exp, {0, 2}, rem);
        if (exp != UInt128{}) base = mulU128(base, base);
    }
    return result;
}

// Decimal native operations (direct, zero RuntimeValue boxing)
inline Decimal addDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Add, a, b); }
inline Decimal subDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Subtract, a, b); }
inline Decimal mulDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Multiply, a, b); }
inline Decimal divDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Divide, a, b); }
inline Decimal modDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Remainder, a, b); }
inline Decimal powDec(const Decimal& a, const Decimal& b) { return decimalArithmetic(Operator::Power, a, b); }
inline Decimal negDec(Decimal a) { if (!(a.coefficient == UInt128{})) a.negative = !a.negative; return a; }

// Exact mixed-signedness conversion helper for arithmetic promotion
template <typename Dst, unsigned Bits, typename Src>
inline Dst mixedToUnsigned(Src value)
{
    if constexpr (std::is_signed_v<Src>) {
        if (value < 0) throw std::runtime_error("Cannot mix negative and unsigned integer values");
        const std::uint64_t u = static_cast<std::uint64_t>(value);
        if (u > static_cast<std::uint64_t>(std::numeric_limits<Dst>::max())) detail::throwIntOverflow(Bits, true);
        return static_cast<Dst>(u);
    } else {
        if (static_cast<std::uint64_t>(value) > static_cast<std::uint64_t>(std::numeric_limits<Dst>::max()))
            detail::throwIntOverflow(Bits, true);
        return static_cast<Dst>(value);
    }
}

inline UInt128 mixedToU128(NativeI128 v)
{
    if (v.isNegative()) throw std::runtime_error("Cannot mix negative and unsigned integer values");
    return v.magnitude();
}

// Exact signed/unsigned integer comparison (handles mixed sign cleanly via std::cmp_*)
template <typename A, typename B>
inline bool cmpIntEq(A a, B b) { return std::cmp_equal(a, b); }
template <typename A, typename B>
inline bool cmpIntNe(A a, B b) { return std::cmp_not_equal(a, b); }
template <typename A, typename B>
inline bool cmpIntLt(A a, B b) { return std::cmp_less(a, b); }
template <typename A, typename B>
inline bool cmpIntLe(A a, B b) { return std::cmp_less_equal(a, b); }
template <typename A, typename B>
inline bool cmpIntGt(A a, B b) { return std::cmp_greater(a, b); }
template <typename A, typename B>
inline bool cmpIntGe(A a, B b) { return std::cmp_greater_equal(a, b); }

inline double checkFinite(double value)
{
    if (!std::isfinite(value)) throw std::runtime_error("Floating-point overflow");
    return value;
}

inline double divF64(double a, double b)
{
    if (b == 0.0) throw std::runtime_error("Division by zero");
    return checkFinite(a / b);
}

inline double modF64(double a, double b)
{
    if (b == 0.0) throw std::runtime_error("Remainder by zero");
    return checkFinite(std::fmod(a, b));
}

inline float checkFiniteF32(float value)
{
    if (!std::isfinite(value)) throw std::runtime_error("Floating-point overflow");
    return value;
}

inline float divF32(float a, float b)
{
    if (b == 0.0f) throw std::runtime_error("Division by zero");
    return checkFiniteF32(a / b);
}

inline float modF32(float a, float b)
{
    if (b == 0.0f) throw std::runtime_error("Remainder by zero");
    return checkFiniteF32(std::fmod(a, b));
}

// Boxing / unboxing bridges into rift_core's exact value semantics.
RuntimeValue boxI8(std::int8_t value);
RuntimeValue boxI16(std::int16_t value);
RuntimeValue boxI32(std::int32_t value);
RuntimeValue boxI64(std::int64_t value);
RuntimeValue boxI128(NativeI128 value);
RuntimeValue boxU8(std::uint8_t value);
RuntimeValue boxU16(std::uint16_t value);
RuntimeValue boxU32(std::uint32_t value);
RuntimeValue boxU64(std::uint64_t value);
RuntimeValue boxU128(UInt128 value);
RuntimeValue boxSigned(std::int64_t value, unsigned bits);
RuntimeValue boxUnsigned(std::uint64_t value, unsigned bits);
inline RuntimeValue boxVal(const RuntimeValue& value) { return value; }
inline RuntimeValue boxVal(RuntimeValue&& value) { return std::move(value); }
inline RuntimeValue boxVal(bool value) { return value; }
inline RuntimeValue boxVal(char16_t value) { return value; }
inline RuntimeValue boxVal(float value) { return value; }
inline RuntimeValue boxVal(double value) { return value; }
inline RuntimeValue boxVal(const Decimal& value) { return value; }
inline RuntimeValue boxVal(const std::u16string& value) { return value; }
inline RuntimeValue boxVal(std::u16string&& value) { return std::move(value); }
inline RuntimeValue boxVal(const std::string& value) { return value; }
inline RuntimeValue boxVal(std::string&& value) { return std::move(value); }
inline RuntimeValue boxVal(std::int8_t value) { return boxI8(value); }
inline RuntimeValue boxVal(std::int16_t value) { return boxI16(value); }
inline RuntimeValue boxVal(std::int32_t value) { return boxI32(value); }
inline RuntimeValue boxVal(std::int64_t value) { return boxI64(value); }
inline RuntimeValue boxVal(NativeI128 value) { return boxI128(value); }
inline RuntimeValue boxVal(std::uint8_t value) { return boxU8(value); }
inline RuntimeValue boxVal(std::uint16_t value) { return boxU16(value); }
inline RuntimeValue boxVal(std::uint32_t value) { return boxU32(value); }
inline RuntimeValue boxVal(std::uint64_t value) { return boxU64(value); }
inline RuntimeValue boxVal(UInt128 value) { return boxU128(value); }

std::int8_t unboxI8(const RuntimeValue& value, const char* name);
std::int16_t unboxI16(const RuntimeValue& value, const char* name);
std::int32_t unboxI32(const RuntimeValue& value, const char* name);
std::int64_t unboxI64(const RuntimeValue& value, const char* name);
NativeI128 unboxI128(const RuntimeValue& value, const char* name);
std::uint8_t unboxU8(const RuntimeValue& value, const char* name);
std::uint16_t unboxU16(const RuntimeValue& value, const char* name);
std::uint32_t unboxU32(const RuntimeValue& value, const char* name);
std::uint64_t unboxU64(const RuntimeValue& value, const char* name);
UInt128 unboxU128(const RuntimeValue& value, const char* name);
float unboxF32(const RuntimeValue& value, const char* name);
double unboxF64(const RuntimeValue& value, const char* name);
Decimal unboxDecimal(const RuntimeValue& value, const char* name);
bool unboxBool(const RuntimeValue& value, const char* context);
char16_t unboxChar(const RuntimeValue& value, const char* name);
std::u16string unboxString(const RuntimeValue& value, const char* name);

// Direct scalar conversion helpers (avoid RuntimeValue boxing for known scalar types)
template <typename Dst, unsigned Bits, typename Src>
inline Dst convertSignedFromInt(Src value, const char* name)
{
    if constexpr (std::is_signed_v<Src>) {
        const std::int64_t v = static_cast<std::int64_t>(value);
        if (v < static_cast<std::int64_t>(std::numeric_limits<Dst>::min()) ||
            v > static_cast<std::int64_t>(std::numeric_limits<Dst>::max()))
            throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of int" + std::to_string(Bits));
        return static_cast<Dst>(v);
    } else {
        const std::uint64_t v = static_cast<std::uint64_t>(value);
        if (v > static_cast<std::uint64_t>(std::numeric_limits<Dst>::max()))
            throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of int" + std::to_string(Bits));
        return static_cast<Dst>(v);
    }
}

template <typename Dst, unsigned Bits, typename Src>
inline Dst convertUnsignedFromInt(Src value, const char* name)
{
    if constexpr (std::is_signed_v<Src>) {
        if (value < 0) throw std::runtime_error("Unsigned integer cannot be negative");
        const std::uint64_t v = static_cast<std::uint64_t>(value);
        if (v > static_cast<std::uint64_t>(std::numeric_limits<Dst>::max()))
            throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of uint" + std::to_string(Bits));
        return static_cast<Dst>(v);
    } else {
        const std::uint64_t v = static_cast<std::uint64_t>(value);
        if (v > static_cast<std::uint64_t>(std::numeric_limits<Dst>::max()))
            throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of uint" + std::to_string(Bits));
        return static_cast<Dst>(v);
    }
}

inline float checkFloatRange(double value, const char* name)
{
    const float r = static_cast<float>(value);
    if (!std::isfinite(r)) throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of float");
    return r;
}

inline double checkDoubleRange(double value, const char* name)
{
    if (!std::isfinite(value)) throw std::runtime_error(std::string("Value for '") + name + "' is outside the range of double");
    return value;
}

Decimal decimalFromSigned(std::int64_t value);
Decimal decimalFromUnsigned(std::uint64_t value);
Decimal decimalFromI128(NativeI128 value);
Decimal decimalFromU128(UInt128 value);
double i128ToDouble(NativeI128 value);
double u128ToDouble(UInt128 value);
float i128ToFloat(NativeI128 value, const char* name);
float u128ToFloat(UInt128 value, const char* name);
float decimalToFloat(const Decimal& value, const char* name);
double decimalToDouble(const Decimal& value, const char* name);

RuntimeValue validate(RuntimeValue value, std::string_view type, const char* name);
RuntimeValue applyNumeric(Operator op, const RuntimeValue& left, const RuntimeValue& right);
RuntimeValue addValues(Operator op, RuntimeValue left, RuntimeValue right);
RuntimeValue compoundAddAssign(RuntimeValue current, RuntimeValue right);
RuntimeValue negateVal(const RuntimeValue& value);
bool compare(const RuntimeValue& left, const RuntimeValue& right, Operator op);
bool requireBool(const RuntimeValue& value, const char* context);
RuntimeValue cloneVal(const RuntimeValue& value);

RuntimeValue makeArray(std::string_view elementType, std::vector<RuntimeValue> items);
RuntimeValue indexGet(const RuntimeValue& arrayValue, const std::vector<RuntimeValue>& indices);
RuntimeValue indexGet1(const RuntimeValue& arrayValue, const RuntimeValue& indexValue);
void indexSet(RuntimeValue& arrayValue, const std::vector<RuntimeValue>& indices, RuntimeValue assigned);
void indexSet1(RuntimeValue& arrayValue, const RuntimeValue& indexValue, RuntimeValue assigned);
void appendItem(RuntimeValue& arrayValue, std::string_view varType, bool isConst, const char* varName, RuntimeValue item);
RuntimeValue arrayLength(const RuntimeValue& arrayValue);

// Typed copy-on-write array with intrusive non-atomic refcounting for native codegen.
template <typename T>
struct CowArray {
    struct Block {
        std::size_t refCount = 1;
        std::vector<T> elements;
        Block() = default;
        explicit Block(std::vector<T> items) : elements(std::move(items)) {}
    };

    using value_type = T;
    Block* block = nullptr;

    CowArray() = default;
    explicit CowArray(std::vector<T> items) : block(new Block(std::move(items))) {}
    CowArray(std::initializer_list<T> items) : block(new Block(std::vector<T>(items))) {}
    CowArray(const CowArray& other) noexcept : block(other.block)
    {
        if (block) ++block->refCount;
    }
    CowArray(CowArray&& other) noexcept : block(other.block)
    {
        other.block = nullptr;
    }
    CowArray& operator=(const CowArray& other) noexcept
    {
        if (this != &other) {
            release();
            block = other.block;
            if (block) ++block->refCount;
        }
        return *this;
    }
    CowArray& operator=(CowArray&& other) noexcept
    {
        if (this != &other) {
            release();
            block = other.block;
            other.block = nullptr;
        }
        return *this;
    }
    ~CowArray() { release(); }

    void release() noexcept
    {
        if (block && --block->refCount == 0) {
            delete block;
        }
        block = nullptr;
    }

    void detach()
    {
        if (!block) {
            block = new Block();
        } else if (block->refCount > 1) {
            Block* copy = new Block(block->elements);
            --block->refCount;
            block = copy;
        }
    }

    bool valid() const noexcept { return block != nullptr; }

    std::int32_t lengthI32() const
    {
        if (!block) throw std::runtime_error("length requires an array");
        if (block->elements.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
            throw std::runtime_error("Integer overflow for int32");
        return static_cast<std::int32_t>(block->elements.size());
    }

    std::size_t size() const
    {
        if (!block) throw std::runtime_error("length requires an array");
        return block->elements.size();
    }

    using GetResult = std::conditional_t<std::is_trivially_copyable_v<T>, T, const T&>;

    GetResult get(std::uint64_t index) const
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        return block->elements[static_cast<std::size_t>(index)];
    }

    GetResult getSigned(std::int64_t index) const
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        return get(static_cast<std::uint64_t>(index));
    }

    const T& crefAt(std::uint64_t index) const
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        return block->elements[static_cast<std::size_t>(index)];
    }

    const T& crefAtSigned(std::int64_t index) const
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        return crefAt(static_cast<std::uint64_t>(index));
    }

    T& refAt(std::uint64_t index)
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        detach();
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        return block->elements[static_cast<std::size_t>(index)];
    }

    T& refAtSigned(std::int64_t index)
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        return refAt(static_cast<std::uint64_t>(index));
    }

    void set(std::uint64_t index, T value)
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        detach();
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        block->elements[static_cast<std::size_t>(index)] = std::move(value);
    }

    void setSigned(std::int64_t index, T value)
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        set(static_cast<std::uint64_t>(index), std::move(value));
    }

    void append(T value, bool isConst, const char* varName)
    {
        if (isConst) throw std::runtime_error(std::string("Cannot mutate const array: ") + varName);
        detach();
        block->elements.push_back(std::move(value));
    }
};

template <typename T>
struct IsCowArray : std::false_type {};
template <typename T>
struct IsCowArray<CowArray<T>> : std::true_type {};

template <typename T>
inline RuntimeValue boxCowArray(const CowArray<T>& arr, std::string_view elemType)
{
    if (!arr.block) return std::monostate{};
    auto out = std::make_shared<RuntimeArray>();
    out->elementType = std::string(elemType);
    out->elements.reserve(arr.block->elements.size());
    if constexpr (IsCowArray<T>::value) {
        const std::string_view innerElem = elemType.ends_with("[]") ? elemType.substr(0, elemType.size() - 2) : elemType;
        for (const auto& elem : arr.block->elements) {
            out->elements.push_back(boxCowArray(elem, innerElem));
        }
    } else {
        for (const auto& elem : arr.block->elements) {
            out->elements.push_back(boxVal(elem));
        }
    }
    return out;
}

template <typename T>
inline T unboxScalarForArray(const RuntimeValue& value, std::string_view elemType, const char* name);

template <typename T>
inline CowArray<T> unboxCowArray(const RuntimeValue& value, std::string_view arrType, const char* name)
{
    const RuntimeValue checked = validate(value, arrType, name);
    const auto& arr = std::get<std::shared_ptr<RuntimeArray>>(checked);
    std::vector<T> items;
    items.reserve(arr->elements.size());
    const std::string_view elemType = arrType.ends_with("[]") ? arrType.substr(0, arrType.size() - 2) : arrType;
    if constexpr (IsCowArray<T>::value) {
        for (const auto& elem : arr->elements) {
            items.push_back(unboxCowArray<typename T::value_type>(elem, elemType, "array element"));
        }
    } else {
        for (const auto& elem : arr->elements) {
            items.push_back(unboxScalarForArray<T>(elem, elemType, "array element"));
        }
    }
    return CowArray<T>(std::move(items));
}

template <typename T>
inline T unboxScalarForArray(const RuntimeValue& value, std::string_view, const char* name)
{
    if constexpr (std::is_same_v<T, bool>) return unboxBool(value, name);
    else if constexpr (std::is_same_v<T, std::int8_t>) return unboxI8(value, name);
    else if constexpr (std::is_same_v<T, std::int16_t>) return unboxI16(value, name);
    else if constexpr (std::is_same_v<T, std::int32_t>) return unboxI32(value, name);
    else if constexpr (std::is_same_v<T, std::int64_t>) return unboxI64(value, name);
    else if constexpr (std::is_same_v<T, NativeI128>) return unboxI128(value, name);
    else if constexpr (std::is_same_v<T, std::uint8_t>) return unboxU8(value, name);
    else if constexpr (std::is_same_v<T, std::uint16_t>) return unboxU16(value, name);
    else if constexpr (std::is_same_v<T, std::uint32_t>) return unboxU32(value, name);
    else if constexpr (std::is_same_v<T, std::uint64_t>) return unboxU64(value, name);
    else if constexpr (std::is_same_v<T, UInt128>) return unboxU128(value, name);
    else if constexpr (std::is_same_v<T, float>) return unboxF32(value, name);
    else if constexpr (std::is_same_v<T, double>) return unboxF64(value, name);
    else if constexpr (std::is_same_v<T, Decimal>) return unboxDecimal(value, name);
    else if constexpr (std::is_same_v<T, char16_t>) return unboxChar(value, name);
    else if constexpr (std::is_same_v<T, std::u16string>) return unboxString(value, name);
    else static_assert(!sizeof(T*), "Unsupported CowArray element type");
}

RuntimeValue boxArrayI32(const CowArray<std::int32_t>& arr);
RuntimeValue boxArrayI64(const CowArray<std::int64_t>& arr);
RuntimeValue boxArrayF64(const CowArray<double>& arr);
CowArray<std::int32_t> unboxArrayI32(const RuntimeValue& value, const char* name);
CowArray<std::int64_t> unboxArrayI64(const RuntimeValue& value, const char* name);
CowArray<double> unboxArrayF64(const RuntimeValue& value, const char* name);
inline RuntimeValue boxVal(const CowArray<std::int32_t>& arr) { return boxArrayI32(arr); }
inline RuntimeValue boxVal(const CowArray<std::int64_t>& arr) { return boxArrayI64(arr); }
inline RuntimeValue boxVal(const CowArray<double>& arr) { return boxArrayF64(arr); }

std::string inferType(const RuntimeValue& value);
std::string valueTypeName(const RuntimeValue& value);
RuntimeValue typeBuiltin(FastCall call, const std::vector<RuntimeValue>& args);
void printValues(bool newline, const std::vector<RuntimeValue>& values);
void printEmpty(bool newline);
void printBool(bool newline, bool value);
void printI8(bool newline, std::int8_t value);
void printI16(bool newline, std::int16_t value);
void printI32(bool newline, std::int32_t value);
void printI64(bool newline, std::int64_t value);
void printI128(bool newline, NativeI128 value);
void printU8(bool newline, std::uint8_t value);
void printU16(bool newline, std::uint16_t value);
void printU32(bool newline, std::uint32_t value);
void printU64(bool newline, std::uint64_t value);
void printU128(bool newline, UInt128 value);
void printF32(bool newline, float value);
void printF64(bool newline, double value);
void printDecimal(bool newline, const Decimal& value);
void printChar(bool newline, char16_t value);
void printStr(bool newline, const std::u16string& value);

// Type-erased print argument collector so generated C++ does not instantiate
// std::vector<RuntimeValue> or std::variant move/copy/destroy machinery.
struct PrintArgs {
    void* data = nullptr;
    explicit PrintArgs(std::size_t reserve = 0);
    ~PrintArgs();
    PrintArgs(const PrintArgs&) = delete;
    PrintArgs& operator=(const PrintArgs&) = delete;
    void push(bool value);
    void push(std::int8_t value);
    void push(std::int16_t value);
    void push(std::int32_t value);
    void push(std::int64_t value);
    void push(NativeI128 value);
    void push(std::uint8_t value);
    void push(std::uint16_t value);
    void push(std::uint32_t value);
    void push(std::uint64_t value);
    void push(UInt128 value);
    void push(float value);
    void push(double value);
    void push(const Decimal& value);
    void push(char16_t value);
    void push(const std::u16string& value);
    void push(const RuntimeValue& value);
    void emit(bool newline) const;
};
std::uint64_t toLoopCount(const RuntimeValue& value, const char* purpose);
void ensureInitialized(const RuntimeValue& value, const char* name);
RuntimeValue makeIntFromLiteral(std::uint64_t high, std::uint64_t low, bool negative, bool isUnsigned, std::uint8_t bitWidth);
RuntimeValue makeDecimalFromParts(std::uint64_t high, std::uint64_t low, bool negative, std::uint32_t scale);

}
