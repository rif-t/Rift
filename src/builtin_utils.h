#pragma once

#include "ast.h"

#include <atomic>
#include <string_view>

namespace rift {

inline FastCall fastCallFromTypeBuiltin(std::string_view name)
{
    if (name == "size_of") return FastCall::SizeOf;
    if (name == "sizeof") return FastCall::Sizeof;
    if (name == "max_value") return FastCall::MaxValue;
    if (name == "min_value") return FastCall::MinValue;
    if (name == "to_string") return FastCall::ToString;
    if (name == "type_of") return FastCall::TypeOf;
    if (name == "typeof") return FastCall::Typeof;
    if (name == "is_integer") return FastCall::IsInteger;
    if (name == "is_numeric") return FastCall::IsNumeric;
    if (name == "is_bool") return FastCall::IsBool;
    if (name == "to_int") return FastCall::ToInt;
    if (name == "to_uint") return FastCall::ToUint;
    if (name == "to_float") return FastCall::ToFloat;
    if (name == "to_double") return FastCall::ToDouble;
    if (name == "to_decimal") return FastCall::ToDecimal;
    if (name == "to_int8") return FastCall::ToInt8;
    if (name == "to_int16") return FastCall::ToInt16;
    if (name == "to_int32") return FastCall::ToInt32;
    if (name == "to_int64") return FastCall::ToInt64;
    if (name == "to_int128") return FastCall::ToInt128;
    if (name == "to_uint8") return FastCall::ToUInt8;
    if (name == "to_uint16") return FastCall::ToUInt16;
    if (name == "to_uint32") return FastCall::ToUInt32;
    if (name == "to_uint64") return FastCall::ToUInt64;
    if (name == "to_uint128") return FastCall::ToUInt128;
    return FastCall::None;
}

inline std::string_view typeBuiltinName(FastCall call)
{
    switch (call) {
    case FastCall::SizeOf: return "size_of";
    case FastCall::Sizeof: return "sizeof";
    case FastCall::MaxValue: return "max_value";
    case FastCall::MinValue: return "min_value";
    case FastCall::ToString: return "to_string";
    case FastCall::TypeOf: return "type_of";
    case FastCall::Typeof: return "typeof";
    case FastCall::IsInteger: return "is_integer";
    case FastCall::IsNumeric: return "is_numeric";
    case FastCall::IsBool: return "is_bool";
    case FastCall::ToInt: return "to_int";
    case FastCall::ToUint: return "to_uint";
    case FastCall::ToFloat: return "to_float";
    case FastCall::ToDouble: return "to_double";
    case FastCall::ToDecimal: return "to_decimal";
    case FastCall::ToInt8: return "to_int8";
    case FastCall::ToInt16: return "to_int16";
    case FastCall::ToInt32: return "to_int32";
    case FastCall::ToInt64: return "to_int64";
    case FastCall::ToInt128: return "to_int128";
    case FastCall::ToUInt8: return "to_uint8";
    case FastCall::ToUInt16: return "to_uint16";
    case FastCall::ToUInt32: return "to_uint32";
    case FastCall::ToUInt64: return "to_uint64";
    case FastCall::ToUInt128: return "to_uint128";
    default: return {};
    }
}

inline bool isTypeBuiltin(FastCall call)
{
    return !typeBuiltinName(call).empty();
}

inline bool isTypeOfBuiltin(FastCall call)
{
    return call == FastCall::TypeOf || call == FastCall::Typeof;
}

inline bool isLoopMember(FastCall call)
{
    return call == FastCall::LoopIteration || call == FastCall::LoopLimit || call == FastCall::LoopBreak ||
        call == FastCall::LoopContinue || call == FastCall::LoopRestart;
}

inline std::string_view loopMemberName(FastCall call)
{
    switch (call) {
    case FastCall::LoopIteration: return "iteration";
    case FastCall::LoopLimit: return "limit";
    case FastCall::LoopBreak: return "break";
    case FastCall::LoopContinue: return "continue";
    case FastCall::LoopRestart: return "restart";
    default: return {};
    }
}

inline FastCall fastCallOf(const Expression& expression)
{
    return std::atomic_ref<FastCall>(expression.fastCall).load(std::memory_order_relaxed);
}

inline void setFastCall(const Expression& expression, FastCall call)
{
    std::atomic_ref<FastCall>(expression.fastCall).store(call, std::memory_order_relaxed);
}

inline const Function* fastFunctionOf(const Expression& expression)
{
    return std::atomic_ref<const Function*>(expression.fastFunction).load(std::memory_order_relaxed);
}

inline void setFastFunction(const Expression& expression, const Function* function)
{
    std::atomic_ref<const Function*>(expression.fastFunction).store(function, std::memory_order_relaxed);
}

inline std::size_t fastLocalSlotOf(const Expression& expression)
{
    return std::atomic_ref<std::size_t>(expression.fastLocalSlot).load(std::memory_order_relaxed);
}

inline void setFastLocalSlot(const Expression& expression, std::size_t slot)
{
    std::atomic_ref<std::size_t>(expression.fastLocalSlot).store(slot, std::memory_order_relaxed);
}

}
