#include "rift/interpreter.h"
#include "rift/module_loader.h"
#include "rift/semantic_analysis.h"

#include <algorithm>
#include <cassert>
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
}
