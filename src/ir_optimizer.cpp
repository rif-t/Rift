#include "ir.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace rift::ir {
namespace {

bool isPureNonTrapping(const IrInst& inst, const IrFunction& fn)
{
    switch (inst.op) {
    case IrInstOp::Assign:
        return true;
    case IrInstOp::Compare:
        return inst.args.size() == 2 &&
               !fn.locals[inst.dst].type.isAny();
    case IrInstOp::Unary:
        if (inst.unaryOp == IrUnaryOp::LogicalNot) return true;
        return inst.resultType.isFloat(); // integer negate can overflow MIN
    case IrInstOp::Convert:
        if (inst.args.size() == 1 && inst.args[0].isLocal()) {
            return fn.locals[inst.args[0].local].type.sameStorage(inst.resultType);
        }
        return false;
    case IrInstOp::LoopCheckLimit:
        return true;
    default:
        return false;
    }
}

std::optional<std::int64_t> signedConstValue(const IrOperand& op)
{
    if (!op.isConst()) return std::nullopt;
    if (const auto* i = std::get_if<std::int64_t>(&op.constant.value)) return *i;
    return std::nullopt;
}

std::optional<std::uint64_t> unsignedConstValue(const IrOperand& op)
{
    if (!op.isConst()) return std::nullopt;
    if (const auto* u = std::get_if<std::uint64_t>(&op.constant.value)) return *u;
    return std::nullopt;
}

bool isIntZero(const IrOperand& op)
{
    if (!op.isConst() || !op.constant.type.isInteger()) return false;
    if (const auto* i = std::get_if<std::int64_t>(&op.constant.value)) return *i == 0;
    if (const auto* u = std::get_if<std::uint64_t>(&op.constant.value)) return *u == 0;
    if (const auto* i128 = std::get_if<NativeI128>(&op.constant.value)) return i128->hi == 0 && i128->lo == 0;
    if (const auto* u128 = std::get_if<UInt128>(&op.constant.value)) return u128->high == 0 && u128->low == 0;
    return false;
}

bool isIntOne(const IrOperand& op)
{
    if (!op.isConst() || !op.constant.type.isInteger()) return false;
    if (const auto* i = std::get_if<std::int64_t>(&op.constant.value)) return *i == 1;
    if (const auto* u = std::get_if<std::uint64_t>(&op.constant.value)) return *u == 1;
    if (const auto* i128 = std::get_if<NativeI128>(&op.constant.value)) return i128->hi == 0 && i128->lo == 1;
    if (const auto* u128 = std::get_if<UInt128>(&op.constant.value)) return u128->high == 0 && u128->low == 1;
    return false;
}

bool fitsSignedRange(std::int64_t v, unsigned bits)
{
    if (bits >= 64) return true;
    const std::int64_t maxV = (std::int64_t{1} << (bits - 1)) - 1;
    const std::int64_t minV = -(std::int64_t{1} << (bits - 1));
    return v >= minV && v <= maxV;
}

bool fitsUnsignedRange(std::uint64_t v, unsigned bits)
{
    if (bits >= 64) return true;
    return v <= ((std::uint64_t{1} << bits) - 1);
}

std::optional<IrConst> tryFoldBinary(IrBinaryOp op, const IrConst& lc, const IrConst& rc, IrType resultType)
{
    // Signed <= 64-bit integer arithmetic
    if (resultType.isSignedInt() && resultType.intBitWidth() <= 64 &&
        std::holds_alternative<std::int64_t>(lc.value) && std::holds_alternative<std::int64_t>(rc.value)) {
        const std::int64_t a = std::get<std::int64_t>(lc.value);
        const std::int64_t b = std::get<std::int64_t>(rc.value);
        const unsigned bits = resultType.intBitWidth();
        std::int64_t r = 0;
        switch (op) {
        case IrBinaryOp::Add:
            if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
                (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b)) return std::nullopt;
            r = a + b;
            break;
        case IrBinaryOp::Subtract:
            if ((b < 0 && a > std::numeric_limits<std::int64_t>::max() + b) ||
                (b > 0 && a < std::numeric_limits<std::int64_t>::min() + b)) return std::nullopt;
            r = a - b;
            break;
        case IrBinaryOp::Multiply:
            if (a == -1 && b == std::numeric_limits<std::int64_t>::min()) return std::nullopt;
            if (b == -1 && a == std::numeric_limits<std::int64_t>::min()) return std::nullopt;
            r = static_cast<std::int64_t>(static_cast<std::uint64_t>(a) * static_cast<std::uint64_t>(b));
            if (b != 0 && r / b != a) return std::nullopt;
            break;
        case IrBinaryOp::Divide:
            if (b == 0) return std::nullopt;
            if (a == std::numeric_limits<std::int64_t>::min() && b == -1) return std::nullopt;
            r = a / b;
            break;
        case IrBinaryOp::Remainder:
            if (b == 0) return std::nullopt;
            if (a == std::numeric_limits<std::int64_t>::min() && b == -1) r = 0;
            else r = a % b;
            break;
        default:
            return std::nullopt;
        }
        if (!fitsSignedRange(r, bits)) return std::nullopt;
        return IrConst::makeSigned(r, resultType.kind, resultType.isIntAlias, false);
    }

