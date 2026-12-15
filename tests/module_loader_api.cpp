#include "rift/interpreter.h"
#include "rift/lexer.h"
#include "rift/module_loader.h"
#include "rift/parser.h"
#include "rift/semantic_analysis.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>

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
}
