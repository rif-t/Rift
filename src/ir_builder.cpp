#include "ir.h"
#include "ast.h"
#include "builtin_utils.h"
#include "operator_utils.h"
#include "semantic_analysis.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace rift::ir {
namespace {

IrBinaryOp toIrBinaryOp(Operator op)
{
    switch (op) {
    case Operator::Add: return IrBinaryOp::Add;
    case Operator::Subtract: return IrBinaryOp::Subtract;
    case Operator::Multiply: return IrBinaryOp::Multiply;
    case Operator::Divide: return IrBinaryOp::Divide;
    case Operator::Remainder: return IrBinaryOp::Remainder;
    case Operator::Power: return IrBinaryOp::Power;
    case Operator::Equal: return IrBinaryOp::Equal;
    case Operator::NotEqual: return IrBinaryOp::NotEqual;
    case Operator::Less: return IrBinaryOp::Less;
    case Operator::LessEqual: return IrBinaryOp::LessEqual;
    case Operator::Greater: return IrBinaryOp::Greater;
    case Operator::GreaterEqual: return IrBinaryOp::GreaterEqual;
    case Operator::LogicalAnd: return IrBinaryOp::LogicalAnd;
    case Operator::LogicalOr: return IrBinaryOp::LogicalOr;
    default: return IrBinaryOp::Add;
    }
}

IrBuiltin toIrBuiltin(FastCall call)
{
    switch (call) {
    case FastCall::SizeOf: return IrBuiltin::SizeOf;
    case FastCall::Sizeof: return IrBuiltin::Sizeof;
    case FastCall::MaxValue: return IrBuiltin::MaxValue;
    case FastCall::MinValue: return IrBuiltin::MinValue;
    case FastCall::ToString: return IrBuiltin::ToString;
    case FastCall::TypeOf: return IrBuiltin::TypeOf;
    case FastCall::Typeof: return IrBuiltin::Typeof;
    case FastCall::IsInteger: return IrBuiltin::IsInteger;
    case FastCall::IsNumeric: return IrBuiltin::IsNumeric;
    case FastCall::IsBool: return IrBuiltin::IsBool;
    case FastCall::ToInt: return IrBuiltin::ToInt;
    case FastCall::ToUint: return IrBuiltin::ToUint;
    case FastCall::ToFloat: return IrBuiltin::ToFloat;
    case FastCall::ToDouble: return IrBuiltin::ToDouble;
    case FastCall::ToDecimal: return IrBuiltin::ToDecimal;
    case FastCall::ToInt8: return IrBuiltin::ToInt8;
    case FastCall::ToInt16: return IrBuiltin::ToInt16;
    case FastCall::ToInt32: return IrBuiltin::ToInt32;
    case FastCall::ToInt64: return IrBuiltin::ToInt64;
    case FastCall::ToInt128: return IrBuiltin::ToInt128;
    case FastCall::ToUInt8: return IrBuiltin::ToUInt8;
    case FastCall::ToUInt16: return IrBuiltin::ToUInt16;
    case FastCall::ToUInt32: return IrBuiltin::ToUInt32;
    case FastCall::ToUInt64: return IrBuiltin::ToUInt64;
    case FastCall::ToUInt128: return IrBuiltin::ToUInt128;
    default: return IrBuiltin::None;
    }
}

std::optional<IrType> conversionTargetType(FastCall call)
{
    switch (call) {
    case FastCall::ToInt: return IrType{TypeKind::I32, 0, true};
    case FastCall::ToUint: return IrType{TypeKind::U32, 0, false};
    case FastCall::ToFloat: return IrType{TypeKind::F32, 0, false};
    case FastCall::ToDouble: return IrType{TypeKind::F64, 0, false};
    case FastCall::ToDecimal: return IrType{TypeKind::Decimal, 0, false};
    case FastCall::ToInt8: return IrType{TypeKind::I8, 0, false};
    case FastCall::ToInt16: return IrType{TypeKind::I16, 0, false};
    case FastCall::ToInt32: return IrType{TypeKind::I32, 0, false};
    case FastCall::ToInt64: return IrType{TypeKind::I64, 0, false};
    case FastCall::ToInt128: return IrType{TypeKind::I128, 0, false};
    case FastCall::ToUInt8: return IrType{TypeKind::U8, 0, false};
    case FastCall::ToUInt16: return IrType{TypeKind::U16, 0, false};
    case FastCall::ToUInt32: return IrType{TypeKind::U32, 0, false};
    case FastCall::ToUInt64: return IrType{TypeKind::U64, 0, false};
    case FastCall::ToUInt128: return IrType{TypeKind::U128, 0, false};
    default: return std::nullopt;
    }
}

bool isComparisonOp(Operator op)
{
    return op == Operator::Equal || op == Operator::NotEqual || op == Operator::Less ||
           op == Operator::LessEqual || op == Operator::Greater || op == Operator::GreaterEqual;
}

IrType makeIntType(unsigned bits, bool isUnsigned, bool isIntAlias = false)
{
    if (isUnsigned) {
        switch (bits) {
        case 8: return {TypeKind::U8, 0, false};
        case 16: return {TypeKind::U16, 0, false};
        case 32: return {TypeKind::U32, 0, false};
        case 64: return {TypeKind::U64, 0, false};
        case 128: return {TypeKind::U128, 0, false};
        default: return {TypeKind::Any, 0, false};
        }
    }
    switch (bits) {
    case 8: return {TypeKind::I8, 0, false};
    case 16: return {TypeKind::I16, 0, false};
    case 32: return {TypeKind::I32, 0, isIntAlias};
    case 64: return {TypeKind::I64, 0, false};
    case 128: return {TypeKind::I128, 0, false};
    default: return {TypeKind::Any, 0, false};
    }
}

IrType promoteNumericIrType(IrType l, IrType r, Operator op = Operator::None)
{
    if (l.isAny() || r.isAny()) return {TypeKind::Any};
    if (l.isDecimal() || r.isDecimal()) return {TypeKind::Decimal};
    if (l.kind == TypeKind::F64 || r.kind == TypeKind::F64) return {TypeKind::F64};
    if (l.kind == TypeKind::F32 || r.kind == TypeKind::F32) return {TypeKind::F32};
    if (l.isInteger() && r.isInteger()) {
        if (op == Operator::Power) return l;
        const bool isUnsigned = l.isUnsignedInt() || r.isUnsignedInt();
        const unsigned bits = std::max(l.intBitWidth(), r.intBitWidth());
        return makeIntType(bits, isUnsigned, !isUnsigned && bits == 32 && l.isIntAlias && r.isIntAlias);
    }
    return {TypeKind::Any};
}

IrSourcePos toIrPos(const SourceSpan& span)
{
    return {span.start.line, span.start.column};
}

struct LoopUsage {
    bool usesIteration = false;
    bool usesLimit = false;
    bool usesSkip = false;
    bool usesRestart = false;
    bool usesBreak = false;
    bool usesContinue = false;
};

bool targetMatchesLoop(std::string_view target, const std::vector<std::pair<std::string, LoopUsage*>>& stack, std::size_t idx)
{
    if (target == "loop") return idx + 1 == stack.size();
    return stack[idx].first == target;
}

LoopUsage* findLoopUsage(std::string_view target, std::vector<std::pair<std::string, LoopUsage*>>& stack)
{
    if (target == "loop") return stack.empty() ? nullptr : stack.back().second;
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (it->first == target) return it->second;
    }
    return nullptr;
}

void scanExprLoopUsage(const Expression* expr, std::vector<std::pair<std::string, LoopUsage*>>& stack)
{
    if (!expr) return;
    const FastCall fc = fastCallOf(*expr);
    if (expr->type == Expression::Type::Identifier) {
        if (const auto dot = expr->name.rfind('.'); dot != std::string::npos) {
            if (isLoopMember(fc)) {
                if (auto* u = findLoopUsage(std::string_view(expr->name.data(), dot), stack)) {
                    if (fc == FastCall::LoopIteration) u->usesIteration = true;
                    else if (fc == FastCall::LoopLimit) u->usesLimit = true;
                    else if (fc == FastCall::LoopBreak) u->usesBreak = true;
                    else if (fc == FastCall::LoopContinue) u->usesContinue = true;
                    else if (fc == FastCall::LoopRestart) u->usesRestart = true;
                }
            }
        }
    } else if (expr->type == Expression::Type::Member && expr->left && expr->left->type == Expression::Type::Identifier) {
        if (isLoopMember(fc)) {
            if (auto* u = findLoopUsage(expr->left->name, stack)) {
                if (fc == FastCall::LoopIteration) u->usesIteration = true;
                else if (fc == FastCall::LoopLimit) u->usesLimit = true;
                else if (fc == FastCall::LoopBreak) u->usesBreak = true;
                else if (fc == FastCall::LoopContinue) u->usesContinue = true;
                else if (fc == FastCall::LoopRestart) u->usesRestart = true;
            }
        }
    } else if (expr->type == Expression::Type::Call && (fc == FastCall::LoopSkip || fc == FastCall::LoopBreakIf)) {
        if (const auto dot = expr->name.rfind('.'); dot != std::string::npos) {
            if (auto* u = findLoopUsage(std::string_view(expr->name.data(), dot), stack)) {
                if (fc == FastCall::LoopSkip) u->usesSkip = true;
                else u->usesBreak = true;
            }
        }
    }
    scanExprLoopUsage(expr->left.get(), stack);
    scanExprLoopUsage(expr->right.get(), stack);
    scanExprLoopUsage(expr->third.get(), stack);
    for (const auto& a : expr->arguments) scanExprLoopUsage(a.get(), stack);
    for (const auto& i : expr->indices) scanExprLoopUsage(i.get(), stack);
}