    // Unsigned <= 64-bit integer arithmetic
    if (resultType.isUnsignedInt() && resultType.intBitWidth() <= 64 &&
        std::holds_alternative<std::uint64_t>(lc.value) && std::holds_alternative<std::uint64_t>(rc.value)) {
        const std::uint64_t a = std::get<std::uint64_t>(lc.value);
        const std::uint64_t b = std::get<std::uint64_t>(rc.value);
        const unsigned bits = resultType.intBitWidth();
        std::uint64_t r = 0;
        switch (op) {
        case IrBinaryOp::Add:
            r = a + b;
            if (r < a) return std::nullopt;
            break;
        case IrBinaryOp::Subtract:
            if (a < b) return std::nullopt;
            r = a - b;
            break;
        case IrBinaryOp::Multiply:
            if (b != 0 && a > std::numeric_limits<std::uint64_t>::max() / b) return std::nullopt;
            r = a * b;
            break;
        case IrBinaryOp::Divide:
            if (b == 0) return std::nullopt;
            r = a / b;
            break;
        case IrBinaryOp::Remainder:
            if (b == 0) return std::nullopt;
            r = a % b;
            break;
        default:
            return std::nullopt;
        }
        if (!fitsUnsignedRange(r, bits)) return std::nullopt;
        return IrConst::makeUnsigned(r, resultType.kind);
    }

    // Double arithmetic
    if (resultType.kind == TypeKind::F64 &&
        std::holds_alternative<double>(lc.value) && std::holds_alternative<double>(rc.value)) {
        const double a = std::get<double>(lc.value);
        const double b = std::get<double>(rc.value);
        double r = 0.0;
        switch (op) {
        case IrBinaryOp::Add: r = a + b; break;
        case IrBinaryOp::Subtract: r = a - b; break;
        case IrBinaryOp::Multiply: r = a * b; break;
        case IrBinaryOp::Divide: if (b == 0.0) return std::nullopt; r = a / b; break;
        case IrBinaryOp::Remainder: if (b == 0.0) return std::nullopt; r = std::fmod(a, b); break;
        case IrBinaryOp::Power: r = std::pow(a, b); break;
        default: return std::nullopt;
        }
        if (!std::isfinite(r)) return std::nullopt;
        return IrConst::makeF64(r);
    }

    // Float arithmetic
    if (resultType.kind == TypeKind::F32 &&
        std::holds_alternative<float>(lc.value) && std::holds_alternative<float>(rc.value)) {
        const float a = std::get<float>(lc.value);
        const float b = std::get<float>(rc.value);
        float r = 0.0f;
        switch (op) {
        case IrBinaryOp::Add: r = a + b; break;
        case IrBinaryOp::Subtract: r = a - b; break;
        case IrBinaryOp::Multiply: r = a * b; break;
        case IrBinaryOp::Divide: if (b == 0.0f) return std::nullopt; r = a / b; break;
        case IrBinaryOp::Remainder: if (b == 0.0f) return std::nullopt; r = std::fmod(a, b); break;
        case IrBinaryOp::Power: r = std::pow(a, b); break;
        default: return std::nullopt;
        }
        if (!std::isfinite(r)) return std::nullopt;
        return IrConst::makeF32(r);
    }

    return std::nullopt;
}

