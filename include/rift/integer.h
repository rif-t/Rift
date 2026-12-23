#pragma once

#include <cstdint>
#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>
#endif

namespace rift {

struct UInt128
{
    std::uint64_t high = 0;
    std::uint64_t low = 0;

    friend bool operator==(UInt128 a, UInt128 b) { return a.high == b.high && a.low == b.low; }
    friend bool operator!=(UInt128 a, UInt128 b) { return !(a == b); }
    friend bool operator<(UInt128 a, UInt128 b) { return a.high < b.high || (a.high == b.high && a.low < b.low); }
    friend bool operator<=(UInt128 a, UInt128 b) { return !(b < a); }
    friend bool operator>(UInt128 a, UInt128 b) { return b < a; }
    friend bool operator>=(UInt128 a, UInt128 b) { return !(a < b); }

    static UInt128 add(UInt128 a, UInt128 b, bool& overflow)
    {
        if (a.high == 0 && b.high == 0) {
            const auto low = a.low + b.low;
            overflow = low < a.low;
            return {0, low};
        }
        UInt128 r{a.high + b.high, a.low + b.low};
        const bool highOverflow = r.high < a.high;
        const bool carry = r.low < a.low;
        const auto oldHigh = r.high;
        r.high += static_cast<std::uint64_t>(carry);
        overflow = highOverflow || r.high < oldHigh;
        return r;
    }

    static UInt128 subtract(UInt128 a, UInt128 b)
    {
        const auto borrow = a.low < b.low;
        return {a.high - b.high - static_cast<std::uint64_t>(borrow), a.low - b.low};
    }

    static UInt128 multiply(UInt128 a, UInt128 b, bool& overflow)
    {
        if (a.high == 0 && b.high == 0) {
#if defined(_MSC_VER) && defined(_M_X64)
            std::uint64_t high = 0;
            const std::uint64_t low = _umul128(a.low, b.low, &high);
            overflow = false;
            return {high, low};
#elif defined(__SIZEOF_INT128__)
            using NativeUInt128 = unsigned __int128;
            const NativeUInt128 product = static_cast<NativeUInt128>(a.low) * b.low;
            overflow = false;
            return {static_cast<std::uint64_t>(product >> 64), static_cast<std::uint64_t>(product)};
#else
            if (b.low == 0 || a.low <= UINT64_MAX / b.low) {
                overflow = false;
                return {0, a.low * b.low};
            }
#endif
        }
        std::uint32_t x[4] = {static_cast<std::uint32_t>(a.low), static_cast<std::uint32_t>(a.low >> 32), static_cast<std::uint32_t>(a.high), static_cast<std::uint32_t>(a.high >> 32)};
        std::uint32_t y[4] = {static_cast<std::uint32_t>(b.low), static_cast<std::uint32_t>(b.low >> 32), static_cast<std::uint32_t>(b.high), static_cast<std::uint32_t>(b.high >> 32)};
        std::uint32_t z[8]{};
        for (int i = 0; i < 4; ++i) {
            std::uint64_t carry = 0;
            for (int j = 0; j < 4; ++j) {
                const std::uint64_t cur = static_cast<std::uint64_t>(x[i]) * y[j] + z[i + j] + carry;
                z[i + j] = static_cast<std::uint32_t>(cur);
                carry = cur >> 32;
            }
            int k = i + 4;
            while (carry && k < 8) {
                const std::uint64_t cur = static_cast<std::uint64_t>(z[k]) + carry;
                z[k++] = static_cast<std::uint32_t>(cur);
                carry = cur >> 32;
            }
        }
        overflow = z[4] || z[5] || z[6] || z[7];
        return {(static_cast<std::uint64_t>(z[3]) << 32) | z[2], (static_cast<std::uint64_t>(z[1]) << 32) | z[0]};
    }