void scanStmtsLoopUsage(const std::vector<Statement>& stmts,
                        std::vector<std::pair<std::string, LoopUsage*>>& stack,
                        std::unordered_map<const Statement*, LoopUsage>& out)
{
    for (const auto& s : stmts) {
        if (s.type == Statement::Type::VariableDeclaration && s.variable) {
            for (const auto& v : s.variable->values) scanExprLoopUsage(v.get(), stack);
        } else if (s.type == Statement::Type::Assignment) {
            if (s.name.ends_with(".limit")) {
                if (auto* u = findLoopUsage(s.name.substr(0, s.name.size() - 6), stack)) {
                    u->usesLimit = true;
                }
            }
            for (const auto& idx : s.indices) scanExprLoopUsage(idx.get(), stack);
            scanExprLoopUsage(s.expression.get(), stack);
        } else if (s.type == Statement::Type::Print) {
            for (const auto& a : s.arguments) scanExprLoopUsage(a.get(), stack);
        } else if (s.type == Statement::Type::ExpressionStatement || s.type == Statement::Type::Return) {
            scanExprLoopUsage(s.expression.get(), stack);
        } else if (s.type == Statement::Type::Break) {
            const std::string_view tgt = s.name.empty() ? std::string_view("loop") : std::string_view(s.name);
            if (auto* u = findLoopUsage(tgt, stack)) u->usesBreak = true;
        } else if (s.type == Statement::Type::If) {
            for (const auto& br : s.branches) {
                scanExprLoopUsage(br.condition.get(), stack);
                scanStmtsLoopUsage(br.statements, stack, out);
            }
            scanStmtsLoopUsage(s.elseStatements, stack, out);
        } else if (s.type == Statement::Type::For || s.type == Statement::Type::While) {
            if (s.type == Statement::Type::For) scanStmtsLoopUsage(s.initializer, stack, out);
            auto& usage = out[&s];
            stack.emplace_back(s.loopName, &usage);
            scanExprLoopUsage(s.expression.get(), stack);
            scanStmtsLoopUsage(s.loopStatements, stack, out);
            if (s.type == Statement::Type::For) scanStmtsLoopUsage(s.post, stack, out);
            stack.pop_back();
            scanStmtsLoopUsage(s.loopElseStatements, stack, out);
        }
    }
}

struct ScopeBinding {
    std::string name;
    LocalId local = kInvalidLocal;
    IrType type;
    std::string riftType;
    LocalId dynamicTypeLocal = kInvalidLocal;
    bool isConst = false;
    bool trackInit = false;
};

struct ScopeFrame {
    std::vector<ScopeBinding> bindings;
};

struct LoopContext {
    std::string name;
    bool isFor = true;
    BlockId condBB = kInvalidBlock;
    BlockId postBB = kInvalidBlock;
    BlockId restartBB = kInvalidBlock;
    BlockId elseBB = kInvalidBlock;
    BlockId exitBB = kInvalidBlock;
    LocalId iterLocal = kInvalidLocal;
    LocalId hasLimitLocal = kInvalidLocal;
    LocalId limitLocal = kInvalidLocal;
    LocalId skipLocal = kInvalidLocal;
    LocalId runElseLocal = kInvalidLocal;
    bool inPost = false;
    std::size_t scopeDepthOnEntry = 0; // scopes strictly deeper than this must be reset on jump
};

class IrBuilder {
public:
    IrBuilder(const Program& program, const AnalysisResult& analysis)
        : program_(program), analysis_(analysis)
    {
        for (std::size_t i = 0; i < program_.functions.size(); ++i) {
            const auto& fn = program_.functions[i];
            funcIds_[&fn] = static_cast<FuncId>(i);
            funcNames_[fn.name] = static_cast<FuncId>(i);
        }
    }

    IrProgram build()
    {
        IrProgram ir;
        ir.functions.reserve(program_.functions.size());
        for (std::size_t i = 0; i < program_.functions.size(); ++i) {
            ir.functions.push_back(buildFunction(program_.functions[i], static_cast<FuncId>(i)));
        }
        const auto mainIt = funcNames_.find("main");
        if (mainIt != funcNames_.end()) ir.mainFunc = mainIt->second;
        computeCfg(ir);
        return ir;
    }

private:
    const Program& program_;
    const AnalysisResult& analysis_;
    std::unordered_map<const Function*, FuncId> funcIds_;
    std::unordered_map<std::string, FuncId> funcNames_;
    std::unordered_map<const Statement*, LoopUsage> loopUsage_;

    IrFunction* fn_ = nullptr;
    BlockId curBB_ = kInvalidBlock;
    std::vector<ScopeFrame> scopes_;
    std::vector<LoopContext> loops_;
    std::size_t nextTmp_ = 0;
    IrSourcePos lastPos_{0, 0};

    IrBlock& curBlock() { return fn_->blocks[curBB_]; }

    bool blockTerminated() const
    {
        return fn_->blocks[curBB_].term.kind != IrTerminator::Kind::Unreachable;
    }

    void switchToBlock(BlockId bb)
    {
        curBB_ = bb;
        lastPos_ = {0, 0};
    }

    void emitPos(const SourceSpan& span)
    {
        if (span.start.line == 0) return;
        const IrSourcePos pos = toIrPos(span);
        if (pos == lastPos_) return;
        lastPos_ = pos;
        if (blockTerminated()) return;
        IrInst inst;
        inst.op = IrInstOp::SetSourcePos;
        inst.source = pos;
        curBlock().insts.push_back(std::move(inst));
    }

    void emit(IrInst inst)
    {
        if (blockTerminated()) return;
        curBlock().insts.push_back(std::move(inst));
    }

    void terminateJump(BlockId target)
    {
        if (blockTerminated()) return;
        IrTerminator t;
        t.kind = IrTerminator::Kind::Jump;
        t.target = target;
        curBlock().term = std::move(t);
    }

    void terminateBranch(IrOperand cond, BlockId trueBB, BlockId falseBB, const SourceSpan& span, std::string ctx = {})
    {
        if (blockTerminated()) return;
        IrTerminator t;
        t.kind = IrTerminator::Kind::Branch;
        t.value = std::move(cond);
        t.target = trueBB;
        t.falseTarget = falseBB;
        t.source = toIrPos(span);
        t.text = std::move(ctx);
        curBlock().term = std::move(t);
    }

    void terminateReturn(std::optional<IrOperand> value, const SourceSpan& span)
    {
        if (blockTerminated()) return;
        IrTerminator t;
        t.kind = IrTerminator::Kind::Return;
        if (value) t.value = std::move(*value);
        t.source = toIrPos(span);
        curBlock().term = std::move(t);
    }

    void terminateThrow(std::string message, const SourceSpan& span)
    {
        if (blockTerminated()) return;
        IrTerminator t;
        t.kind = IrTerminator::Kind::Throw;
        t.text = std::move(message);
        t.source = toIrPos(span);
        curBlock().term = std::move(t);
    }

    LocalId makeTemp(IrType type)
    {
        return fn_->addLocal("_t" + std::to_string(nextTmp_++), type, false, false, true, false);
    }

    IrType typeOfOperand(const IrOperand& op) const
    {
        if (op.isLocal()) return fn_->locals[op.local].type;
        if (op.isConst()) return op.constant.type;
        return {TypeKind::Void};
    }

    std::string resolvedTypeOf(const Expression& expr) const
    {
        const auto it = analysis_.expressions.find(&expr);
        return it == analysis_.expressions.end() ? std::string{} : it->second.resolvedType;
    }