std::optional<IrConst> tryFoldCompare(IrBinaryOp op, const IrConst& lc, const IrConst& rc)
{
    auto evalOrder = [&](int order) -> bool {
        switch (op) {
        case IrBinaryOp::Equal: return order == 0;
        case IrBinaryOp::NotEqual: return order != 0;
        case IrBinaryOp::Less: return order < 0;
        case IrBinaryOp::LessEqual: return order <= 0;
        case IrBinaryOp::Greater: return order > 0;
        case IrBinaryOp::GreaterEqual: return order >= 0;
        default: return false;
        }
    };

    if (std::holds_alternative<std::int64_t>(lc.value) && std::holds_alternative<std::int64_t>(rc.value)) {
        const auto a = std::get<std::int64_t>(lc.value);
        const auto b = std::get<std::int64_t>(rc.value);
        return IrConst::makeBool(evalOrder(a == b ? 0 : (a < b ? -1 : 1)));
    }
    if (std::holds_alternative<std::uint64_t>(lc.value) && std::holds_alternative<std::uint64_t>(rc.value)) {
        const auto a = std::get<std::uint64_t>(lc.value);
        const auto b = std::get<std::uint64_t>(rc.value);
        return IrConst::makeBool(evalOrder(a == b ? 0 : (a < b ? -1 : 1)));
    }
    if (std::holds_alternative<std::int64_t>(lc.value) && std::holds_alternative<std::uint64_t>(rc.value)) {
        const auto a = std::get<std::int64_t>(lc.value);
        const auto b = std::get<std::uint64_t>(rc.value);
        const int ord = std::cmp_equal(a, b) ? 0 : (std::cmp_less(a, b) ? -1 : 1);
        return IrConst::makeBool(evalOrder(ord));
    }
    if (std::holds_alternative<std::uint64_t>(lc.value) && std::holds_alternative<std::int64_t>(rc.value)) {
        const auto a = std::get<std::uint64_t>(lc.value);
        const auto b = std::get<std::int64_t>(rc.value);
        const int ord = std::cmp_equal(a, b) ? 0 : (std::cmp_less(a, b) ? -1 : 1);
        return IrConst::makeBool(evalOrder(ord));
    }
    if (std::holds_alternative<double>(lc.value) && std::holds_alternative<double>(rc.value)) {
        const auto a = std::get<double>(lc.value);
        const auto b = std::get<double>(rc.value);
        if (std::isnan(a) || std::isnan(b)) return std::nullopt;
        return IrConst::makeBool(evalOrder(a == b ? 0 : (a < b ? -1 : 1)));
    }
    if (std::holds_alternative<float>(lc.value) && std::holds_alternative<float>(rc.value)) {
        const auto a = std::get<float>(lc.value);
        const auto b = std::get<float>(rc.value);
        if (std::isnan(a) || std::isnan(b)) return std::nullopt;
        return IrConst::makeBool(evalOrder(a == b ? 0 : (a < b ? -1 : 1)));
    }
    if (std::holds_alternative<bool>(lc.value) && std::holds_alternative<bool>(rc.value) &&
        (op == IrBinaryOp::Equal || op == IrBinaryOp::NotEqual)) {
        const bool eq = std::get<bool>(lc.value) == std::get<bool>(rc.value);
        return IrConst::makeBool(op == IrBinaryOp::Equal ? eq : !eq);
    }
    if (std::holds_alternative<char16_t>(lc.value) && std::holds_alternative<char16_t>(rc.value)) {
        const auto a = std::get<char16_t>(lc.value);
        const auto b = std::get<char16_t>(rc.value);
        return IrConst::makeBool(evalOrder(a == b ? 0 : (a < b ? -1 : 1)));
    }
    if (std::holds_alternative<std::u16string>(lc.value) && std::holds_alternative<std::u16string>(rc.value)) {
        const int ord = std::get<std::u16string>(lc.value).compare(std::get<std::u16string>(rc.value));
        return IrConst::makeBool(evalOrder(ord));
    }
    return std::nullopt;
}