    static UInt128 divide(UInt128 value, UInt128 divisor, UInt128& remainder)
    {
        if (divisor == UInt128{}) throw std::runtime_error("Division by zero");
        if (value.high == 0 && divisor.high == 0) {
            remainder = {0, value.low % divisor.low};
            return {0, value.low / divisor.low};
        }
#if defined(_MSC_VER) && defined(_M_X64)
        if (divisor.high == 0) {
            const std::uint64_t quotientHigh = value.high / divisor.low;
            const std::uint64_t remainderHigh = value.high % divisor.low;
            std::uint64_t remainderLow = 0;
            const std::uint64_t quotientLow = _udiv128(remainderHigh, value.low, divisor.low, &remainderLow);
            remainder = {0, remainderLow};
            return {quotientHigh, quotientLow};
        }
#elif defined(__SIZEOF_INT128__)
        using NativeUInt128 = unsigned __int128;
        const NativeUInt128 nativeValue = (static_cast<NativeUInt128>(value.high) << 64) | value.low;
        const NativeUInt128 nativeDivisor = (static_cast<NativeUInt128>(divisor.high) << 64) | divisor.low;
        const NativeUInt128 nativeQuotient = nativeValue / nativeDivisor;
        const NativeUInt128 nativeRemainder = nativeValue % nativeDivisor;
        remainder = {static_cast<std::uint64_t>(nativeRemainder >> 64), static_cast<std::uint64_t>(nativeRemainder)};
        return {static_cast<std::uint64_t>(nativeQuotient >> 64), static_cast<std::uint64_t>(nativeQuotient)};
#endif
        UInt128 quotient{}, rem{};
        for (int bit = 127; bit >= 0; --bit) {
            const bool carry = (rem.high >> 63) != 0;
            rem.high = (rem.high << 1) | (rem.low >> 63);
            rem.low = (rem.low << 1) | (bit >= 64 ? ((value.high >> (bit - 64)) & 1) : ((value.low >> bit) & 1));
            if (carry || !(rem < divisor)) {
                rem = subtract(rem, divisor);
                if (bit >= 64) quotient.high |= std::uint64_t{1} << (bit - 64);
                else quotient.low |= std::uint64_t{1} << bit;
            }
        }
        remainder = rem;
        return quotient;
    }

    static UInt128 parse(const std::string& digits)
    {
        UInt128 value{};
        for (char ch : digits) {
            bool overflow = false;
            value = multiply(value, {0, 10}, overflow);
            if (overflow) throw std::runtime_error("Integer literal exceeds 128-bit range");
            UInt128 next = add(value, {0, static_cast<std::uint64_t>(ch - '0')}, overflow);
            if (overflow) throw std::runtime_error("Integer literal exceeds 128-bit range");
            value = next;
        }
        return value;
    }

    std::string toString() const
    {
        if (*this == UInt128{}) return "0";
        constexpr std::uint64_t decimalChunkBase = UINT64_C(10000000000000000000);
        std::array<std::uint64_t, 3> chunks{};
        std::size_t chunkCount = 0;
        UInt128 value = *this;
        while (!(value == UInt128{})) {
            UInt128 rem{};
            value = divide(value, {0, decimalChunkBase}, rem);
            chunks[chunkCount++] = rem.low;
        }
        std::string result;
        result.reserve(39);
        char digits[20];
        auto [first, error] = std::to_chars(digits, digits + sizeof(digits), chunks[chunkCount - 1]);
        if (error != std::errc{}) throw std::runtime_error("Integer formatting failed");
        result.append(digits, first);
        while (--chunkCount) {
            auto [chunkFirst, chunkError] = std::to_chars(digits, digits + sizeof(digits), chunks[chunkCount - 1]);
            if (chunkError != std::errc{}) throw std::runtime_error("Integer formatting failed");
            const auto digitCount = static_cast<std::size_t>(chunkFirst - digits);
            result.append(19 - digitCount, '0');
            result.append(digits, chunkFirst);
        }
        return result;
    }

    std::string toBase(unsigned base, bool uppercase = false) const
    {
        if (base < 2 || base > 36) throw std::runtime_error("Integer base must be from 2 to 36");
        if (*this == UInt128{}) return "0";
        const char* digits = uppercase ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" : "0123456789abcdefghijklmnopqrstuvwxyz";
        std::string result;
        UInt128 value = *this;
        while (!(value == UInt128{})) {
            UInt128 rem{};
            value = divide(value, {0, base}, rem);
            result.push_back(digits[rem.low]);
        }
        std::reverse(result.begin(), result.end());
        return result;
    }
};

struct NativeI128
{
    std::uint64_t lo = 0;
    std::int64_t hi = 0;