    const ScopeBinding* lookupVar(const std::string& name) const
    {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            for (auto bi = it->bindings.rbegin(); bi != it->bindings.rend(); ++bi) {
                if (bi->name == name) return &*bi;
            }
        }
        return nullptr;
    }

    LoopContext* findLoop(std::string_view target)
    {
        if (target == "loop") return loops_.empty() ? nullptr : &loops_.back();
        for (auto it = loops_.rbegin(); it != loops_.rend(); ++it) {
            if (it->name == target) return &*it;
        }
        return nullptr;
    }

    void emitResetScope(const ScopeFrame& frame)
    {
        for (auto it = frame.bindings.rbegin(); it != frame.bindings.rend(); ++it) {
            if (it->type.isNonTrivial()) {
                IrInst r;
                r.op = IrInstOp::ResetSlot;
                r.dst = it->local;
                r.resultType = it->type;
                emit(std::move(r));
            }
            if (it->dynamicTypeLocal != kInvalidLocal) {
                IrInst r;
                r.op = IrInstOp::ResetSlot;
                r.dst = it->dynamicTypeLocal;
                r.resultType = {TypeKind::TypeName};
                emit(std::move(r));
            }
        }
    }

    void emitResetScopesDownTo(std::size_t targetDepth)
    {
        for (std::size_t i = scopes_.size(); i > targetDepth; --i) {
            emitResetScope(scopes_[i - 1]);
        }
    }

    void emitAssignLocal(LocalId dst, IrOperand src)
    {
        IrInst inst;
        inst.op = IrInstOp::Assign;
        inst.dst = dst;
        inst.resultType = fn_->locals[dst].type;
        inst.args.push_back(std::move(src));
        inst.isTyped = !inst.resultType.isAny();
        emit(std::move(inst));
    }

    IrOperand emitConvert(IrOperand src, IrType target, const std::string& name, bool mixedSignPromotion = false, const std::string& explicitRiftType = {})
    {
        const IrType srcType = typeOfOperand(src);
        const std::string riftType = explicitRiftType.empty() ? target.riftName() : explicitRiftType;

        if (target.isAny()) {
            if (srcType.isAny()) {
                if (riftType == "any" || riftType.empty()) return src;
                const LocalId tmp = makeTemp(target);
                IrInst inst;
                inst.op = IrInstOp::Validate;
                inst.dst = tmp;
                inst.resultType = target;
                inst.args.push_back(std::move(src));
                inst.text = name;
                inst.auxText = riftType;
                inst.isTyped = false;
                emit(std::move(inst));
                return IrOperand::makeLocal(tmp);
            }
            const LocalId tmp = makeTemp(target);
            IrInst inst;
            inst.op = IrInstOp::Convert;
            inst.dst = tmp;
            inst.resultType = target;
            inst.args.push_back(std::move(src));
            inst.text = name;
            inst.auxText = riftType;
            inst.isTyped = false;
            emit(std::move(inst));
            return IrOperand::makeLocal(tmp);
        }

        if (srcType.sameStorage(target)) {
            return src;
        }

        if (srcType.isVoid()) {
            IrInst err;
            err.op = IrInstOp::RuntimeError;
            err.text = "Expected a value for '" + name + "'";
            emit(std::move(err));
            return IrOperand::makeConst(IrConst::makeMonostate());
        }

        // Convert constant untyped array `[]` directly to target typed array.
        if (srcType.kind == TypeKind::UntypedArray && target.isTypedArray()) {
            return src;
        }

        const LocalId tmp = makeTemp(target);
        IrInst inst;
        inst.op = IrInstOp::Convert;
        inst.dst = tmp;
        inst.resultType = target;
        inst.args.push_back(std::move(src));
        inst.text = name;
        inst.auxText = riftType;
        inst.flag = mixedSignPromotion;
        inst.isTyped = !srcType.isAny() && target.isNativeScalar();
        emit(std::move(inst));
        return IrOperand::makeLocal(tmp);
    }

    IrOperand emitEnsureBool(IrOperand op, const char* context)
    {
        if (typeOfOperand(op).isBool()) return op;
        return emitConvert(std::move(op), {TypeKind::Bool}, context);
    }

    IrFunction buildFunction(const Function& fn, FuncId id)
    {
        IrFunction irFn;
        irFn.id = id;
        irFn.name = fn.name;
        irFn.returnRiftType = fn.returnType;
        irFn.returnType = parseRiftType(fn.returnType);

        fn_ = &irFn;
        scopes_.clear();
        scopes_.emplace_back();
        loops_.clear();
        nextTmp_ = 0;
        lastPos_ = {0, 0};

        loopUsage_.clear();
        std::vector<std::pair<std::string, LoopUsage*>> scanStack;
        scanStmtsLoopUsage(fn.statements, scanStack, loopUsage_);

        const BlockId entry = irFn.addBlock();
        switchToBlock(entry);

        for (const auto& [pname, ptype] : fn.parameters) {
            const IrType pt = parseRiftType(ptype);
            const LocalId lid = irFn.addLocal(pname, pt, true, false, false, false);
            irFn.params.push_back(lid);
            ScopeBinding b;
            b.name = pname;
            b.local = lid;
            b.type = pt;
            b.riftType = ptype;
            scopes_.back().bindings.push_back(std::move(b));
        }

        lowerStatements(fn.statements);

        if (!blockTerminated()) {
            if (irFn.returnType.isVoid()) {
                terminateReturn(std::nullopt, {});
            } else {
                terminateThrow("Function '" + fn.name + "' completed without returning a value", {});
            }
        }

        fn_ = nullptr;
        scopes_.clear();
        return irFn;
    }

    void lowerStatements(const std::vector<Statement>& stmts)
    {
        for (const auto& stmt : stmts) {
            if (blockTerminated()) break;
            lowerStatement(stmt);
        }
    }

    void lowerLoopJump(LoopContext& loop, BlockId targetBB, bool markElseFalse)
    {
        emitResetScopesDownTo(loop.scopeDepthOnEntry);
        if (markElseFalse && loop.runElseLocal != kInvalidLocal) {
            emitAssignLocal(loop.runElseLocal, IrOperand::makeConst(IrConst::makeBool(false)));
        }
        terminateJump(targetBB);
    }

    void lowerStatement(const Statement& stmt)
    {
        switch (stmt.type) {
        case Statement::Type::VariableDeclaration: {
            const auto& decl = *stmt.variable;
            for (std::size_t i = 0; i < decl.names.size(); ++i) {
                const auto& name = decl.names[i];
                if (decl.values.empty()) {
                    const IrType dt = parseRiftType(decl.type);
                    const IrType stored = dt.isVoid() ? IrType{TypeKind::Any} : dt;
                    const LocalId lid = fn_->addLocal(name, stored, false, decl.isConst, false, false);
                    fn_->locals[lid].trackInit = !stored.isAny();
                    IrInst uninit;
                    uninit.op = IrInstOp::SetUninitialized;
                    uninit.dst = lid;
                    uninit.resultType = stored;
                    emit(std::move(uninit));
                    ScopeBinding b;
                    b.name = name;
                    b.local = lid;
                    b.type = stored;
                    b.riftType = decl.type;
                    b.trackInit = !stored.isAny();
                    scopes_.back().bindings.push_back(std::move(b));
                } else {
                    const auto& valExpr = *decl.values[i];
                    emitPos(valExpr.source);
                    const std::string resolved = resolvedTypeOf(valExpr);
                    const bool isAuto = decl.type == "auto";
                    const bool dynamicAuto = isAuto && (resolved.empty() || resolved == "any" || resolved == "void" || resolved == "type");
                    const std::string staticType = isAuto ? resolved : decl.type;
                    IrType stored = dynamicAuto ? IrType{TypeKind::Any} : parseRiftType(staticType);
                    if (stored.isVoid()) stored = {TypeKind::Any};

                    const LocalId lid = fn_->addLocal(name, stored, false, decl.isConst, false, false);
                    ScopeBinding b;
                    b.name = name;
                    b.local = lid;
                    b.type = stored;
                    b.riftType = dynamicAuto ? std::string{} : staticType;
                    b.isConst = decl.isConst;

                    if (dynamicAuto) {
                        const IrOperand initVal = lowerExpr(valExpr, std::nullopt);
                        const LocalId tyLoc = fn_->addLocal("_ty_" + name, {TypeKind::TypeName}, false, false, false, false);
                        fn_->locals[lid].isDynamicAuto = true;
                        fn_->locals[lid].dynamicTypeLocal = tyLoc;
                        b.dynamicTypeLocal = tyLoc;

                        IrInst infer;
                        infer.op = IrInstOp::InferType;
                        infer.dst = tyLoc;
                        infer.resultType = {TypeKind::TypeName};
                        infer.args.push_back(initVal);
                        infer.isTyped = false;
                        emit(std::move(infer));

                        IrInst val;
                        val.op = IrInstOp::Validate;
                        val.dst = lid;
                        val.resultType = {TypeKind::Any};
                        val.args.push_back(initVal);
                        val.auxLocal = tyLoc;
                        val.text = name;
                        val.isTyped = false;
                        emit(std::move(val));
                    } else {
                        const IrOperand initVal = lowerExpr(valExpr, stored);
                        const IrOperand converted = emitConvert(initVal, stored, name, false, staticType);
                        emitAssignLocal(lid, converted);
                    }
                    scopes_.back().bindings.push_back(std::move(b));
                }
            }
            return;
        }
        case Statement::Type::Assignment: {
            const Operator op = operationOf(stmt);
            if (stmt.name.ends_with(".limit")) {
                emitPos(stmt.expression->source);
                const std::string target = stmt.name.substr(0, stmt.name.size() - 6);
                LoopContext* loop = findLoop(target);
                if (!loop) {
                    terminateThrow("No active loop named '" + target + "'", stmt.expression->source);
                    return;
                }
                const IrOperand val = lowerExpr(*stmt.expression, std::nullopt);
                IrInst inst;
                inst.op = IrInstOp::LoopSetLimit;
                inst.args.push_back(IrOperand::makeLocal(loop->hasLimitLocal));
                inst.args.push_back(IrOperand::makeLocal(loop->limitLocal));
                inst.args.push_back(val);
                inst.isTyped = typeOfOperand(val).isInteger();
                emit(std::move(inst));
                return;
            }
            const ScopeBinding* var = lookupVar(stmt.name);
            if (!var) {
                terminateThrow("Undefined variable: " + stmt.name, stmt.expression ? stmt.expression->source : SourceSpan{});
                return;
            }
            if (var->isConst) {
                terminateThrow("Cannot assign to const variable: " + stmt.name, stmt.expression ? stmt.expression->source : SourceSpan{});
                return;
            }
            if (!stmt.indices.empty()) {
                emitPos(stmt.indices[0]->source);
                std::vector<IrOperand> idxOps;
                idxOps.reserve(stmt.indices.size());
                IrType curType = var->type;
                for (const auto& idxExpr : stmt.indices) {
                    idxOps.push_back(lowerExpr(*idxExpr, std::nullopt));
                    if (curType.isTypedArray()) curType = curType.elementType();
                    else curType = {TypeKind::Any};
                }
                emitPos(stmt.expression->source);
                const IrOperand rawVal = lowerExpr(*stmt.expression, curType.isAny() ? std::nullopt : std::optional<IrType>(curType));
                const IrOperand val = curType.isAny() ? rawVal : emitConvert(rawVal, curType, "array element");

                IrInst setInst;
                setInst.op = IrInstOp::ArraySet;
                setInst.args.push_back(IrOperand::makeLocal(var->local));
                for (auto& idx : idxOps) setInst.args.push_back(std::move(idx));
                setInst.args.push_back(val);
                setInst.resultType = var->type;
                setInst.isTyped = var->type.isTypedArray();
                setInst.text = stmt.name;
                emit(std::move(setInst));
                return;
            }
            if (stmt.expression) emitPos(stmt.expression->source);
            if (op == Operator::Assign) {
                const std::optional<IrType> hint = var->type.isAny() ? std::nullopt : std::optional<IrType>(var->type);
                const IrOperand rhs = lowerExpr(*stmt.expression, hint);
                if (var->type.isAny()) {
                    if (var->dynamicTypeLocal != kInvalidLocal) {
                        IrInst val;
                        val.op = IrInstOp::Validate;
                        val.dst = var->local;
                        val.resultType = {TypeKind::Any};
                        val.args.push_back(rhs);
                        val.auxLocal = var->dynamicTypeLocal;
                        val.text = stmt.name;
                        val.isTyped = false;
                        emit(std::move(val));
                    } else if (var->riftType == "any") {
                        emitAssignLocal(var->local, emitConvert(rhs, {TypeKind::Any}, stmt.name, false, "any"));
                    } else {
                        IrInst val;
                        val.op = IrInstOp::Validate;
                        val.dst = var->local;
                        val.resultType = {TypeKind::Any};
                        val.args.push_back(rhs);
                        val.auxText = var->riftType;
                        val.text = stmt.name;
                        val.isTyped = false;
                        emit(std::move(val));
                    }
                } else {
                    const IrOperand converted = emitConvert(rhs, var->type, stmt.name, false, var->riftType);
                    emitAssignLocal(var->local, converted);
                    if (var->trackInit) {
                        IrInst initMark;
                        initMark.op = IrInstOp::SetInitialized;
                        initMark.dst = var->local;
                        emit(std::move(initMark));
                    }
                }
                return;
            }
            // Compound assignment (+=, -=, *=, /=, %=, ^=, ++, --)
            if (var->trackInit || var->type.isAny()) {
                IrInst ensure;
                ensure.op = IrInstOp::EnsureInit;
                ensure.args.push_back(IrOperand::makeLocal(var->local));
                ensure.text = var->trackInit ? ("Variable used before initialization: " + stmt.name)
                                             : ("Compound assignment to uninitialized variable: " + stmt.name);
                emit(std::move(ensure));
            }
            if (var->type.isBool()) {
                terminateThrow("Boolean variables do not support compound arithmetic assignment", {});
                return;
            }
            const bool isUnit = !stmt.expression;
            const IrOperand rhs = isUnit
                ? IrOperand::makeConst(IrConst::makeSigned(1, TypeKind::I32, true, true))
                : lowerExpr(*stmt.expression, std::nullopt);
            const IrOperand cur = IrOperand::makeLocal(var->local);
            const IrOperand computed = emitBinaryOp(op, cur, rhs, stmt.expression ? stmt.expression->source : SourceSpan{});
            if (var->type.isAny()) {
                if (var->dynamicTypeLocal != kInvalidLocal) {
                    IrInst val;
                    val.op = IrInstOp::Validate;
                    val.dst = var->local;
                    val.resultType = {TypeKind::Any};
                    val.args.push_back(computed);
                    val.auxLocal = var->dynamicTypeLocal;
                    val.text = stmt.name;
                    val.isTyped = false;
                    emit(std::move(val));
                } else if (var->riftType == "any") {
                    emitAssignLocal(var->local, computed);
                } else {
                    IrInst val;
                    val.op = IrInstOp::Validate;
                    val.dst = var->local;
                    val.resultType = {TypeKind::Any};
                    val.args.push_back(computed);
                    val.auxText = var->riftType;
                    val.text = stmt.name;
                    val.isTyped = false;
                    emit(std::move(val));
                }
            } else {
                const IrOperand converted = emitConvert(computed, var->type, stmt.name, false, var->riftType);
                emitAssignLocal(var->local, converted);
            }
            return;
        }
        case Statement::Type::Print: {
            std::vector<IrOperand> args;
            args.reserve(stmt.arguments.size());
            for (const auto& a : stmt.arguments) {
                emitPos(a->source);
                args.push_back(lowerExpr(*a, std::nullopt));
            }
            IrInst inst;
            inst.op = IrInstOp::Print;
            inst.flag = stmt.newline;
            inst.args = std::move(args);
            inst.isTyped = true;
            for (const auto& a : inst.args) {
                if (typeOfOperand(a).isAny() || typeOfOperand(a).isArray()) { inst.isTyped = false; break; }
            }
            emit(std::move(inst));
            return;
        }
        case Statement::Type::If: {
            const BlockId mergeBB = fn_->addBlock();
            for (std::size_t i = 0; i < stmt.branches.size(); ++i) {
                const auto& br = stmt.branches[i];
                emitPos(br.condition->source);
                const IrOperand cond = emitEnsureBool(lowerExpr(*br.condition, IrType{TypeKind::Bool}), "if condition");
                const BlockId thenBB = fn_->addBlock();
                const BlockId nextBB = (i + 1 < stmt.branches.size() || !stmt.elseStatements.empty())
                    ? fn_->addBlock()
                    : mergeBB;
                terminateBranch(cond, thenBB, nextBB, br.condition->source, "if condition");

                switchToBlock(thenBB);
                scopes_.emplace_back();
                lowerStatements(br.statements);
                if (!blockTerminated()) {
                    emitResetScope(scopes_.back());
                    terminateJump(mergeBB);
                }
                scopes_.pop_back();

                switchToBlock(nextBB);
            }
            if (!stmt.elseStatements.empty()) {
                scopes_.emplace_back();
                lowerStatements(stmt.elseStatements);
                if (!blockTerminated()) {
                    emitResetScope(scopes_.back());
                    terminateJump(mergeBB);
                }
                scopes_.pop_back();
                switchToBlock(mergeBB);
            }
            return;
        }
        case Statement::Type::For:
        case Statement::Type::While: {
            const bool isFor = stmt.type == Statement::Type::For;
            const auto usageIt = loopUsage_.find(&stmt);
            const LoopUsage usage = usageIt == loopUsage_.end() ? LoopUsage{} : usageIt->second;
            const bool hasElse = !stmt.loopElseStatements.empty();
            const bool needsState = usage.usesIteration || usage.usesLimit || usage.usesSkip || usage.usesRestart;
            const bool needsLimit = usage.usesLimit;
            const bool needsSkip = isFor && usage.usesSkip;
            const bool needsIter = usage.usesIteration || usage.usesLimit;
            const bool needsRunElse = hasElse && (usage.usesBreak || usage.usesRestart);

            // Outer scope holds `for` initializer variables.
            const std::size_t outerScopeDepth = scopes_.size();
            scopes_.emplace_back();
            if (isFor) lowerStatements(stmt.initializer);

            const BlockId condBB = fn_->addBlock();
            const BlockId postBB = isFor ? fn_->addBlock() : condBB;
            const BlockId bodyCheckBB = (needsLimit || needsSkip || needsIter) ? fn_->addBlock() : fn_->addBlock();
            const BlockId bodyBB = (needsLimit || needsSkip || needsIter) ? fn_->addBlock() : bodyCheckBB;
            const BlockId restartBB = (isFor && usage.usesRestart) ? fn_->addBlock() : kInvalidBlock;
            const BlockId elseBB = hasElse ? fn_->addBlock() : kInvalidBlock;
            const BlockId exitBB = fn_->addBlock();

            LoopContext ctx;
            ctx.name = stmt.loopName;
            ctx.isFor = isFor;
            ctx.condBB = condBB;
            ctx.postBB = postBB;
            ctx.restartBB = restartBB;
            ctx.elseBB = elseBB;
            ctx.exitBB = exitBB;
            ctx.scopeDepthOnEntry = scopes_.size();

            if (needsIter) {
                ctx.iterLocal = fn_->addLocal("_iter", {TypeKind::U64}, false, false, false, true);
                emitAssignLocal(ctx.iterLocal, IrOperand::makeConst(IrConst::makeUnsigned(0, TypeKind::U64)));
            }
            if (needsLimit) {
                ctx.hasLimitLocal = fn_->addLocal("_hlim", {TypeKind::Bool}, false, false, false, true);
                ctx.limitLocal = fn_->addLocal("_lim", {TypeKind::U64}, false, false, false, true);
                emitAssignLocal(ctx.hasLimitLocal, IrOperand::makeConst(IrConst::makeBool(false)));
                emitAssignLocal(ctx.limitLocal, IrOperand::makeConst(IrConst::makeUnsigned(0, TypeKind::U64)));
            }
            if (needsSkip) {
                ctx.skipLocal = fn_->addLocal("_skip", {TypeKind::U64}, false, false, false, true);
                emitAssignLocal(ctx.skipLocal, IrOperand::makeConst(IrConst::makeUnsigned(0, TypeKind::U64)));
            }
            if (needsRunElse) {
                ctx.runElseLocal = fn_->addLocal("_else", {TypeKind::Bool}, false, false, false, true);
                emitAssignLocal(ctx.runElseLocal, IrOperand::makeConst(IrConst::makeBool(true)));
            }
            (void)needsState;

            terminateJump(condBB);

            loops_.push_back(ctx);

            // Condition block
            switchToBlock(condBB);
            const BlockId normalExitBB = hasElse ? elseBB : exitBB;
            if (stmt.expression) {
                emitPos(stmt.expression->source);
                const IrOperand cond = emitEnsureBool(
                    lowerExpr(*stmt.expression, IrType{TypeKind::Bool}),
                    isFor ? "for-loop condition" : "while condition");
                terminateBranch(cond, bodyCheckBB, normalExitBB, stmt.expression->source,
                                isFor ? "for-loop condition" : "while condition");
            } else {
                terminateJump(bodyCheckBB);
            }

            // Limit / skip / iteration counter check block (only when needed)
            if (bodyCheckBB != bodyBB) {
                switchToBlock(bodyCheckBB);
                if (needsLimit) {
                    const LocalId hitLimit = makeTemp({TypeKind::Bool});
                    IrInst chk;
                    chk.op = IrInstOp::LoopCheckLimit;
                    chk.dst = hitLimit;
                    chk.resultType = {TypeKind::Bool};
                    chk.args.push_back(IrOperand::makeLocal(ctx.hasLimitLocal));
                    chk.args.push_back(IrOperand::makeLocal(ctx.iterLocal));
                    chk.args.push_back(IrOperand::makeLocal(ctx.limitLocal));
                    emit(std::move(chk));
                    const BlockId afterLimitBB = fn_->addBlock();
                    terminateBranch(IrOperand::makeLocal(hitLimit), normalExitBB, afterLimitBB, {});
                    switchToBlock(afterLimitBB);
                }
                if (needsSkip) {
                    const LocalId hasSkip = makeTemp({TypeKind::Bool});
                    IrInst cmp;
                    cmp.op = IrInstOp::Compare;
                    cmp.binaryOp = IrBinaryOp::Greater;
                    cmp.dst = hasSkip;
                    cmp.resultType = {TypeKind::Bool};
                    cmp.args.push_back(IrOperand::makeLocal(ctx.skipLocal));
                    cmp.args.push_back(IrOperand::makeConst(IrConst::makeUnsigned(0, TypeKind::U64)));
                    emit(std::move(cmp));
                    const BlockId doSkipBB = fn_->addBlock();
                    const BlockId noSkipBB = fn_->addBlock();
                    terminateBranch(IrOperand::makeLocal(hasSkip), doSkipBB, noSkipBB, {});
                    switchToBlock(doSkipBB);
                    IrInst dec;
                    dec.op = IrInstOp::Binary;
                    dec.binaryOp = IrBinaryOp::Subtract;
                    dec.dst = ctx.skipLocal;
                    dec.resultType = {TypeKind::U64};
                    dec.args.push_back(IrOperand::makeLocal(ctx.skipLocal));
                    dec.args.push_back(IrOperand::makeConst(IrConst::makeUnsigned(1, TypeKind::U64)));
                    emit(std::move(dec));
                    terminateJump(postBB);
                    switchToBlock(noSkipBB);
                }
                if (needsIter) {
                    IrInst inc;
                    inc.op = IrInstOp::LoopIncIter;
                    inc.args.push_back(IrOperand::makeLocal(ctx.iterLocal));
                    emit(std::move(inc));
                }
                terminateJump(bodyBB);
            }

            // Body block
            switchToBlock(bodyBB);
            scopes_.emplace_back();
            lowerStatements(stmt.loopStatements);
            if (!blockTerminated()) {
                emitResetScope(scopes_.back());
                terminateJump(postBB);
            }
            scopes_.pop_back();

            // Post block (for `for` loops)
            if (isFor) {
                switchToBlock(postBB);
                loops_.back().inPost = true;
                lowerStatements(stmt.post);
                loops_.back().inPost = false;
                if (!blockTerminated()) {
                    terminateJump(condBB);
                }
            }

            // Restart block (resets iter + hasLimit + runElse, preserves skip!)
            if (restartBB != kInvalidBlock) {
                switchToBlock(restartBB);
                if (ctx.iterLocal != kInvalidLocal) {
                    emitAssignLocal(ctx.iterLocal, IrOperand::makeConst(IrConst::makeUnsigned(0, TypeKind::U64)));
                }
                if (ctx.hasLimitLocal != kInvalidLocal) {
                    emitAssignLocal(ctx.hasLimitLocal, IrOperand::makeConst(IrConst::makeBool(false)));
                }
                if (ctx.runElseLocal != kInvalidLocal) {
                    emitAssignLocal(ctx.runElseLocal, IrOperand::makeConst(IrConst::makeBool(false)));
                }
                terminateJump(condBB);
            }

            loops_.pop_back();

            // Else block (runs only on normal termination)
            if (hasElse) {
                switchToBlock(elseBB);
                if (needsRunElse) {
                    const BlockId runElseBB = fn_->addBlock();
                    terminateBranch(IrOperand::makeLocal(ctx.runElseLocal), runElseBB, exitBB, {});
                    switchToBlock(runElseBB);
                }
                scopes_.emplace_back();
                lowerStatements(stmt.loopElseStatements);
                if (!blockTerminated()) {
                    emitResetScope(scopes_.back());
                    terminateJump(exitBB);
                }
                scopes_.pop_back();
            }

            // Exit block: drop loop initializer scope locals.
            switchToBlock(exitBB);
            emitResetScope(scopes_.back());
            scopes_.pop_back();
            (void)outerScopeDepth;
            return;
        }
        case Statement::Type::Break: {
            const std::string_view tgt = stmt.name.empty() ? std::string_view("loop") : std::string_view(stmt.name);
            LoopContext* loop = findLoop(tgt);
            if (!loop) {
                terminateThrow(stmt.name.empty() ? "No active loop for 'break'" : ("No active loop named '" + stmt.name + "'"), {});
                return;
            }
            lowerLoopJump(*loop, loop->exitBB, true);
            return;
        }
        case Statement::Type::Return: {
            if (fn_->returnType.isVoid()) {
                if (stmt.expression) {
                    emitPos(stmt.expression->source);
                    (void)lowerExpr(*stmt.expression, std::nullopt);
                    terminateThrow("Void function '" + fn_->name + "' cannot return a value", stmt.expression->source);
                } else {
                    terminateReturn(std::nullopt, {});
                }
            } else {
                if (!stmt.expression) {
                    terminateThrow("Function '" + fn_->name + "' must return a value of type " + fn_->returnRiftType, {});
                } else {
                    emitPos(stmt.expression->source);
                    const IrOperand raw = lowerExpr(*stmt.expression, fn_->returnType);
                    const IrOperand val = emitConvert(raw, fn_->returnType, "return value", false, fn_->returnRiftType);
                    terminateReturn(val, stmt.expression->source);
                }
            }
            return;
        }
        case Statement::Type::ExpressionStatement: {
            if (stmt.expression) {
                emitPos(stmt.expression->source);
                (void)lowerExpr(*stmt.expression, std::nullopt);
            }
            return;
        }
        }
    }

    IrOperand emitBinaryOp(Operator op, IrOperand l, IrOperand r, const SourceSpan& span)
    {
        if (isComparisonOp(op)) {
            const IrType lt = typeOfOperand(l);
            const IrType rt = typeOfOperand(r);
            const LocalId dst = makeTemp({TypeKind::Bool});
            if (lt.isAny() || rt.isAny()) {
                IrInst cmp;
                cmp.op = IrInstOp::DynamicCompare;
                cmp.binaryOp = toIrBinaryOp(op);
                cmp.dst = dst;
                cmp.resultType = {TypeKind::Bool};
                cmp.args = {std::move(l), std::move(r)};
                cmp.isTyped = false;
                cmp.source = toIrPos(span);
                emit(std::move(cmp));
                return IrOperand::makeLocal(dst);
            }
            if ((lt.isBool() && rt.isBool() && (op == Operator::Equal || op == Operator::NotEqual)) ||
                (lt.isChar() && rt.isChar()) ||
                (lt.isString() && rt.isString()) ||
                (lt.isInteger() && rt.isInteger())) {
                IrInst cmp;
                cmp.op = IrInstOp::Compare;
                cmp.binaryOp = toIrBinaryOp(op);
                cmp.dst = dst;
                cmp.resultType = {TypeKind::Bool};
                cmp.args = {std::move(l), std::move(r)};
                cmp.isTyped = true;
                cmp.source = toIrPos(span);
                emit(std::move(cmp));
                return IrOperand::makeLocal(dst);
            }
            if (lt.isNumeric() && rt.isNumeric()) {
                const IrType promoted = promoteNumericIrType(lt, rt);
                IrOperand pl = emitConvert(std::move(l), promoted, "comparison");
                IrOperand pr = emitConvert(std::move(r), promoted, "comparison");
                IrInst cmp;
                cmp.op = IrInstOp::Compare;
                cmp.binaryOp = toIrBinaryOp(op);
                cmp.dst = dst;
                cmp.resultType = {TypeKind::Bool};
                cmp.args = {std::move(pl), std::move(pr)};
                cmp.isTyped = true;
                cmp.source = toIrPos(span);
                emit(std::move(cmp));
                return IrOperand::makeLocal(dst);
            }
            IrInst cmp;
            cmp.op = IrInstOp::DynamicCompare;
            cmp.binaryOp = toIrBinaryOp(op);
            cmp.dst = dst;
            cmp.resultType = {TypeKind::Bool};
            cmp.args = {std::move(l), std::move(r)};
            cmp.isTyped = false;
            cmp.source = toIrPos(span);
            emit(std::move(cmp));
            return IrOperand::makeLocal(dst);
        }

        const IrType lt = typeOfOperand(l);
        const IrType rt = typeOfOperand(r);

        // String / char concatenation
        if (op == Operator::Add && (lt.isString() || lt.isChar()) && (rt.isString() || rt.isChar())) {
            const LocalId dst = makeTemp({TypeKind::String});
            IrInst cat;
            cat.op = IrInstOp::StringConcat;
            cat.dst = dst;
            cat.resultType = {TypeKind::String};
            cat.args = {std::move(l), std::move(r)};
            cat.isTyped = true;
            cat.source = toIrPos(span);
            emit(std::move(cat));
            return IrOperand::makeLocal(dst);
        }

        if (lt.isAny() || rt.isAny() || !lt.isNumeric() || !rt.isNumeric()) {
            const LocalId dst = makeTemp({TypeKind::Any});
            IrInst dyn;
            dyn.op = IrInstOp::DynamicBinary;
            dyn.binaryOp = toIrBinaryOp(op);
            dyn.dst = dst;
            dyn.resultType = {TypeKind::Any};
            dyn.args = {std::move(l), std::move(r)};
            dyn.isTyped = false;
            dyn.source = toIrPos(span);
            emit(std::move(dyn));
            return IrOperand::makeLocal(dst);
        }

        const IrType resultType = promoteNumericIrType(lt, rt, op);
        if (resultType.isAny()) {
            const LocalId dst = makeTemp({TypeKind::Any});
            IrInst dyn;
            dyn.op = IrInstOp::DynamicBinary;
            dyn.binaryOp = toIrBinaryOp(op);
            dyn.dst = dst;
            dyn.resultType = {TypeKind::Any};
            dyn.args = {std::move(l), std::move(r)};
            dyn.isTyped = false;
            dyn.source = toIrPos(span);
            emit(std::move(dyn));
            return IrOperand::makeLocal(dst);
        }

        if (op == Operator::Power && resultType.isInteger()) {
            // Keep base as resultType, exponent as its own integer type (checked negative!).
            const LocalId dst = makeTemp(resultType);
            IrInst bin;
            bin.op = IrInstOp::Binary;
            bin.binaryOp = IrBinaryOp::Power;
            bin.dst = dst;
            bin.resultType = resultType;
            bin.args = {std::move(l), std::move(r)};
            bin.isTyped = true;
            bin.source = toIrPos(span);
            emit(std::move(bin));
            return IrOperand::makeLocal(dst);
        }

        const bool mixedSign = resultType.isUnsignedInt() && (lt.isSignedInt() || rt.isSignedInt());
        IrOperand pl = lt.sameStorage(resultType)
            ? std::move(l)
            : emitConvert(std::move(l), resultType, "arithmetic operand", mixedSign && lt.isSignedInt());
        IrOperand pr = rt.sameStorage(resultType)
            ? std::move(r)
            : emitConvert(std::move(r), resultType, "arithmetic operand", mixedSign && rt.isSignedInt());

        const LocalId dst = makeTemp(resultType);
        IrInst bin;
        bin.op = IrInstOp::Binary;
        bin.binaryOp = toIrBinaryOp(op);
        bin.dst = dst;
        bin.resultType = resultType;
        bin.args = {std::move(pl), std::move(pr)};
        bin.isTyped = true;
        bin.source = toIrPos(span);
        emit(std::move(bin));
        return IrOperand::makeLocal(dst);
    }

    IrOperand lowerLoopMember(const std::string& target, FastCall fc, const SourceSpan& span)
    {
        LoopContext* loop = findLoop(target);
        if (!loop) {
            terminateThrow("No active loop named '" + target + "'", span);
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        if (fc == FastCall::LoopIteration) {
            return IrOperand::makeLocal(loop->iterLocal);
        }
        if (fc == FastCall::LoopLimit) {
            const LocalId dst = makeTemp({TypeKind::U64});
            IrInst gl;
            gl.op = IrInstOp::LoopGetLimit;
            gl.dst = dst;
            gl.resultType = {TypeKind::U64};
            gl.args = {IrOperand::makeLocal(loop->hasLimitLocal), IrOperand::makeLocal(loop->limitLocal)};
            emit(std::move(gl));
            return IrOperand::makeLocal(dst);
        }
        if (fc == FastCall::LoopBreak) {
            lowerLoopJump(*loop, loop->exitBB, true);
            // Switch to a fresh unreachable continuation block if caller emits more code after expression.
            const BlockId deadBB = fn_->addBlock();
            switchToBlock(deadBB);
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        if (fc == FastCall::LoopContinue) {
            const BlockId tgt = loop->inPost ? loop->condBB : loop->postBB;
            lowerLoopJump(*loop, tgt, false);
            const BlockId deadBB = fn_->addBlock();
            switchToBlock(deadBB);
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        if (fc == FastCall::LoopRestart) {
            if (!loop->isFor || loop->restartBB == kInvalidBlock) {
                terminateThrow("restart is only available for for loops", span);
                return IrOperand::makeConst(IrConst::makeMonostate());
            }
            lowerLoopJump(*loop, loop->restartBB, true);
            const BlockId deadBB = fn_->addBlock();
            switchToBlock(deadBB);
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        return IrOperand::makeConst(IrConst::makeMonostate());
    }

    IrOperand lowerWideIntLiteral(const WideInteger& i)
    {
        const bool isUntyped = i.bitWidth == 0;
        const unsigned bits = i.bitWidth ? i.bitWidth : 32;
        if (isUntyped) {
            if (i.negative) {
                if (i.magnitude.high == 0) {
                    constexpr std::uint64_t maxNeg32 = std::uint64_t{1} << 31;
                    constexpr std::uint64_t maxNeg64 = std::uint64_t{1} << 63;
                    if (i.magnitude.low <= maxNeg32) {
                        const auto val = static_cast<std::int64_t>(std::uint64_t{0} - i.magnitude.low);
                        return IrOperand::makeConst(IrConst::makeSigned(val, TypeKind::I32, true, true));
                    }
                    if (i.magnitude.low <= maxNeg64) {
                        const auto val = static_cast<std::int64_t>(std::uint64_t{0} - i.magnitude.low);
                        return IrOperand::makeConst(IrConst::makeSigned(val, TypeKind::I64, false, true));
                    }
                }
                constexpr UInt128 maxNeg128{UINT64_C(1) << 63, 0};
                if (i.magnitude <= maxNeg128) {
                    return IrOperand::makeConst(IrConst::makeI128(NativeI128::fromMagnitude(i.magnitude, true)));
                }
                return IrOperand::makeConst(IrConst::makeI128(NativeI128::fromMagnitude(i.magnitude, true)));
            }
            if (i.magnitude.high == 0) {
                if (i.magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
                    return IrOperand::makeConst(IrConst::makeSigned(static_cast<std::int64_t>(i.magnitude.low), TypeKind::I32, true, true));
                }
                if (i.magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                    return IrOperand::makeConst(IrConst::makeSigned(static_cast<std::int64_t>(i.magnitude.low), TypeKind::I64, false, true));
                }
                return IrOperand::makeConst(IrConst::makeUnsigned(i.magnitude.low, TypeKind::U64));
            }
            if (i.magnitude.high < (UINT64_C(1) << 63)) {
                return IrOperand::makeConst(IrConst::makeI128(NativeI128::fromMagnitude(i.magnitude, false)));
            }
            return IrOperand::makeConst(IrConst::makeU128(i.magnitude));
        }

        if (!i.isUnsigned && bits <= 64 && i.magnitude.high == 0) {
            if (!i.negative && i.magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                const auto val = static_cast<std::int64_t>(i.magnitude.low);
                const TypeKind tk = bits == 8 ? TypeKind::I8 : bits == 16 ? TypeKind::I16 : bits == 32 ? TypeKind::I32 : TypeKind::I64;
                return IrOperand::makeConst(IrConst::makeSigned(val, tk, bits == 32, false));
            }
            if (i.negative) {
                constexpr std::uint64_t maxNeg64 = UINT64_C(1) << 63;
                if (i.magnitude.low <= maxNeg64) {
                    const auto val = static_cast<std::int64_t>(std::uint64_t{0} - i.magnitude.low);
                    const TypeKind tk = bits == 8 ? TypeKind::I8 : bits == 16 ? TypeKind::I16 : bits == 32 ? TypeKind::I32 : TypeKind::I64;
                    return IrOperand::makeConst(IrConst::makeSigned(val, tk, bits == 32, false));
                }
            }
        }
        if (i.isUnsigned && bits <= 64 && i.magnitude.high == 0 && !i.negative) {
            const TypeKind tk = bits == 8 ? TypeKind::U8 : bits == 16 ? TypeKind::U16 : bits == 32 ? TypeKind::U32 : TypeKind::U64;
            return IrOperand::makeConst(IrConst::makeUnsigned(i.magnitude.low, tk));
        }
        if (i.isUnsigned) {
            return IrOperand::makeConst(IrConst::makeU128(i.magnitude));
        }
        return IrOperand::makeConst(IrConst::makeI128(NativeI128::fromMagnitude(i.magnitude, i.negative)));
    }

    IrOperand lowerExpr(const Expression& expr, std::optional<IrType> targetHint)
    {
        switch (expr.type) {
        case Expression::Type::Number: {
            if (const auto* i = std::get_if<WideInteger>(&expr.value)) {
                return lowerWideIntLiteral(*i);
            }
            if (const auto* f = std::get_if<float>(&expr.value)) {
                return IrOperand::makeConst(IrConst::makeF32(*f));
            }
            if (const auto* d = std::get_if<double>(&expr.value)) {
                return IrOperand::makeConst(IrConst::makeF64(*d));
            }
            if (const auto* dec = std::get_if<Decimal>(&expr.value)) {
                return IrOperand::makeConst(IrConst::makeDecimal(*dec));
            }
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        case Expression::Type::String:
            return IrOperand::makeConst(IrConst::makeString(std::get<std::u16string>(expr.value)));
        case Expression::Type::Character:
            return IrOperand::makeConst(IrConst::makeChar(std::get<char16_t>(expr.value)));
        case Expression::Type::Boolean:
            return IrOperand::makeConst(IrConst::makeBool(std::get<bool>(expr.value)));
        case Expression::Type::TypeName:
            return IrOperand::makeConst(IrConst::makeTypeName(expr.name));
        case Expression::Type::Array: {
            const std::string resolved = resolvedTypeOf(expr);
            IrType arrType = parseRiftType(resolved);
            if ((arrType.kind == TypeKind::UntypedArray || arrType.isAny()) && targetHint && targetHint->isTypedArray()) {
                arrType = *targetHint;
            }
            const bool isTyped = arrType.isTypedArray();
            const IrType elemType = isTyped ? arrType.elementType() : IrType{TypeKind::Any};
            const std::string elemRift = isTyped ? elemType.riftName() : (resolved.ends_with("[]") ? resolved.substr(0, resolved.size() - 2) : std::string{});

            std::vector<IrOperand> elems;
            elems.reserve(expr.arguments.size());
            for (const auto& item : expr.arguments) {
                emitPos(item->source);
                const IrOperand raw = lowerExpr(*item, isTyped ? std::optional<IrType>(elemType) : std::nullopt);
                elems.push_back(isTyped ? emitConvert(raw, elemType, "array element", false, elemRift) : emitConvert(raw, {TypeKind::Any}, "array element", false, "any"));
            }

            const IrType dstType = isTyped ? arrType : IrType{TypeKind::Any};
            const LocalId dst = makeTemp(dstType);
            IrInst inst;
            inst.op = IrInstOp::ArrayNew;
            inst.dst = dst;
            inst.resultType = dstType;
            inst.args = std::move(elems);
            inst.auxText = elemRift;
            inst.isTyped = isTyped;
            emit(std::move(inst));
            return IrOperand::makeLocal(dst);
        }
        case Expression::Type::Identifier: {
            const auto dot = expr.name.rfind('.');
            const FastCall fc = dot != std::string::npos ? fastCallOf(expr) : FastCall::None;
            if (isLoopMember(fc)) {
                return lowerLoopMember(expr.name.substr(0, dot), fc, expr.source);
            }
            const ScopeBinding* var = lookupVar(expr.name);
            if (!var) {
                IrInst err;
                err.op = IrInstOp::RuntimeError;
                err.text = "Undefined variable: " + expr.name;
                emit(std::move(err));
                return IrOperand::makeConst(IrConst::makeMonostate());
            }
            if (var->trackInit || var->type.isAny()) {
                IrInst ensure;
                ensure.op = IrInstOp::EnsureInit;
                ensure.args.push_back(IrOperand::makeLocal(var->local));
                ensure.text = "Variable used before initialization: " + expr.name;
                emit(std::move(ensure));
            }
            return IrOperand::makeLocal(var->local);
        }
        case Expression::Type::Member: {
            if (expr.name == "length") {
                const IrOperand recv = lowerExpr(*expr.left, std::nullopt);
                const IrType rt = typeOfOperand(recv);
                const bool typed = rt.isTypedArray();
                const IrType dstType = typed ? IrType{TypeKind::I32, 0, true} : IrType{TypeKind::Any};
                const LocalId dst = makeTemp(dstType);
                IrInst len;
                len.op = IrInstOp::ArrayLength;
                len.dst = dst;
                len.resultType = dstType;
                len.args.push_back(recv);
                len.isTyped = typed;
                emit(std::move(len));
                return IrOperand::makeLocal(dst);
            }
            const FastCall fc = fastCallOf(expr);
            if (expr.left && expr.left->type == Expression::Type::Identifier && isLoopMember(fc)) {
                return lowerLoopMember(expr.left->name, fc, expr.source);
            }
            IrInst err;
            err.op = IrInstOp::RuntimeError;
            err.text = "Unknown array member: " + expr.name;
            emit(std::move(err));
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        case Expression::Type::Index: {
            const IrOperand base = lowerExpr(*expr.left, std::nullopt);
            IrType resType = typeOfOperand(base);
            bool typed = resType.isTypedArray();
            std::vector<IrOperand> idxOps;
            idxOps.reserve(expr.indices.size());
            for (const auto& idxExpr : expr.indices) {
                emitPos(idxExpr->source);
                idxOps.push_back(lowerExpr(*idxExpr, std::nullopt));
                if (typed && resType.arrayDepth > 0) resType = resType.elementType();
                else { typed = false; resType = {TypeKind::Any}; }
            }
            const LocalId dst = makeTemp(resType);
            IrInst get;
            get.op = IrInstOp::ArrayGet;
            get.dst = dst;
            get.resultType = resType;
            get.args.push_back(base);
            for (auto& idx : idxOps) get.args.push_back(std::move(idx));
            get.isTyped = typed;
            emit(std::move(get));
            return IrOperand::makeLocal(dst);
        }
        case Expression::Type::Unary: {
            const Operator op = operationOf(expr);
            // Fold unary minus directly onto integer literals so INT64_MIN / INT128_MIN
            // are represented exactly without overflowing positive MAX + 1.
            if (op == Operator::Subtract && expr.left && expr.left->type == Expression::Type::Number) {
                if (const auto* wi = std::get_if<WideInteger>(&expr.left->value); wi && !wi->isUnsigned) {
                    WideInteger neg = *wi;
                    if (neg.magnitude != UInt128{}) neg.negative = !neg.negative;
                    return lowerWideIntLiteral(neg);
                }
            }
            const IrOperand operand = lowerExpr(*expr.left, std::nullopt);
            const IrType ot = typeOfOperand(operand);
            if (op == Operator::LogicalNot) {
                const LocalId dst = makeTemp({TypeKind::Bool});
                if (ot.isBool()) {
                    IrInst u;
                    u.op = IrInstOp::Unary;
                    u.unaryOp = IrUnaryOp::LogicalNot;
                    u.dst = dst;
                    u.resultType = {TypeKind::Bool};
                    u.args.push_back(operand);
                    u.isTyped = true;
                    emit(std::move(u));
                } else {
                    IrInst u;
                    u.op = IrInstOp::DynamicUnary;
                    u.unaryOp = IrUnaryOp::LogicalNot;
                    u.dst = dst;
                    u.resultType = {TypeKind::Bool};
                    u.args.push_back(operand);
                    u.isTyped = false;
                    emit(std::move(u));
                }
                return IrOperand::makeLocal(dst);
            }
            if (ot.isSignedInt() || ot.isFloat() || ot.isDecimal()) {
                const LocalId dst = makeTemp(ot);
                IrInst u;
                u.op = IrInstOp::Unary;
                u.unaryOp = IrUnaryOp::Negate;
                u.dst = dst;
                u.resultType = ot;
                u.args.push_back(operand);
                u.isTyped = true;
                emit(std::move(u));
                return IrOperand::makeLocal(dst);
            }
            const LocalId dst = makeTemp({TypeKind::Any});
            IrInst u;
            u.op = IrInstOp::DynamicUnary;
            u.unaryOp = IrUnaryOp::Negate;
            u.dst = dst;
            u.resultType = {TypeKind::Any};
            u.args.push_back(operand);
            u.isTyped = false;
            emit(std::move(u));
            return IrOperand::makeLocal(dst);
        }
        case Expression::Type::Binary: {
            const Operator op = operationOf(expr);
            if (op == Operator::LogicalAnd) {
                const LocalId res = makeTemp({TypeKind::Bool});
                const IrOperand l = emitEnsureBool(lowerExpr(*expr.left, IrType{TypeKind::Bool}), "Logical AND operand");
                const BlockId rhsBB = fn_->addBlock();
                const BlockId falseBB = fn_->addBlock();
                const BlockId mergeBB = fn_->addBlock();
                terminateBranch(l, rhsBB, falseBB, expr.source, "Logical AND operand");

                switchToBlock(rhsBB);
                const IrOperand r = emitEnsureBool(lowerExpr(*expr.right, IrType{TypeKind::Bool}), "Logical AND operand");
                emitAssignLocal(res, r);
                terminateJump(mergeBB);

                switchToBlock(falseBB);
                emitAssignLocal(res, IrOperand::makeConst(IrConst::makeBool(false)));
                terminateJump(mergeBB);

                switchToBlock(mergeBB);
                return IrOperand::makeLocal(res);
            }
            if (op == Operator::LogicalOr) {
                const LocalId res = makeTemp({TypeKind::Bool});
                const IrOperand l = emitEnsureBool(lowerExpr(*expr.left, IrType{TypeKind::Bool}), "Logical OR operand");
                const BlockId trueBB = fn_->addBlock();
                const BlockId rhsBB = fn_->addBlock();
                const BlockId mergeBB = fn_->addBlock();
                terminateBranch(l, trueBB, rhsBB, expr.source, "Logical OR operand");

                switchToBlock(trueBB);
                emitAssignLocal(res, IrOperand::makeConst(IrConst::makeBool(true)));
                terminateJump(mergeBB);

                switchToBlock(rhsBB);
                const IrOperand r = emitEnsureBool(lowerExpr(*expr.right, IrType{TypeKind::Bool}), "Logical OR operand");
                emitAssignLocal(res, r);
                terminateJump(mergeBB);

                switchToBlock(mergeBB);
                return IrOperand::makeLocal(res);
            }
            const IrOperand l = lowerExpr(*expr.left, std::nullopt);
            const IrOperand r = lowerExpr(*expr.right, std::nullopt);
            emitPos(expr.source);
            return emitBinaryOp(op, l, r, expr.source);
        }
        case Expression::Type::Conditional: {
            const IrOperand cond = emitEnsureBool(lowerExpr(*expr.left, IrType{TypeKind::Bool}), "Conditional expression condition");
            const std::string resolved = resolvedTypeOf(expr);
            IrType resType = parseRiftType(resolved);
            if (resType.isVoid()) resType = {TypeKind::Any};
            const LocalId res = makeTemp(resType);

            const BlockId thenBB = fn_->addBlock();
            const BlockId elseBB = fn_->addBlock();
            const BlockId mergeBB = fn_->addBlock();
            terminateBranch(cond, thenBB, elseBB, expr.source, "Conditional expression condition");

            switchToBlock(thenBB);
            const IrOperand tVal = lowerExpr(*expr.right, resType.isAny() ? std::nullopt : std::optional<IrType>(resType));
            emitAssignLocal(res, emitConvert(tVal, resType, "conditional expression", false, resolved));
            terminateJump(mergeBB);

            switchToBlock(elseBB);
            const IrOperand fVal = lowerExpr(*expr.third, resType.isAny() ? std::nullopt : std::optional<IrType>(resType));
            emitAssignLocal(res, emitConvert(fVal, resType, "conditional expression", false, resolved));
            terminateJump(mergeBB);

            switchToBlock(mergeBB);
            return IrOperand::makeLocal(res);
        }
        case Expression::Type::Call: {
            const FastCall fc = fastCallOf(expr);
            if (fc == FastCall::Append) {
                const auto& recv = *expr.left;
                const ScopeBinding* var = lookupVar(recv.name);
                if (!var) {
                    IrInst err;
                    err.op = IrInstOp::RuntimeError;
                    err.text = "Undefined array: " + recv.name;
                    emit(std::move(err));
                    return IrOperand::makeConst(IrConst::makeMonostate());
                }
                const bool typed = var->type.isTypedArray();
                const IrType elemType = typed ? var->type.elementType() : IrType{TypeKind::Any};
                const IrOperand rawItem = lowerExpr(*expr.arguments.front(), typed ? std::optional<IrType>(elemType) : std::nullopt);
                const IrOperand item = typed ? emitConvert(rawItem, elemType, "array element") : emitConvert(rawItem, {TypeKind::Any}, "array element", false, "any");

                if (var->trackInit && typed) {
                    IrInst initMark;
                    initMark.op = IrInstOp::SetInitialized;
                    initMark.dst = var->local;
                    emit(std::move(initMark));
                }
                IrInst app;
                app.op = IrInstOp::ArrayAppend;
                app.args.push_back(IrOperand::makeLocal(var->local));
                app.args.push_back(item);
                app.flag = var->isConst;
                app.text = recv.name;
                app.auxText = var->riftType;
                app.auxLocal = var->dynamicTypeLocal;
                app.isTyped = typed;
                emit(std::move(app));
                return IrOperand::makeConst(IrConst::makeMonostate());
            }
            if (fc == FastCall::LoopSkip || fc == FastCall::LoopBreakIf) {
                const auto dot = expr.name.rfind('.');
                const std::string target = expr.name.substr(0, dot);
                LoopContext* loop = findLoop(target);
                if (!loop) {
                    terminateThrow("No active loop named '" + target + "'", expr.source);
                    return IrOperand::makeConst(IrConst::makeMonostate());
                }
                const IrOperand arg = lowerExpr(*expr.arguments.front(), std::nullopt);
                if (fc == FastCall::LoopSkip) {
                    if (!loop->isFor || loop->skipLocal == kInvalidLocal) {
                        terminateThrow("skip is only available for for loops", expr.source);
                        return IrOperand::makeConst(IrConst::makeMonostate());
                    }
                    IrInst skip;
                    skip.op = IrInstOp::LoopAddSkip;
                    skip.args.push_back(IrOperand::makeLocal(loop->skipLocal));
                    skip.args.push_back(arg);
                    skip.isTyped = typeOfOperand(arg).isInteger();
                    emit(std::move(skip));
                    return IrOperand::makeConst(IrConst::makeMonostate());
                }
                const IrOperand cond = emitEnsureBool(arg, "loop.break_if argument");
                const BlockId brkBB = fn_->addBlock();
                const BlockId contBB = fn_->addBlock();
                terminateBranch(cond, brkBB, contBB, expr.source, "loop.break_if argument");
                switchToBlock(brkBB);
                lowerLoopJump(*loop, loop->exitBB, true);
                switchToBlock(contBB);
                return IrOperand::makeConst(IrConst::makeMonostate());
            }
            if (isTypeBuiltin(fc)) {
                // Direct typed conversion specialization (zero RuntimeValue boxing!)
                if (auto convTarget = conversionTargetType(fc); convTarget && expr.arguments.size() == 1) {
                    const IrOperand arg = lowerExpr(*expr.arguments[0], std::nullopt);
                    if (!typeOfOperand(arg).isAny()) {
                        return emitConvert(arg, *convTarget, "conversion");
                    }
                }
                if (isTypeOfBuiltin(fc) && expr.arguments.size() == 1 && expr.arguments[0]->type == Expression::Type::TypeName) {
                    return IrOperand::makeConst(IrConst::makeTypeName(expr.arguments[0]->name));
                }
                if ((fc == FastCall::IsInteger || fc == FastCall::IsNumeric || fc == FastCall::IsBool) &&
                    expr.arguments.size() == 1) {
                    const IrOperand arg = lowerExpr(*expr.arguments[0], std::nullopt);
                    const IrType at = typeOfOperand(arg);
                    if (!at.isAny() && at.kind != TypeKind::TypeName) {
                        const bool res = fc == FastCall::IsInteger ? at.isInteger()
                            : fc == FastCall::IsNumeric ? at.isNumeric()
                            : at.isBool();
                        return IrOperand::makeConst(IrConst::makeBool(res));
                    }
                    const LocalId dst = makeTemp({TypeKind::Bool});
                    IrInst tb;
                    tb.op = IrInstOp::TypeBuiltin;
                    tb.builtin = toIrBuiltin(fc);
                    tb.dst = dst;
                    tb.resultType = {TypeKind::Bool};
                    tb.args.push_back(arg);
                    tb.isTyped = false;
                    emit(std::move(tb));
                    return IrOperand::makeLocal(dst);
                }
                const bool inspectVar = (fc == FastCall::SizeOf || fc == FastCall::Sizeof || isTypeOfBuiltin(fc)) &&
                    expr.arguments.size() == 1 && expr.arguments[0]->type == Expression::Type::Identifier;
                if (inspectVar) {
                    const ScopeBinding* var = lookupVar(expr.arguments[0]->name);
                    if (var) {
                        if (var->trackInit || var->type.isAny()) {
                            IrInst ensure;
                            ensure.op = IrInstOp::EnsureInit;
                            ensure.args.push_back(IrOperand::makeLocal(var->local));
                            ensure.text = "Variable used before initialization: " + expr.arguments[0]->name;
                            emit(std::move(ensure));
                        }
                        if (isTypeOfBuiltin(fc)) {
                            if (var->dynamicTypeLocal != kInvalidLocal) {
                                return IrOperand::makeLocal(var->dynamicTypeLocal);
                            }
                            if (!var->type.isAny()) {
                                return IrOperand::makeConst(IrConst::makeTypeName(var->riftType));
                            }
                            const LocalId dst = makeTemp({TypeKind::Any});
                            IrInst tb;
                            tb.op = IrInstOp::TypeBuiltin;
                            tb.builtin = toIrBuiltin(fc);
                            tb.dst = dst;
                            tb.resultType = {TypeKind::Any};
                            tb.args.push_back(IrOperand::makeLocal(var->local));
                            tb.flag = true; // inspectVar for `any`
                            tb.isTyped = false;
                            emit(std::move(tb));
                            return IrOperand::makeLocal(dst);
                        }
                        // size_of / sizeof on known variable
                        IrOperand typeArg;
                        if (var->dynamicTypeLocal != kInvalidLocal) {
                            typeArg = IrOperand::makeLocal(var->dynamicTypeLocal);
                        } else if (!var->type.isAny()) {
                            typeArg = IrOperand::makeConst(IrConst::makeTypeName(var->riftType));
                        } else {
                            typeArg = IrOperand::makeLocal(var->local);
                        }
                        const LocalId dst = makeTemp({TypeKind::Any});
                        IrInst tb;
                        tb.op = IrInstOp::TypeBuiltin;
                        tb.builtin = toIrBuiltin(fc);
                        tb.dst = dst;
                        tb.resultType = {TypeKind::Any};
                        tb.args.push_back(std::move(typeArg));
                        tb.isTyped = false;
                        emit(std::move(tb));
                        return IrOperand::makeLocal(dst);
                    }
                }
                std::vector<IrOperand> args;
                args.reserve(expr.arguments.size());
                for (const auto& a : expr.arguments) args.push_back(lowerExpr(*a, std::nullopt));
                const LocalId dst = makeTemp({TypeKind::Any});
                IrInst tb;
                tb.op = IrInstOp::TypeBuiltin;
                tb.builtin = toIrBuiltin(fc);
                tb.dst = dst;
                tb.resultType = {TypeKind::Any};
                tb.args = std::move(args);
                tb.isTyped = false;
                emit(std::move(tb));
                return IrOperand::makeLocal(dst);
            }

            const Function* target = fastFunctionOf(expr);
            if (!target) {
                if (auto it = funcNames_.find(expr.name); it != funcNames_.end()) {
                    target = &program_.functions[it->second];
                }
            }
            if (!target) {
                IrInst err;
                err.op = IrInstOp::RuntimeError;
                err.text = "Undefined function: " + expr.name;
                emit(std::move(err));
                return IrOperand::makeConst(IrConst::makeMonostate());
            }
            const FuncId calleeId = funcIds_.at(target);
            std::vector<IrOperand> args;
            args.reserve(expr.arguments.size());
            for (std::size_t i = 0; i < expr.arguments.size(); ++i) {
                const auto& [pname, ptype] = target->parameters[i];
                const IrType pt = parseRiftType(ptype);
                const IrOperand raw = lowerExpr(*expr.arguments[i], pt.isAny() ? std::nullopt : std::optional<IrType>(pt));
                args.push_back(emitConvert(raw, pt, pname, false, ptype));
            }
            const IrType retType = parseRiftType(target->returnType);
            IrInst call;
            call.op = IrInstOp::Call;
            call.callee = calleeId;
            call.args = std::move(args);
            call.resultType = retType;
            call.isTyped = !retType.isAny();
            if (!retType.isVoid()) {
                call.dst = makeTemp(retType);
                emit(std::move(call));
                return IrOperand::makeLocal(call.dst);
            }
            emit(std::move(call));
            return IrOperand::makeConst(IrConst::makeMonostate());
        }
        }
        return IrOperand::makeConst(IrConst::makeMonostate());
    }
};

} // namespace

IrProgram buildIr(const Program& program, const AnalysisResult& analysis)
{
    IrBuilder builder(program, analysis);
    return builder.build();
}

} // namespace rift::ir
