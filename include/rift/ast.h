#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include "integer.h"
#include "decimal.h"
#include "utf.h"
#include <string>
#include <variant>
#include <utility>
#include <vector>

namespace rift {

struct RuntimeArray;
using RuntimeValue = std::variant<WideInteger, float, double, Decimal, bool, std::string, std::u16string, char16_t, std::shared_ptr<RuntimeArray>, std::monostate>;
struct RuntimeArray { std::vector<RuntimeValue> elements; std::string elementType; };

enum class FastCall : std::uint8_t
{
    None,
    Append,
    LoopSkip,
    LoopBreakIf,
    LoopIteration,
    LoopLimit,
    LoopBreak,
    LoopContinue,
    LoopRestart,
    SizeOf,
    Sizeof,
    MaxValue,
    MinValue,
    ToString,
    TypeOf,
    Typeof,
    IsInteger,
    IsNumeric,
    IsBool,
    ToInt,
    ToUint,
    ToFloat,
    ToDouble,
    ToDecimal,
    ToInt8,
    ToInt16,
    ToInt32,
    ToInt64,
    ToInt128,
    ToUInt8,
    ToUInt16,
    ToUInt32,
    ToUInt64,
    ToUInt128
};

struct SourcePosition { std::size_t line = 1; std::size_t column = 1; };
struct SourceSpan { SourcePosition start; SourcePosition end; };

struct Function;

struct Expression
{
    enum class Type
    {
        Number,
        String,
        Character,
        Boolean,
        TypeName,
        Identifier,
        Unary,
        Binary,
        Conditional,
        Call,
        Array,
        Index,
        Member
    };

    Type type;
    Operator fastOperation = Operator::None;
    alignas(std::atomic_ref<FastCall>::required_alignment) mutable FastCall fastCall = FastCall::None;
    alignas(std::atomic_ref<const Function*>::required_alignment) mutable const Function* fastFunction = nullptr;
    alignas(std::atomic_ref<std::size_t>::required_alignment) mutable std::size_t fastLocalSlot = static_cast<std::size_t>(-1);
    SourceSpan source;

    RuntimeValue value = WideInteger{};
    std::string name;

    std::string operation;

    std::unique_ptr<Expression> left;
    std::unique_ptr<Expression> right;
    std::unique_ptr<Expression> third;
    std::vector<std::unique_ptr<Expression>> arguments;
    std::vector<std::unique_ptr<Expression>> indices;
};

struct VariableDeclaration
{
    std::vector<std::string> names;
    std::string type;
    bool isConst = false;
    std::vector<std::unique_ptr<Expression>> values;
};

struct Statement;

struct IfBranch
{
    std::unique_ptr<Expression> condition;
    std::vector<Statement> statements;
};

struct Statement
{
    enum class Type
    {
        VariableDeclaration,
        Assignment,
        Print,
        If,
        For,
        While,
        Break,
        Return,
        ExpressionStatement
    };

    Type type;
    Operator fastOperation = Operator::None;

    std::unique_ptr<VariableDeclaration> variable;
    std::string name;
    std::string operation = "=";
    std::unique_ptr<Expression> expression;
    std::vector<std::unique_ptr<Expression>> indices;
    std::vector<std::unique_ptr<Expression>> arguments;
    bool newline = true;
    std::vector<IfBranch> branches;
    std::vector<Statement> elseStatements;
    std::string loopName;
    std::vector<Statement> initializer;
    std::vector<Statement> post;
    std::vector<Statement> loopStatements;
    std::vector<Statement> loopElseStatements;
};

struct Function
{
    std::string name;
    std::vector<std::pair<std::string, std::string>> parameters;
    std::string returnType;
    std::vector<Statement> statements;
};

struct ImportDeclaration
{
    std::string path;
    std::string alias;
};

struct Program
{
    std::vector<Function> functions;
    std::vector<std::string> usingNamespaces;
    std::vector<std::string> topLevelNamespaces;
    std::vector<ImportDeclaration> imports;
};

}