std::optional<IrConst> tryFoldConvert(const IrConst& src, IrType dstType)
{
    if (src.type.sameStorage(dstType)) {
        IrConst out = src;
        out.type = dstType;
        return out;
    }
    if (dstType.isSignedInt() && dstType.intBitWidth() <= 64) {
        if (const auto* i = std::get_if<std::int64_t>(&src.value)) {
            if (!fitsSignedRange(*i, dstType.intBitWidth())) return std::nullopt;
            return IrConst::makeSigned(*i, dstType.kind, dstType.isIntAlias, false);
        }
        if (const auto* u = std::get_if<std::uint64_t>(&src.value)) {
            if (*u > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return std::nullopt;
            const auto s = static_cast<std::int64_t>(*u);
            if (!fitsSignedRange(s, dstType.intBitWidth())) return std::nullopt;
            return IrConst::makeSigned(s, dstType.kind, dstType.isIntAlias, false);
        }
    }
    if (dstType.isUnsignedInt() && dstType.intBitWidth() <= 64) {
        if (const auto* u = std::get_if<std::uint64_t>(&src.value)) {
            if (!fitsUnsignedRange(*u, dstType.intBitWidth())) return std::nullopt;
            return IrConst::makeUnsigned(*u, dstType.kind);
        }
        if (const auto* i = std::get_if<std::int64_t>(&src.value)) {
            if (*i < 0) return std::nullopt;
            const auto u = static_cast<std::uint64_t>(*i);
            if (!fitsUnsignedRange(u, dstType.intBitWidth())) return std::nullopt;
            return IrConst::makeUnsigned(u, dstType.kind);
        }
    }
    if (dstType.kind == TypeKind::F64) {
        if (const auto* i = std::get_if<std::int64_t>(&src.value)) return IrConst::makeF64(static_cast<double>(*i));
        if (const auto* u = std::get_if<std::uint64_t>(&src.value)) return IrConst::makeF64(static_cast<double>(*u));
        if (const auto* f = std::get_if<float>(&src.value)) return IrConst::makeF64(static_cast<double>(*f));
    }
    if (dstType.kind == TypeKind::F32) {
        if (const auto* i = std::get_if<std::int64_t>(&src.value)) {
            const float r = static_cast<float>(*i);
            if (std::isfinite(r)) return IrConst::makeF32(r);
        }
        if (const auto* u = std::get_if<std::uint64_t>(&src.value)) {
            const float r = static_cast<float>(*u);
            if (std::isfinite(r)) return IrConst::makeF32(r);
        }
        if (const auto* d = std::get_if<double>(&src.value)) {
            const float r = static_cast<float>(*d);
            if (std::isfinite(r)) return IrConst::makeF32(r);
        }
    }
    return std::nullopt;
}

class IrPass {
public:
    virtual ~IrPass() = default;
    virtual bool run(IrFunction& fn, IrOptStats& stats) = 0;
};

// Pass 1: Constant Folding
class ConstantFoldingPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            for (auto& inst : bb.insts) {
                if (inst.op == IrInstOp::Binary && inst.args.size() == 2 &&
                    inst.args[0].isConst() && inst.args[1].isConst()) {
                    if (auto folded = tryFoldBinary(inst.binaryOp, inst.args[0].constant, inst.args[1].constant, inst.resultType)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(std::move(*folded))};
                        inst.isTyped = true;
                        ++stats.constantsFolded;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::Compare && inst.args.size() == 2 &&
                           inst.args[0].isConst() && inst.args[1].isConst()) {
                    if (auto folded = tryFoldCompare(inst.binaryOp, inst.args[0].constant, inst.args[1].constant)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(std::move(*folded))};
                        inst.isTyped = true;
                        ++stats.constantsFolded;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::Unary && inst.args.size() == 1 && inst.args[0].isConst()) {
                    const auto& c = inst.args[0].constant;
                    if (inst.unaryOp == IrUnaryOp::LogicalNot && std::holds_alternative<bool>(c.value)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(IrConst::makeBool(!std::get<bool>(c.value)))};
                        ++stats.constantsFolded;
                        changed = true;
                    } else if (inst.unaryOp == IrUnaryOp::Negate && inst.resultType.isSignedInt() &&
                               inst.resultType.intBitWidth() <= 64 && std::holds_alternative<std::int64_t>(c.value)) {
                        const std::int64_t v = std::get<std::int64_t>(c.value);
                        if (v != std::numeric_limits<std::int64_t>::min() && fitsSignedRange(-v, inst.resultType.intBitWidth())) {
                            inst.op = IrInstOp::Assign;
                            inst.args = {IrOperand::makeConst(IrConst::makeSigned(-v, inst.resultType.kind, inst.resultType.isIntAlias))};
                            ++stats.constantsFolded;
                            changed = true;
                        }
                    } else if (inst.unaryOp == IrUnaryOp::Negate && std::holds_alternative<double>(c.value)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(IrConst::makeF64(-std::get<double>(c.value)))};
                        ++stats.constantsFolded;
                        changed = true;
                    } else if (inst.unaryOp == IrUnaryOp::Negate && std::holds_alternative<float>(c.value)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(IrConst::makeF32(-std::get<float>(c.value)))};
                        ++stats.constantsFolded;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::StringConcat && inst.args.size() == 2 &&
                           inst.args[0].isConst() && inst.args[1].isConst()) {
                    const auto& l = inst.args[0].constant.value;
                    const auto& r = inst.args[1].constant.value;
                    if ((std::holds_alternative<std::u16string>(l) || std::holds_alternative<char16_t>(l)) &&
                        (std::holds_alternative<std::u16string>(r) || std::holds_alternative<char16_t>(r))) {
                        std::u16string s;
                        if (const auto* ls = std::get_if<std::u16string>(&l)) s = *ls;
                        else s.push_back(std::get<char16_t>(l));
                        if (const auto* rs = std::get_if<std::u16string>(&r)) s += *rs;
                        else s.push_back(std::get<char16_t>(r));
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(IrConst::makeString(std::move(s)))};
                        ++stats.constantsFolded;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::Convert && inst.args.size() == 1 && inst.args[0].isConst() &&
                           !inst.resultType.isAny()) {
                    if (auto folded = tryFoldConvert(inst.args[0].constant, inst.resultType)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {IrOperand::makeConst(std::move(*folded))};
                        inst.isTyped = true;
                        ++stats.constantsFolded;
                        changed = true;
                    }
                }
            }
        }
        return changed;
    }
};

// Pass 2: Local Constant Propagation (per basic block; Rift locals have no aliasing!)
class ConstantPropagationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            std::unordered_map<LocalId, IrConst> known;
            for (auto& inst : bb.insts) {
                // Replace read operands with known constants (except destination/mutated args).
                const bool skipArg0 = inst.op == IrInstOp::EnsureInit ||
                                      inst.op == IrInstOp::ArraySet ||
                                      inst.op == IrInstOp::ArrayAppend ||
                                      inst.op == IrInstOp::LoopSetLimit ||
                                      inst.op == IrInstOp::LoopAddSkip ||
                                      inst.op == IrInstOp::LoopIncIter ||
                                      inst.op == IrInstOp::ArrayGet;
                const bool skipArg1 = inst.op == IrInstOp::LoopSetLimit;
                for (std::size_t ai = 0; ai < inst.args.size(); ++ai) {
                    if ((ai == 0 && skipArg0) || (ai == 1 && skipArg1)) continue;
                    if (inst.op == IrInstOp::TypeBuiltin && inst.flag) continue; // inspectVar
                    auto& arg = inst.args[ai];
                    if (arg.isLocal()) {
                        if (auto it = known.find(arg.local); it != known.end()) {
                            arg = IrOperand::makeConst(it->second);
                            ++stats.constantsPropagated;
                            changed = true;
                        }
                    }
                }

                // Update known map for mutated locals.
                if (inst.op == IrInstOp::LoopSetLimit && inst.args.size() >= 2) {
                    if (inst.args[0].isLocal()) known.erase(inst.args[0].local);
                    if (inst.args[1].isLocal()) known.erase(inst.args[1].local);
                } else if (inst.op == IrInstOp::LoopAddSkip || inst.op == IrInstOp::LoopIncIter) {
                    if (!inst.args.empty() && inst.args[0].isLocal()) known.erase(inst.args[0].local);
                } else if (inst.op == IrInstOp::ArraySet || inst.op == IrInstOp::ArrayAppend) {
                    if (!inst.args.empty() && inst.args[0].isLocal()) known.erase(inst.args[0].local);
                }

                if (inst.dst != kInvalidLocal) {
                    if (inst.op == IrInstOp::Assign && inst.args.size() == 1 && inst.args[0].isConst() &&
                        !fn.locals[inst.dst].type.isAny() &&
                        !fn.locals[inst.dst].trackInit &&
                        fn.locals[inst.dst].type.sameStorage(inst.args[0].constant.type)) {
                        known[inst.dst] = inst.args[0].constant;
                    } else {
                        known.erase(inst.dst);
                    }
                }
            }
            if (bb.term.kind == IrTerminator::Kind::Branch && bb.term.value.isLocal()) {
                if (auto it = known.find(bb.term.value.local); it != known.end()) {
                    bb.term.value = IrOperand::makeConst(it->second);
                    ++stats.constantsPropagated;
                    changed = true;
                }
            } else if (bb.term.kind == IrTerminator::Kind::Return && bb.term.value.isLocal()) {
                if (auto it = known.find(bb.term.value.local); it != known.end()) {
                    if (fn.returnType.sameStorage(it->second.type)) {
                        bb.term.value = IrOperand::makeConst(it->second);
                        ++stats.constantsPropagated;
                        changed = true;
                    }
                }
            }
        }
        return changed;
    }
};

