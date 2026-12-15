#pragma once

#include "ast.h"

#include <string_view>

namespace rift {

inline Operator operatorFromText(std::string_view text)
{
    if (text == "=") return Operator::Assign;
    if (text == "+") return Operator::Add;
    if (text == "-") return Operator::Subtract;
    if (text == "*") return Operator::Multiply;
    if (text == "/") return Operator::Divide;
    if (text == "%") return Operator::Remainder;
    if (text == "^") return Operator::Power;
    if (text == "==") return Operator::Equal;
    if (text == "!=") return Operator::NotEqual;
    if (text == "<") return Operator::Less;
    if (text == "<=") return Operator::LessEqual;
    if (text == ">") return Operator::Greater;
    if (text == ">=") return Operator::GreaterEqual;
    if (text == "&&") return Operator::LogicalAnd;
    if (text == "||") return Operator::LogicalOr;
    if (text == "!") return Operator::LogicalNot;
    return Operator::None;
}

inline const char* operatorText(Operator operation)
{
    switch (operation) {
    case Operator::Assign: return "=";
    case Operator::Add: return "+";
    case Operator::Subtract: return "-";
    case Operator::Multiply: return "*";
    case Operator::Divide: return "/";
    case Operator::Remainder: return "%";
    case Operator::Power: return "^";
    case Operator::Equal: return "==";
    case Operator::NotEqual: return "!=";
    case Operator::Less: return "<";
    case Operator::LessEqual: return "<=";
    case Operator::Greater: return ">";
    case Operator::GreaterEqual: return ">=";
    case Operator::LogicalAnd: return "&&";
    case Operator::LogicalOr: return "||";
    case Operator::LogicalNot: return "!";
    case Operator::None: return "";
    }
    return "";
}

inline Operator operationOf(const Expression& expression)
{
    return expression.fastOperation == Operator::None
        ? operatorFromText(expression.operation) : expression.fastOperation;
}

inline Operator operationOf(const Statement& statement)
{
    return statement.fastOperation == Operator::None
        ? operatorFromText(statement.operation) : statement.fastOperation;
}

}
