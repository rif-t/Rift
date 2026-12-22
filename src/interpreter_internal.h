#pragma once

#include "ast.h"
#include "fmt.h"

#include <optional>
#include <string>
#include <string_view>

namespace rift::runtime {
WideInteger applyArithmetic(Operator operation, WideInteger left, WideInteger right);
RuntimeValue applyNumericArithmetic(Operator operation, const RuntimeValue& left, const RuntimeValue& right);
WideInteger negate(WideInteger value);
bool compareValues(const RuntimeValue& left, const RuntimeValue& right, Operator operation);
bool requireBoolean(const RuntimeValue& value, const std::string& context);
RuntimeValue validateValue(RuntimeValue value, std::string_view type, const std::string& name);
RuntimeValue cloneValue(const RuntimeValue& value);
void ensureUniqueArray(std::shared_ptr<RuntimeArray>& array);
std::string stringify(const RuntimeValue& value);
fmt::Argument formatArgument(const RuntimeValue& value);
}