// Pass 3: Basic Arithmetic Simplification (strictly semantics-preserving)
class ArithmeticSimplificationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            for (auto& inst : bb.insts) {
                if (inst.op == IrInstOp::Binary && inst.args.size() == 2 && inst.resultType.isInteger()) {
                    const auto& l = inst.args[0];
                    const auto& r = inst.args[1];
                    const auto op = inst.binaryOp;
                    const bool sameInt = l.isLocal() && fn.locals[l.local].type.sameStorage(inst.resultType);
                    const bool sameIntR = r.isLocal() && fn.locals[r.local].type.sameStorage(inst.resultType);
                    if ((op == IrBinaryOp::Add && isIntZero(r) && sameInt) ||
                        (op == IrBinaryOp::Subtract && isIntZero(r) && sameInt) ||
                        (op == IrBinaryOp::Multiply && isIntOne(r) && sameInt) ||
                        (op == IrBinaryOp::Divide && isIntOne(r) && sameInt)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {l};
                        ++stats.arithSimplified;
                        changed = true;
                    } else if ((op == IrBinaryOp::Add && isIntZero(l) && sameIntR) ||
                               (op == IrBinaryOp::Multiply && isIntOne(l) && sameIntR)) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {r};
                        ++stats.arithSimplified;
                        changed = true;
                    } else if (op == IrBinaryOp::Subtract && l.isLocal() && r.isLocal() && l.local == r.local &&
                               inst.resultType.intBitWidth() <= 64) {
                        inst.op = IrInstOp::Assign;
                        IrConst zero = inst.resultType.isSignedInt()
                            ? IrConst::makeSigned(0, inst.resultType.kind, inst.resultType.isIntAlias)
                            : IrConst::makeUnsigned(0, inst.resultType.kind);
                        inst.args = {IrOperand::makeConst(zero)};
                        ++stats.arithSimplified;
                        changed = true;
                    } else if (op == IrBinaryOp::Multiply && (isIntZero(r) || isIntZero(l)) &&
                               inst.resultType.intBitWidth() <= 64) {
                        inst.op = IrInstOp::Assign;
                        IrConst zero = inst.resultType.isSignedInt()
                            ? IrConst::makeSigned(0, inst.resultType.kind, inst.resultType.isIntAlias)
                            : IrConst::makeUnsigned(0, inst.resultType.kind);
                        inst.args = {IrOperand::makeConst(zero)};
                        ++stats.arithSimplified;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::Compare && inst.args.size() == 2) {
                    const auto& l = inst.args[0];
                    const auto& r = inst.args[1];
                    if (l.isLocal() && r.isLocal() && l.local == r.local) {
                        const IrType t = fn.locals[l.local].type;
                        if (t.isInteger() || t.isBool() || t.isChar() || t.isString()) {
                            if (inst.binaryOp == IrBinaryOp::Equal || inst.binaryOp == IrBinaryOp::LessEqual ||
                                inst.binaryOp == IrBinaryOp::GreaterEqual) {
                                inst.op = IrInstOp::Assign;
                                inst.args = {IrOperand::makeConst(IrConst::makeBool(true))};
                                ++stats.arithSimplified;
                                changed = true;
                            } else if (inst.binaryOp == IrBinaryOp::NotEqual || inst.binaryOp == IrBinaryOp::Less ||
                                       inst.binaryOp == IrBinaryOp::Greater) {
                                inst.op = IrInstOp::Assign;
                                inst.args = {IrOperand::makeConst(IrConst::makeBool(false))};
                                ++stats.arithSimplified;
                                changed = true;
                            }
                        }
                    } else if (inst.binaryOp == IrBinaryOp::Equal && r.isConst() &&
                               r.constant.type.isBool() && std::get<bool>(r.constant.value) &&
                               l.isLocal() && fn.locals[l.local].type.isBool()) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {l};
                        ++stats.arithSimplified;
                        changed = true;
                    } else if (inst.binaryOp == IrBinaryOp::NotEqual && r.isConst() &&
                               r.constant.type.isBool() && !std::get<bool>(r.constant.value) &&
                               l.isLocal() && fn.locals[l.local].type.isBool()) {
                        inst.op = IrInstOp::Assign;
                        inst.args = {l};
                        ++stats.arithSimplified;
                        changed = true;
                    }
                }
            }
        }
        return changed;
    }
};

