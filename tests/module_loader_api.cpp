#include "rift/interpreter.h"
#include "rift/lexer.h"
#include "rift/module_loader.h"
#include "rift/parser.h"
#include "rift/semantic_analysis.h"
#include "../src/interpreter_internal.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char* argv[])
{
    assert(argc == 2);
    rift::Program program = rift::loadProgram(argv[1]);
    assert(std::any_of(program.functions.begin(), program.functions.end(), [](const rift::Function& function) {
        return function.name == "math.answer";
    }));
    assert(std::any_of(program.functions.begin(), program.functions.end(), [](const rift::Function& function) {
        return function.name == "main";
    }));
    auto prepared = rift::prepareProgram(std::move(program));
    auto relocated = std::move(prepared);
    rift::Interpreter interpreter;
    interpreter.run(relocated);
    interpreter.run(relocated);

    const std::string source = R"(using std
func edit(values: int[]) { values[0] = 9 }
func factorial(n: int) -> int {
    if n == 0 { return 1 }
    return n * factorial(n - 1)
}
func main() {
    values := [1, 2]
    edit(values)
    total := 0
    for i := 0; i < 3; i++ { total += i }
    println("{} {} {}", factorial(5), total, values)
}
)";
    rift::Lexer lexer(source);
    auto tokens = lexer.tokenize();
    rift::Parser parser(tokens);
    auto preparedProgram = rift::prepareProgram(parser.parse());
    auto movedPreparedProgram = std::move(preparedProgram);
    std::ostringstream output;
    auto* previousOutput = std::cout.rdbuf(output.rdbuf());
    try {
        rift::Interpreter preparedInterpreter;
        preparedInterpreter.run(movedPreparedProgram);
        preparedInterpreter.run(movedPreparedProgram);
    } catch (...) {
        std::cout.rdbuf(previousOutput);
        throw;
    }
    std::cout.rdbuf(previousOutput);
    if (output.str() != "120 3 [1, 2]\n120 3 [1, 2]\n") return 2;

    const std::string operatorSource = R"(func main() {
