#pragma once

#include "ast.h"
#include "semantic_analysis.h"

#include <string>
#include <string_view>
#include <variant>
#include <optional>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

namespace rift {

class Interpreter
{
public:
    void run(const Program& program);
    void run(const PreparedProgram& program);

private:
    void runValidated(const Program& program, const AnalysisResult& analysis);
    void executeStatements(const std::vector<Statement>& statements, bool clearSlots = true);
    RuntimeValue callFunction(const std::string& name, const std::vector<RuntimeValue>& arguments, const Function* selected = nullptr);

    RuntimeValue evaluate(const Expression& expression);
    RuntimeValue evaluateImpl(const Expression& expression);

    struct Variable { RuntimeValue value; std::string_view type; bool isConst = false; };
    struct LoopState {
        std::string name;
        std::uint64_t iterations = 0;
        std::optional<std::uint64_t> limit;
        std::uint64_t skipsRemaining = 0;
        bool supportsRestartSkip = true;
    };
    struct ExecutionFlow {
        enum class Type { Normal, Return, Break, Continue, Restart } type = Type::Normal;
        std::string target;
        std::optional<RuntimeValue> returnValue;
    };
    struct CallFrame {
        std::vector<Variable> locals;
        std::unique_ptr<std::unordered_set<std::string>> ownedTypes;
    };
    struct CallFrameGuard {
        Interpreter& interpreter;
        ~CallFrameGuard()
        {
            auto& frame = *interpreter.callFrames_[interpreter.callDepth_ - 1];
            frame.locals.clear();
            if (frame.ownedTypes) frame.ownedTypes->clear();
            --interpreter.callDepth_;
        }
    };
    std::vector<RuntimeValue>& acquireArgumentBuffer()
    {
        if (argumentDepth_ == argumentBuffers_.size())
            argumentBuffers_.push_back(std::make_unique<std::vector<RuntimeValue>>());
        return *argumentBuffers_[argumentDepth_++];
    }
    struct ArgumentBufferGuard {
        Interpreter& interpreter;
        std::vector<RuntimeValue>& values;
        explicit ArgumentBufferGuard(Interpreter& owner)
            : interpreter(owner), values(owner.acquireArgumentBuffer()) {}
        ~ArgumentBufferGuard()
        {
            values.clear();
            --interpreter.argumentDepth_;
        }
    };
    std::vector<std::unique_ptr<CallFrame>> callFrames_;
    std::size_t callDepth_ = 0;
    std::vector<std::unique_ptr<std::vector<RuntimeValue>>> argumentBuffers_;
    std::size_t argumentDepth_ = 0;
    std::vector<LoopState> loopStates_;
    const AnalysisResult* analysis_ = nullptr;
    ExecutionFlow flow_;
    std::vector<Variable>& locals() { return callFrames_[callDepth_ - 1]->locals; }
};

}