// Pass 4: Redundant Conversion / Validation Elimination
class RedundantConversionEliminationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            for (auto& inst : bb.insts) {
                if (inst.op == IrInstOp::Convert && inst.args.size() == 1 && !inst.flag) {
                    const IrType srcType = inst.args[0].isLocal()
                        ? fn.locals[inst.args[0].local].type
                        : inst.args[0].constant.type;
                    if (!inst.resultType.isAny() && srcType.sameStorage(inst.resultType)) {
                        inst.op = IrInstOp::Assign;
                        inst.isTyped = true;
                        ++stats.conversionsEliminated;
                        changed = true;
                    }
                } else if (inst.op == IrInstOp::Validate && inst.auxLocal == kInvalidLocal &&
                           inst.args.size() == 1 && inst.args[0].isLocal()) {
                    const IrType srcType = fn.locals[inst.args[0].local].type;
                    if (!srcType.isAny() && srcType.riftName() == inst.auxText) {
                        inst.op = IrInstOp::Assign;
                        inst.isTyped = true;
                        ++stats.conversionsEliminated;
                        changed = true;
                    }
                }
            }
        }
        return changed;
    }
};

// Pass 5: Redundant Temporary Elimination (single-block copy forwarding for pure temps)
class RedundantTempEliminationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            // Count uses and defs across the whole function for safe temp folding.
            for (std::size_t i = 0; i + 1 < bb.insts.size(); ++i) {
                auto& cur = bb.insts[i];
                auto& next = bb.insts[i + 1];
                // Fold: _t = op(...); user = _t;  -->  user = op(...);
                // (Only if _t is a temp and has no other uses in the block/function.)
                if (cur.dst != kInvalidLocal && fn.locals[cur.dst].isTemp &&
                    !fn.locals[cur.dst].trackInit &&
                    next.op == IrInstOp::Assign && next.args.size() == 1 &&
                    next.args[0].isLocal() && next.args[0].local == cur.dst &&
                    next.dst != kInvalidLocal &&
                    fn.locals[next.dst].type.sameStorage(fn.locals[cur.dst].type) &&
                    !fn.locals[next.dst].isTemp) {
                    const LocalId tmpId = cur.dst;
                    bool usedElsewhere = false;
                    // Check if tmpId is read anywhere else in the function.
                    for (const auto& b2 : fn.blocks) {
                        for (std::size_t j = 0; j < b2.insts.size(); ++j) {
                            if (b2.id == bb.id && j == i + 1) continue;
                            for (const auto& a : b2.insts[j].args) {
                                if (a.isLocal() && a.local == tmpId) { usedElsewhere = true; break; }
                            }
                            if (b2.insts[j].auxLocal == tmpId) usedElsewhere = true;
                            if (usedElsewhere) break;
                        }
                        if (b2.term.value.isLocal() && b2.term.value.local == tmpId) usedElsewhere = true;
                        if (usedElsewhere) break;
                    }
                    if (!usedElsewhere) {
                        cur.dst = next.dst;
                        bb.insts.erase(bb.insts.begin() + static_cast<std::ptrdiff_t>(i + 1));
                        ++stats.tempsEliminated;
                        changed = true;
                    }
                }
            }

            // Also forward trivial copy: _t = x; ... use(_t) ...
            std::unordered_map<LocalId, LocalId> aliases;
            for (auto& inst : bb.insts) {
                const bool skipArg0 = inst.op == IrInstOp::EnsureInit ||
                                      inst.op == IrInstOp::ArraySet ||
                                      inst.op == IrInstOp::ArrayAppend ||
                                      inst.op == IrInstOp::LoopSetLimit ||
                                      inst.op == IrInstOp::LoopAddSkip ||
                                      inst.op == IrInstOp::LoopIncIter;
                for (std::size_t ai = 0; ai < inst.args.size(); ++ai) {
                    if (ai == 0 && skipArg0) continue;
                    if (inst.op == IrInstOp::TypeBuiltin && inst.flag) continue;
                    auto& arg = inst.args[ai];
                    if (arg.isLocal()) {
                        if (auto it = aliases.find(arg.local); it != aliases.end()) {
                            arg.local = it->second;
                            ++stats.tempsEliminated;
                            changed = true;
                        }
                    }
                }
                if (inst.dst != kInvalidLocal) {
                    // Invalidate any alias pointing TO inst.dst or FROM inst.dst.
                    for (auto it = aliases.begin(); it != aliases.end(); ) {
                        if (it->first == inst.dst || it->second == inst.dst) it = aliases.erase(it);
                        else ++it;
                    }
                    if (inst.op == IrInstOp::Assign && inst.args.size() == 1 && inst.args[0].isLocal() &&
                        fn.locals[inst.dst].isTemp && !fn.locals[inst.dst].trackInit &&
                        fn.locals[inst.dst].type.sameStorage(fn.locals[inst.args[0].local].type) &&
                        !fn.locals[inst.args[0].local].type.isArray()) {
                        // Avoid aliasing COW arrays across mutations that detach.
                        aliases[inst.dst] = inst.args[0].local;
                    }
                }
            }
            if (bb.term.kind == IrTerminator::Kind::Branch && bb.term.value.isLocal()) {
                if (auto it = aliases.find(bb.term.value.local); it != aliases.end()) {
                    bb.term.value.local = it->second;
                    ++stats.tempsEliminated;
                    changed = true;
                }
            } else if (bb.term.kind == IrTerminator::Kind::Return && bb.term.value.isLocal()) {
                if (auto it = aliases.find(bb.term.value.local); it != aliases.end()) {
                    bb.term.value.local = it->second;
                    ++stats.tempsEliminated;
                    changed = true;
                }
            }
        }
        return changed;
    }
};