    friend bool operator==(NativeI128 a, NativeI128 b) noexcept { return a.hi == b.hi && a.lo == b.lo; }
    friend bool operator!=(NativeI128 a, NativeI128 b) noexcept { return !(a == b); }
    friend bool operator<(NativeI128 a, NativeI128 b) noexcept { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
    friend bool operator<=(NativeI128 a, NativeI128 b) noexcept { return !(b < a); }
    friend bool operator>(NativeI128 a, NativeI128 b) noexcept { return b < a; }
    friend bool operator>=(NativeI128 a, NativeI128 b) noexcept { return !(a < b); }

    bool isNegative() const noexcept { return hi < 0; }

    UInt128 magnitude() const noexcept
    {
        if (hi >= 0) return {static_cast<std::uint64_t>(hi), lo};
        const std::uint64_t nlo = std::uint64_t{0} - lo;
        const std::uint64_t nhi = ~static_cast<std::uint64_t>(hi) + static_cast<std::uint64_t>(lo == 0);
        return {nhi, nlo};
    }

    static NativeI128 fromMagnitude(UInt128 mag, bool negative) noexcept
    {
        if (!negative) return {mag.low, static_cast<std::int64_t>(mag.high)};
        const std::uint64_t nlo = std::uint64_t{0} - mag.low;
        const std::uint64_t nhi = ~mag.high + static_cast<std::uint64_t>(mag.low == 0);
        return {nlo, static_cast<std::int64_t>(nhi)};
    }

    static NativeI128 fromSigned(std::int64_t v) noexcept
    {
        return {static_cast<std::uint64_t>(v), v < 0 ? std::int64_t{-1} : std::int64_t{0}};
    }

    static NativeI128 fromUnsigned(std::uint64_t v) noexcept
    {
        return {v, 0};
    }
};

struct WideInteger
{
    UInt128 magnitude{};
    bool negative = false;
    bool isUnsigned = false;
    // Zero means an untyped literal; otherwise this records its language width.
    std::uint8_t bitWidth = 0;

    std::string toString() const { return (negative && !(magnitude == UInt128{}) ? "-" : "") + magnitude.toString(); }
    std::string toBase(unsigned base, bool uppercase = false) const { return (negative && !(magnitude == UInt128{}) ? "-" : "") + magnitude.toBase(base, uppercase); }
};

namespace detail {
inline unsigned integerTypeWidth(std::string_view type, bool isUnsigned)
{
    const std::string_view suffix = type.substr(isUnsigned ? 4 : 3);
    if (suffix == "8") return 8;
    if (suffix == "16") return 16;
    if (suffix == "32") return 32;
    if (suffix == "64") return 64;
    if (suffix == "128") return 128;
    return static_cast<unsigned>(std::stoi(std::string(suffix)));
}
}

inline bool integerFitsType(const WideInteger& value, const std::string& type)
{
    if (type == "int") return integerFitsType(value, "int32");
    if (type == "bool") return false;
    const bool isUnsigned = type.starts_with("uint");
    const unsigned bits = detail::integerTypeWidth(type, isUnsigned);
    if (value.negative && isUnsigned) return false;
    UInt128 limit{};
    if (bits == 128) {
        limit.high = isUnsigned ? UINT64_MAX : (UINT64_C(1) << 63) - 1;
        limit.low = isUnsigned ? UINT64_MAX : UINT64_MAX;
    } else if (isUnsigned) {
        limit.low = bits == 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1;
    } else {
        limit.low = (UINT64_C(1) << (bits - 1)) - 1;
    }
    if (!isUnsigned && value.negative) {
        if (bits == 128) limit = {UINT64_C(1) << 63, 0};
        else limit.low += 1;
    }
    return !(limit < value.magnitude);
}

}