value: int = 1 + 2
value += 3
if value < 8 && !false { value = value ^ 2 }
})";
    rift::Lexer operatorLexer(operatorSource);
    const auto operatorTokens = operatorLexer.tokenize();
    rift::Parser operatorParser(operatorTokens);
    const auto operatorProgram = operatorParser.parse();
    const auto& operatorStatements = operatorProgram.functions.front().statements;
    if (operatorStatements[0].variable->values[0]->fastOperation != rift::Operator::Add ||
        operatorStatements[0].variable->values[0]->operation != "+" ||
        operatorStatements[1].fastOperation != rift::Operator::Add ||
        operatorStatements[2].branches[0].condition->fastOperation != rift::Operator::LogicalAnd ||
        operatorStatements[2].branches[0].condition->left->fastOperation != rift::Operator::Less ||
        operatorStatements[2].branches[0].condition->right->fastOperation != rift::Operator::LogicalNot ||
        operatorStatements[2].branches[0].statements[0].expression->fastOperation != rift::Operator::Power)
        return 3;
    const auto legacyDecimal = rift::decimalArithmetic("+", rift::Decimal::parse("1.2"), rift::Decimal::parse("0.3"));
    if (legacyDecimal.toString() != "1.5") return 4;

    std::vector<rift::WideInteger> conversionValues = {
        {{0, 0}, false, false, 128},
        {{0, 1}, false, false, 128},
        {{0, 1}, true, false, 128},
        {{0, UINT64_C(9007199254740993)}, false, false, 128},
        {{0, UINT64_C(9007199254740995)}, false, false, 128},
        {{0, UINT64_C(18446744073709551615)}, false, true, 128},
        {{0, 0}, false, true, 128},
        {{1, 0}, false, true, 128},
        {{(UINT64_C(1) << 63) - 1, UINT64_MAX}, false, false, 128},
        {{UINT64_C(1) << 63, 0}, true, false, 128},
        {{UINT64_MAX, UINT64_MAX}, false, true, 128},
        {{UINT64_C(1) << 63, 0}, true, false, 128},
        {{0, (UINT64_C(1) << 24) + 1}, false, false, 32},
        {{0, (UINT64_C(1) << 24) + 3}, false, false, 32}
    };
    std::mt19937_64 random(UINT64_C(0x726966742d6e756d));
    for (int i = 0; i < 256; ++i)
        conversionValues.push_back({{random(), random()}, (i & 1) != 0, (i % 3) == 0, 128});

    const auto checkDivision = [](rift::UInt128 dividend, rift::UInt128 divisor) {
        rift::UInt128 remainder{};
        const rift::UInt128 quotient = rift::UInt128::divide(dividend, divisor, remainder);
        bool overflow = false;
        const rift::UInt128 product = rift::UInt128::multiply(quotient, divisor, overflow);
        if (overflow || !(remainder < divisor)) return false;
        const rift::UInt128 reconstructed = rift::UInt128::add(product, remainder, overflow);
        return !overflow && reconstructed == dividend;
    };
    const std::vector<std::uint64_t> divisors = {
        1, 2, 3, UINT64_C(10), UINT64_C(123456789), UINT64_C(0x8000000000000000), UINT64_MAX
    };
    for (const auto divisor : divisors) {
        if (!checkDivision({UINT64_MAX, UINT64_MAX}, {0, divisor}) ||
            !checkDivision({UINT64_C(0x8123456789abcdef), UINT64_C(0xfedcba9876543210)}, {0, divisor}) ||
            !checkDivision({0, UINT64_MAX}, {0, divisor})) return 9;
    }
    for (int i = 0; i < 1024; ++i) {
        const rift::UInt128 dividend{random(), random()};
        const std::uint64_t divisorLow = random() | 1;
        if (!checkDivision(dividend, {0, divisorLow})) return 10;
        const rift::UInt128 wideDivisor{random(), random() | 1};
        if (!checkDivision(dividend, wideDivisor)) return 11;
    }

    const auto checkNarrowMultiply = [](std::uint64_t left, std::uint64_t right) {
        bool overflow = false;
        const rift::UInt128 product = rift::UInt128::multiply({0, left}, {0, right}, overflow);
        const bool highLimbExpected = right != 0 && left > UINT64_MAX / right;
        if (overflow || (product.high != 0) != highLimbExpected || product.low != left * right) return false;
        if (left == 0) return right == 0 || product == rift::UInt128{};
        rift::UInt128 remainder{};
        const rift::UInt128 quotient = rift::UInt128::divide(product, {0, left}, remainder);
        return quotient == rift::UInt128{0, right} && remainder == rift::UInt128{};
    };
    const std::vector<std::pair<std::uint64_t, std::uint64_t>> multiplyEdges = {
        {0, UINT64_MAX}, {1, UINT64_MAX}, {2, UINT64_MAX},
        {UINT64_MAX, UINT64_MAX}, {UINT64_C(0xffffffff), UINT64_C(0xffffffff)},
        {UINT64_C(0x8000000000000000), 1}, {UINT64_C(0x8000000000000000), 2}
    };
    for (const auto& [left, right] : multiplyEdges)
        if (!checkNarrowMultiply(left, right)) return 13;
    for (int i = 0; i < 1024; ++i)
        if (!checkNarrowMultiply(random(), random())) return 14;

    for (const auto& integer : conversionValues) {
        const auto text = integer.toString();
        const double expectedDouble = std::stod(text);
        const float expectedFloat = static_cast<float>(std::stold(text));
        const auto convertedDouble = rift::runtime::validateValue(integer, "double", "conversion");
        if (std::bit_cast<std::uint64_t>(std::get<double>(convertedDouble)) != std::bit_cast<std::uint64_t>(expectedDouble))
            return 5;
        if (std::isfinite(expectedFloat)) {
            const auto convertedFloat = rift::runtime::validateValue(integer, "float", "conversion");
            if (std::bit_cast<std::uint32_t>(std::get<float>(convertedFloat)) != std::bit_cast<std::uint32_t>(expectedFloat)) return 5;
        } else {
            std::string error;
            try { (void)rift::runtime::validateValue(integer, "float", "conversion"); }
            catch (const std::runtime_error& exception) { error = exception.what(); }
            if (error != "Value for 'conversion' is outside the range of float") return 5;
        }
        const auto arithmeticDouble = rift::runtime::applyNumericArithmetic(
            rift::Operator::Add, rift::RuntimeValue{integer}, rift::RuntimeValue{0.0});
        if (std::bit_cast<std::uint64_t>(std::get<double>(arithmeticDouble)) != std::bit_cast<std::uint64_t>(expectedDouble))
            return 6;
        if (std::isfinite(expectedFloat)) {
            const auto arithmeticFloat = rift::runtime::applyNumericArithmetic(
                rift::Operator::Add, rift::RuntimeValue{integer}, rift::RuntimeValue{0.0f});
            if (std::bit_cast<std::uint32_t>(std::get<float>(arithmeticFloat)) != std::bit_cast<std::uint32_t>(expectedFloat)) return 6;
        } else {
            std::string error;
            try {
                (void)rift::runtime::applyNumericArithmetic(
                    rift::Operator::Add, rift::RuntimeValue{integer}, rift::RuntimeValue{0.0f});
            } catch (const std::runtime_error& exception) { error = exception.what(); }
            if (error != "Floating-point overflow") return 6;
        }

        std::string expectedDecimal, actualDecimal;
        try { expectedDecimal = rift::Decimal::parse(text).toString(); }
        catch (const std::runtime_error& error) { expectedDecimal = error.what(); }
        try { actualDecimal = std::get<rift::Decimal>(rift::runtime::validateValue(integer, "decimal", "conversion")).toString(); }
        catch (const std::runtime_error& error) { actualDecimal = error.what(); }
        if (actualDecimal != expectedDecimal) return 7;
        std::string arithmeticDecimal;
        try {
            arithmeticDecimal = std::get<rift::Decimal>(rift::runtime::applyNumericArithmetic(
                rift::Operator::Add, rift::RuntimeValue{integer}, rift::RuntimeValue{rift::Decimal{}})).toString();
        } catch (const std::runtime_error& error) { arithmeticDecimal = error.what(); }
        if (arithmeticDecimal != expectedDecimal) return 8;
    }
}