// Pass 6: Branch Simplification & Trivial Jump Threading
class BranchSimplificationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        for (auto& bb : fn.blocks) {
            if (bb.term.kind == IrTerminator::Kind::Branch) {
                if (bb.term.target == bb.term.falseTarget) {
                    bb.term.kind = IrTerminator::Kind::Jump;
                    bb.term.value = IrOperand::none();
                    bb.term.falseTarget = kInvalidBlock;
                    ++stats.branchesSimplified;
                    changed = true;
                } else if (bb.term.value.isConst() && std::holds_alternative<bool>(bb.term.value.constant.value)) {
                    const bool taken = std::get<bool>(bb.term.value.constant.value);
                    bb.term.kind = IrTerminator::Kind::Jump;
                    bb.term.target = taken ? bb.term.target : bb.term.falseTarget;
                    bb.term.value = IrOperand::none();
                    bb.term.falseTarget = kInvalidBlock;
                    ++stats.branchesSimplified;
                    changed = true;
                }
            }
        }

        // Thread jumps through empty jump-only blocks.
        auto resolveTarget = [&](BlockId id) -> BlockId {
            std::size_t steps = 0;
            while (id < fn.blocks.size() && steps < fn.blocks.size()) {
                const auto& tgt = fn.blocks[id];
                if (tgt.insts.empty() && tgt.term.kind == IrTerminator::Kind::Jump && tgt.term.target != id) {
                    id = tgt.term.target;
                    ++steps;
                } else {
                    break;
                }
            }
            return id;
        };

        for (auto& bb : fn.blocks) {
            if (bb.term.kind == IrTerminator::Kind::Jump) {
                const BlockId next = resolveTarget(bb.term.target);
                if (next != bb.term.target) {
                    bb.term.target = next;
                    ++stats.branchesSimplified;
                    changed = true;
                }
            } else if (bb.term.kind == IrTerminator::Kind::Branch) {
                const BlockId nt = resolveTarget(bb.term.target);
                const BlockId nf = resolveTarget(bb.term.falseTarget);
                if (nt != bb.term.target || nf != bb.term.falseTarget) {
                    bb.term.target = nt;
                    bb.term.falseTarget = nf;
                    ++stats.branchesSimplified;
                    changed = true;
                }
            }
        }
        return changed;
    }
};

// Pass 7: Unreachable Basic Block Elimination
class UnreachableBlockEliminationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        if (fn.blocks.empty()) return false;
        std::vector<bool> reachable(fn.blocks.size(), false);
        std::queue<BlockId> q;
        reachable[0] = true;
        q.push(0);
        while (!q.empty()) {
            const BlockId id = q.front();
            q.pop();
            const auto& term = fn.blocks[id].term;
            if (term.kind == IrTerminator::Kind::Jump && term.target < fn.blocks.size() && !reachable[term.target]) {
                reachable[term.target] = true;
                q.push(term.target);
            } else if (term.kind == IrTerminator::Kind::Branch) {
                if (term.target < fn.blocks.size() && !reachable[term.target]) {
                    reachable[term.target] = true;
                    q.push(term.target);
                }
                if (term.falseTarget < fn.blocks.size() && !reachable[term.falseTarget]) {
                    reachable[term.falseTarget] = true;
                    q.push(term.falseTarget);
                }
            }
        }

        std::vector<BlockId> remap(fn.blocks.size(), kInvalidBlock);
        std::size_t keptCount = 0;
        std::size_t removed = 0;
        for (std::size_t i = 0; i < fn.blocks.size(); ++i) {
            if (reachable[i]) {
                remap[i] = static_cast<BlockId>(keptCount++);
            } else {
                ++removed;
            }
        }
        if (removed == 0) return false;
        std::vector<IrBlock> kept;
        kept.reserve(keptCount);
        for (std::size_t i = 0; i < fn.blocks.size(); ++i) {
            if (reachable[i]) {
                kept.push_back(std::move(fn.blocks[i]));
                kept.back().id = remap[i];
            }
        }
        for (auto& bb : kept) {
            if (bb.term.kind == IrTerminator::Kind::Jump) {
                bb.term.target = remap[bb.term.target];
            } else if (bb.term.kind == IrTerminator::Kind::Branch) {
                bb.term.target = remap[bb.term.target];
                bb.term.falseTarget = remap[bb.term.falseTarget];
            }
        }
        fn.blocks = std::move(kept);
        stats.blocksRemoved += removed;
        return true;
    }
};

