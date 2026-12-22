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

// Fast native checked arithmetic for common scalar types.
inline std::int32_t addI32(std::int32_t a, std::int32_t b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) + static_cast<std::int64_t>(b);
    if (r < std::numeric_limits<std::int32_t>::min() || r > std::numeric_limits<std::int32_t>::max())
        throw std::runtime_error("Integer overflow for int32");
    return static_cast<std::int32_t>(r);
}

inline std::int32_t subI32(std::int32_t a, std::int32_t b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b);
    if (r < std::numeric_limits<std::int32_t>::min() || r > std::numeric_limits<std::int32_t>::max())
        throw std::runtime_error("Integer overflow for int32");
    return static_cast<std::int32_t>(r);
}

inline std::int32_t mulI32(std::int32_t a, std::int32_t b)
{
    const std::int64_t r = static_cast<std::int64_t>(a) * static_cast<std::int64_t>(b);
    if (r < std::numeric_limits<std::int32_t>::min() || r > std::numeric_limits<std::int32_t>::max())
        throw std::runtime_error("Integer overflow for int32");
    return static_cast<std::int32_t>(r);
}

inline std::int32_t divI32(std::int32_t a, std::int32_t b)
{
    if (b == 0) throw std::runtime_error("Division by zero");
    if (a == std::numeric_limits<std::int32_t>::min() && b == -1)
        throw std::runtime_error("Integer overflow for int32");
    return a / b;
}

inline std::int32_t modI32(std::int32_t a, std::int32_t b)
{
    if (b == 0) throw std::runtime_error("Remainder by zero");
    if (a == std::numeric_limits<std::int32_t>::min() && b == -1) return 0;
    return a % b;
}

inline std::int32_t negI32(std::int32_t a)
{
    if (a == std::numeric_limits<std::int32_t>::min())
        throw std::runtime_error("Integer overflow for int32");
    return -a;
}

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
RuntimeValue boxI32(std::int32_t value);
RuntimeValue boxI64(std::int64_t value);
RuntimeValue boxU32(std::uint32_t value);
RuntimeValue boxU64(std::uint64_t value);
RuntimeValue boxSigned(std::int64_t value, unsigned bits);
RuntimeValue boxUnsigned(std::uint64_t value, unsigned bits);
inline RuntimeValue boxVal(const RuntimeValue& value) { return value; }
inline RuntimeValue boxVal(RuntimeValue&& value) { return std::move(value); }
inline RuntimeValue boxVal(bool value) { return value; }
inline RuntimeValue boxVal(char16_t value) { return value; }
inline RuntimeValue boxVal(float value) { return value; }
inline RuntimeValue boxVal(double value) { return value; }
inline RuntimeValue boxVal(const std::u16string& value) { return value; }
inline RuntimeValue boxVal(std::u16string&& value) { return std::move(value); }
inline RuntimeValue boxVal(const std::string& value) { return value; }
inline RuntimeValue boxVal(std::string&& value) { return std::move(value); }
inline RuntimeValue boxVal(std::int32_t value) { return boxI32(value); }
inline RuntimeValue boxVal(std::int64_t value) { return boxI64(value); }
inline RuntimeValue boxVal(std::uint32_t value) { return boxU32(value); }
inline RuntimeValue boxVal(std::uint64_t value) { return boxU64(value); }

std::int32_t unboxI32(const RuntimeValue& value, const char* name);
std::int64_t unboxI64(const RuntimeValue& value, const char* name);
std::uint32_t unboxU32(const RuntimeValue& value, const char* name);
std::uint64_t unboxU64(const RuntimeValue& value, const char* name);
float unboxF32(const RuntimeValue& value, const char* name);
double unboxF64(const RuntimeValue& value, const char* name);
bool unboxBool(const RuntimeValue& value, const char* context);
char16_t unboxChar(const RuntimeValue& value, const char* name);
std::u16string unboxString(const RuntimeValue& value, const char* name);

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

    T get(std::uint64_t index) const
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        return block->elements[static_cast<std::size_t>(index)];
    }

    T getSigned(std::int64_t index) const
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        return get(static_cast<std::uint64_t>(index));
    }

    void set(std::uint64_t index, T value)
    {
        if (!block) throw std::runtime_error("Cannot index a non-array value");
        detach();
        if (index >= block->elements.size()) throw std::runtime_error("Array index out of range");
        block->elements[static_cast<std::size_t>(index)] = value;
    }

    void setSigned(std::int64_t index, T value)
    {
        if (index < 0) throw std::runtime_error("Array index must be a non-negative integer no larger than uint64");
        set(static_cast<std::uint64_t>(index), value);
    }

    void append(T value, bool isConst, const char* varName)
    {
        if (isConst) throw std::runtime_error(std::string("Cannot mutate const array: ") + varName);
        detach();
        block->elements.push_back(value);
    }
};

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
void printI32(bool newline, std::int32_t value);
void printI64(bool newline, std::int64_t value);
void printF32(bool newline, float value);
void printF64(bool newline, double value);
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
    void push(std::int32_t value);
    void push(std::int64_t value);
    void push(float value);
    void push(double value);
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