// Pass 7b: Merge linear single-predecessor blocks (enables cross-block folding & branch elimination)
class MergeBlocksPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        computeCfg(fn);
        bool mergedAny = true;
        while (mergedAny) {
            mergedAny = false;
            for (std::size_t i = 0; i < fn.blocks.size(); ++i) {
                auto& bb = fn.blocks[i];
                if (bb.term.kind != IrTerminator::Kind::Jump) continue;
                const BlockId tgtId = bb.term.target;
                if (tgtId == bb.id || tgtId == 0 || tgtId >= fn.blocks.size()) continue;
                auto& tgt = fn.blocks[tgtId];
                if (tgt.preds.size() != 1 || tgt.preds[0] != bb.id) continue;

                // Append tgt's instructions and adopt its terminator.
                bb.insts.insert(bb.insts.end(),
                                std::make_move_iterator(tgt.insts.begin()),
                                std::make_move_iterator(tgt.insts.end()));
                tgt.insts.clear();
                bb.term = std::move(tgt.term);
                tgt.term = IrTerminator{}; // Unreachable; UnreachableBlockEliminationPass removes it.
                ++stats.branchesSimplified;
                changed = true;
                mergedAny = true;
                computeCfg(fn);
                break;
            }
        }
        return changed;
    }
};

// Pass 8: Dead Code Elimination (unused pure instructions + redundant SetSourcePos)
class DeadCodeEliminationPass : public IrPass {
public:
    bool run(IrFunction& fn, IrOptStats& stats) override
    {
        bool changed = false;
        std::vector<bool> used(fn.locals.size(), false);
        for (const auto& bb : fn.blocks) {
            for (const auto& inst : bb.insts) {
                for (const auto& arg : inst.args) {
                    if (arg.isLocal()) used[arg.local] = true;
                }
                if (inst.auxLocal != kInvalidLocal) used[inst.auxLocal] = true;
                if (inst.op == IrInstOp::SetInitialized && inst.dst != kInvalidLocal) used[inst.dst] = true;
                if (inst.op == IrInstOp::SetUninitialized && inst.dst != kInvalidLocal) used[inst.dst] = true;
            }
            if (bb.term.value.isLocal()) used[bb.term.value.local] = true;
        }

        for (auto& bb : fn.blocks) {
            std::vector<IrInst> kept;
            kept.reserve(bb.insts.size());
            for (std::size_t i = 0; i < bb.insts.size(); ++i) {
                auto& inst = bb.insts[i];
                if (inst.op == IrInstOp::SetSourcePos) {
                    // Drop immediately overwritten SetSourcePos.
                    if (i + 1 < bb.insts.size() && bb.insts[i + 1].op == IrInstOp::SetSourcePos) {
                        ++stats.deadInstsRemoved;
                        changed = true;
                        continue;
                    }
                    // Drop trailing SetSourcePos before non-throwing jump/return.
                    if (i + 1 == bb.insts.size() &&
                        (bb.term.kind == IrTerminator::Kind::Jump ||
                         (bb.term.kind == IrTerminator::Kind::Return && !bb.term.value.isLocal()))) {
                        ++stats.deadInstsRemoved;
                        changed = true;
                        continue;
                    }
                }
                if (inst.dst != kInvalidLocal && !used[inst.dst] && isPureNonTrapping(inst, fn)) {
                    ++stats.deadInstsRemoved;
                    changed = true;
                    continue;
                }
                if (inst.op == IrInstOp::ResetSlot && inst.dst != kInvalidLocal && !used[inst.dst]) {
                    ++stats.deadInstsRemoved;
                    changed = true;
                    continue;
                }
                kept.push_back(std::move(inst));
            }
            bb.insts = std::move(kept);
        }
        return changed;
    }
};

} // namespace

IrOptStats optimizeIr(IrProgram& program)
{
    IrOptStats stats;
    ConstantFoldingPass foldPass;
    ConstantPropagationPass propPass;
    ArithmeticSimplificationPass arithPass;
    RedundantConversionEliminationPass convPass;
    RedundantTempEliminationPass tempPass;
    BranchSimplificationPass branchPass;
    UnreachableBlockEliminationPass reachPass;
    MergeBlocksPass mergePass;
    DeadCodeEliminationPass dcePass;

    IrPass* passes[] = {
        &propPass,
        &foldPass,
        &arithPass,
        &convPass,
        &tempPass,
        &branchPass,
        &mergePass,
        &reachPass,
        &dcePass
    };

    for (auto& fn : program.functions) {
        constexpr int kMaxIterations = 4;
        for (int iter = 0; iter < kMaxIterations; ++iter) {
            bool changed = false;
            for (IrPass* pass : passes) {
                changed |= pass->run(fn, stats);
            }
            if (!changed) break;
        }
        computeCfg(fn);
    }
    return stats;
}

} // namespace rift::ir
