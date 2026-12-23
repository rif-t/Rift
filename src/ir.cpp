#include "ir.h"

#include <algorithm>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace rift::ir {

IrType parseRiftType(std::string_view typeName)
{
    if (typeName.empty() || typeName == "void") return {TypeKind::Void, 0, false};
    if (typeName == "array") return {TypeKind::UntypedArray, 0, false};
    if (typeName == "any") return {TypeKind::Any, 0, false};
    if (typeName == "type") return {TypeKind::TypeName, 0, false};

    std::uint8_t depth = 0;
    while (typeName.ends_with("[]")) {
        ++depth;
        typeName.remove_suffix(2);
    }

    TypeKind base = TypeKind::Any;
    bool intAlias = false;
    if (typeName == "bool") base = TypeKind::Bool;
    else if (typeName == "int") { base = TypeKind::I32; intAlias = true; }
    else if (typeName == "int8") base = TypeKind::I8;
    else if (typeName == "int16") base = TypeKind::I16;
    else if (typeName == "int32") base = TypeKind::I32;
    else if (typeName == "int64") base = TypeKind::I64;
    else if (typeName == "int128") base = TypeKind::I128;
    else if (typeName == "uint" || typeName == "uint32") base = TypeKind::U32;
    else if (typeName == "uint8") base = TypeKind::U8;
    else if (typeName == "uint16") base = TypeKind::U16;
    else if (typeName == "uint64") base = TypeKind::U64;
    else if (typeName == "uint128") base = TypeKind::U128;
    else if (typeName == "float") base = TypeKind::F32;
    else if (typeName == "double") base = TypeKind::F64;
    else if (typeName == "decimal") base = TypeKind::Decimal;
    else if (typeName == "char") base = TypeKind::Char;
    else if (typeName == "string") base = TypeKind::String;
    else if (typeName == "any" || typeName == "array") {
        // Nested untyped/any arrays fall back to RuntimeValue so element types stay dynamic.
        return {TypeKind::Any, 0, false};
    } else {
        return {TypeKind::Any, 0, false};
    }
    return {base, depth, intAlias};
}

bool isStandardRiftType(std::string_view typeName)
{
    while (typeName.ends_with("[]")) typeName.remove_suffix(2);
    return typeName == "bool" || typeName == "char" || typeName == "string" ||
           typeName == "int" || typeName == "int8" || typeName == "int16" || typeName == "int32" ||
           typeName == "int64" || typeName == "int128" || typeName == "uint" ||
           typeName == "uint8" || typeName == "uint16" || typeName == "uint32" ||
           typeName == "uint64" || typeName == "uint128" ||
           typeName == "float" || typeName == "double" || typeName == "decimal";
}

namespace {
std::string scalarRiftName(TypeKind kind, bool isIntAlias)
{
    switch (kind) {
    case TypeKind::Void: return "void";
    case TypeKind::Bool: return "bool";
    case TypeKind::I8: return "int8";
    case TypeKind::I16: return "int16";
    case TypeKind::I32: return isIntAlias ? "int" : "int32";
    case TypeKind::I64: return "int64";
    case TypeKind::I128: return "int128";
    case TypeKind::U8: return "uint8";
    case TypeKind::U16: return "uint16";
    case TypeKind::U32: return "uint32";
    case TypeKind::U64: return "uint64";
    case TypeKind::U128: return "uint128";
    case TypeKind::F32: return "float";
    case TypeKind::F64: return "double";
    case TypeKind::Decimal: return "decimal";
    case TypeKind::Char: return "char";
    case TypeKind::String: return "string";
    case TypeKind::TypeName: return "type";
    case TypeKind::UntypedArray: return "array";
    case TypeKind::Any: return "any";
    }
    return "any";
}

std::string scalarCppType(TypeKind kind)
{
    switch (kind) {
    case TypeKind::Void: return "void";
    case TypeKind::Bool: return "bool";
    case TypeKind::I8: return "std::int8_t";
    case TypeKind::I16: return "std::int16_t";
    case TypeKind::I32: return "std::int32_t";
    case TypeKind::I64: return "std::int64_t";
    case TypeKind::I128: return "rift::NativeI128";
    case TypeKind::U8: return "std::uint8_t";
    case TypeKind::U16: return "std::uint16_t";
    case TypeKind::U32: return "std::uint32_t";
    case TypeKind::U64: return "std::uint64_t";
    case TypeKind::U128: return "rift::UInt128";
    case TypeKind::F32: return "float";
    case TypeKind::F64: return "double";
    case TypeKind::Decimal: return "rift::Decimal";
    case TypeKind::Char: return "char16_t";
    case TypeKind::String: return "std::u16string";
    case TypeKind::TypeName:
    case TypeKind::UntypedArray:
    case TypeKind::Any:
        return "rift::RuntimeValue";
    }
    return "rift::RuntimeValue";
}

const char* binaryOpName(IrBinaryOp op)
{
    switch (op) {
    case IrBinaryOp::Add: return "+";
    case IrBinaryOp::Subtract: return "-";
    case IrBinaryOp::Multiply: return "*";
    case IrBinaryOp::Divide: return "/";
    case IrBinaryOp::Remainder: return "%";
    case IrBinaryOp::Power: return "^";
    case IrBinaryOp::Equal: return "==";
    case IrBinaryOp::NotEqual: return "!=";
    case IrBinaryOp::Less: return "<";
    case IrBinaryOp::LessEqual: return "<=";
    case IrBinaryOp::Greater: return ">";
    case IrBinaryOp::GreaterEqual: return ">=";
    case IrBinaryOp::LogicalAnd: return "&&";
    case IrBinaryOp::LogicalOr: return "||";
    }
    return "?";
}

const char* instOpName(IrInstOp op)
{
    switch (op) {
    case IrInstOp::Assign: return "assign";
    case IrInstOp::SetUninitialized: return "set_uninit";
    case IrInstOp::SetInitialized: return "set_init";
    case IrInstOp::EnsureInit: return "ensure_init";
    case IrInstOp::ResetSlot: return "reset_slot";
    case IrInstOp::InferType: return "infer_type";
    case IrInstOp::Validate: return "validate";
    case IrInstOp::Convert: return "convert";
    case IrInstOp::Binary: return "binary";
    case IrInstOp::Unary: return "unary";
    case IrInstOp::Compare: return "compare";
    case IrInstOp::StringConcat: return "strcat";
    case IrInstOp::DynamicBinary: return "dyn_binary";
    case IrInstOp::DynamicUnary: return "dyn_unary";
    case IrInstOp::DynamicCompare: return "dyn_compare";
    case IrInstOp::Call: return "call";
    case IrInstOp::TypeBuiltin: return "type_builtin";
    case IrInstOp::Print: return "print";
    case IrInstOp::ArrayNew: return "array_new";
    case IrInstOp::ArrayGet: return "array_get";
    case IrInstOp::ArraySet: return "array_set";
    case IrInstOp::ArrayAppend: return "array_append";
    case IrInstOp::ArrayLength: return "array_len";
    case IrInstOp::LoopCheckLimit: return "loop_check_limit";
    case IrInstOp::LoopGetLimit: return "loop_get_limit";
    case IrInstOp::LoopSetLimit: return "loop_set_limit";
    case IrInstOp::LoopAddSkip: return "loop_add_skip";
    case IrInstOp::LoopIncIter: return "loop_inc_iter";
    case IrInstOp::SetSourcePos: return "pos";
    case IrInstOp::RuntimeError: return "runtime_error";
    }
    return "unknown";
}

std::string formatConst(const IrConst& c)
{
    if (std::holds_alternative<std::monostate>(c.value)) return "undef";
    if (const auto* b = std::get_if<bool>(&c.value)) return *b ? "true" : "false";
    if (const auto* i = std::get_if<std::int64_t>(&c.value)) return std::to_string(*i) + ":" + c.type.riftName();
    if (const auto* u = std::get_if<std::uint64_t>(&c.value)) return std::to_string(*u) + ":" + c.type.riftName();
    if (const auto* i128 = std::get_if<NativeI128>(&c.value)) {
        const UInt128 m = i128->magnitude();
        return (i128->isNegative() && m != UInt128{} ? "-" : "") + m.toString() + ":int128";
    }
    if (const auto* u128 = std::get_if<UInt128>(&c.value)) return u128->toString() + ":uint128";
    if (const auto* f = std::get_if<float>(&c.value)) return std::to_string(*f) + "f";
    if (const auto* d = std::get_if<double>(&c.value)) return std::to_string(*d) + "d";
    if (const auto* dec = std::get_if<Decimal>(&c.value)) return dec->toString() + "m";
    if (const auto* ch = std::get_if<char16_t>(&c.value)) return "'" + std::to_string(static_cast<unsigned>(*ch)) + "'";
    if (const auto* s = std::get_if<std::u16string>(&c.value)) return "u\"<" + std::to_string(s->size()) + " chars>\"";
    if (const auto* t = std::get_if<std::string>(&c.value)) return "type(" + *t + ")";
    return "?";
}

std::string formatOperand(const IrOperand& op)
{
    if (op.isNone()) return "_";
    if (op.isLocal()) return "%" + std::to_string(op.local);
    return formatConst(op.constant);
}

} // namespace

std::string IrType::riftName() const
{
    if (kind == TypeKind::UntypedArray) return "array";
    std::string name = scalarRiftName(kind, isIntAlias);
    for (std::uint8_t i = 0; i < arrayDepth; ++i) name += "[]";
    return name;
}

std::string IrType::elementRiftName() const
{
    if (arrayDepth == 0) return "any";
    return elementType().riftName();
}

std::string IrType::cppTypeName() const
{
    if (!isTypedArray() && arrayDepth > 0) return "rift::RuntimeValue";
    std::string name = scalarCppType(kind);
    for (std::uint8_t i = 0; i < arrayDepth; ++i) {
        name = "CowArray<" + name + ">";
    }
    return name;
}

bool IrConst::equals(const IrConst& other) const
{
    if (!type.sameStorage(other.type) || value.index() != other.value.index()) return false;
    if (std::holds_alternative<std::monostate>(value)) return true;
    if (const auto* a = std::get_if<bool>(&value)) return *a == std::get<bool>(other.value);
    if (const auto* a = std::get_if<std::int64_t>(&value)) return *a == std::get<std::int64_t>(other.value);
    if (const auto* a = std::get_if<std::uint64_t>(&value)) return *a == std::get<std::uint64_t>(other.value);
    if (const auto* a = std::get_if<NativeI128>(&value)) return *a == std::get<NativeI128>(other.value);
    if (const auto* a = std::get_if<UInt128>(&value)) return *a == std::get<UInt128>(other.value);
    if (const auto* a = std::get_if<float>(&value)) return *a == std::get<float>(other.value);
    if (const auto* a = std::get_if<double>(&value)) return *a == std::get<double>(other.value);
    if (const auto* a = std::get_if<Decimal>(&value)) return a->compare(std::get<Decimal>(other.value)) == 0;
    if (const auto* a = std::get_if<char16_t>(&value)) return *a == std::get<char16_t>(other.value);
    if (const auto* a = std::get_if<std::u16string>(&value)) return *a == std::get<std::u16string>(other.value);
    if (const auto* a = std::get_if<std::string>(&value)) return *a == std::get<std::string>(other.value);
    return false;
}

void computeCfg(IrFunction& fn)
{
    for (auto& bb : fn.blocks) {
        bb.preds.clear();
        bb.succs.clear();
    }
    const auto addEdge = [&](BlockId from, BlockId to) {
        if (to >= fn.blocks.size()) return;
        auto& succs = fn.blocks[from].succs;
        if (std::find(succs.begin(), succs.end(), to) == succs.end()) succs.push_back(to);
        auto& preds = fn.blocks[to].preds;
        if (std::find(preds.begin(), preds.end(), from) == preds.end()) preds.push_back(from);
    };
    for (const auto& bb : fn.blocks) {
        switch (bb.term.kind) {
        case IrTerminator::Kind::Jump:
            addEdge(bb.id, bb.term.target);
            break;
        case IrTerminator::Kind::Branch:
            addEdge(bb.id, bb.term.target);
            addEdge(bb.id, bb.term.falseTarget);
            break;
        case IrTerminator::Kind::Return:
        case IrTerminator::Kind::Throw:
        case IrTerminator::Kind::Unreachable:
            break;
        }
    }
}

void computeCfg(IrProgram& program)
{
    for (auto& fn : program.functions) computeCfg(fn);
}

void validateIr(const IrProgram& program)
{
    if (program.mainFunc >= program.functions.size()) {
        throw std::runtime_error("IR validation failed: invalid mainFunc index");
    }
    for (const auto& fn : program.functions) {
        if (fn.blocks.empty()) {
            throw std::runtime_error("IR validation failed: function '" + fn.name + "' has no basic blocks");
        }
        const auto checkLocal = [&](LocalId id, const char* ctx) {
            if (id >= fn.locals.size()) {
                throw std::runtime_error("IR validation failed in '" + fn.name + "': invalid local id in " + ctx);
            }
        };
        const auto checkOperand = [&](const IrOperand& op, const char* ctx) {
            if (op.isLocal()) checkLocal(op.local, ctx);
        };
        const auto checkBlock = [&](BlockId id, const char* ctx) {
            if (id >= fn.blocks.size()) {
                throw std::runtime_error("IR validation failed in '" + fn.name + "': invalid block id in " + ctx);
            }
        };
        for (LocalId p : fn.params) checkLocal(p, "params");
        for (std::size_t bi = 0; bi < fn.blocks.size(); ++bi) {
            const auto& bb = fn.blocks[bi];
            if (bb.id != bi) {
                throw std::runtime_error("IR validation failed in '" + fn.name + "': block id mismatch");
            }
            for (const auto& inst : bb.insts) {
                if (inst.dst != kInvalidLocal) checkLocal(inst.dst, instOpName(inst.op));
                if (inst.auxLocal != kInvalidLocal) checkLocal(inst.auxLocal, instOpName(inst.op));
                if (inst.op == IrInstOp::Call && inst.callee >= program.functions.size()) {
                    throw std::runtime_error("IR validation failed in '" + fn.name + "': invalid callee id");
                }
                for (const auto& arg : inst.args) checkOperand(arg, instOpName(inst.op));
            }
            switch (bb.term.kind) {
            case IrTerminator::Kind::Jump:
                checkBlock(bb.term.target, "jump");
                break;
            case IrTerminator::Kind::Branch:
                checkOperand(bb.term.value, "branch condition");
                checkBlock(bb.term.target, "branch true");
                checkBlock(bb.term.falseTarget, "branch false");
                break;
            case IrTerminator::Kind::Return:
                if (!bb.term.value.isNone()) checkOperand(bb.term.value, "return");
                break;
            case IrTerminator::Kind::Throw:
            case IrTerminator::Kind::Unreachable:
                break;
            }
        }
    }
}

std::string dumpIr(const IrProgram& program)
{
    std::ostringstream oss;
    for (const auto& fn : program.functions) {
        oss << "func @" << fn.id << " " << fn.name << "(";
        for (std::size_t i = 0; i < fn.params.size(); ++i) {
            if (i) oss << ", ";
            const auto& loc = fn.locals[fn.params[i]];
            oss << "%" << loc.id << ": " << loc.type.riftName();
        }
        oss << ") -> " << fn.returnType.riftName() << " {\n";
        for (const auto& loc : fn.locals) {
            if (loc.isParam) continue;
            oss << "  local %" << loc.id << " (" << loc.name << "): " << loc.type.riftName();
            if (loc.isConst) oss << " [const]";
            if (loc.trackInit) oss << " [track_init]";
            if (loc.isDynamicAuto) oss << " [dyn_auto]";
            if (loc.isLoopState) oss << " [loop]";
            oss << "\n";
        }
        for (const auto& bb : fn.blocks) {
            oss << "B" << bb.id << ":\n";
            for (const auto& inst : bb.insts) {
                oss << "    ";
                if (inst.dst != kInvalidLocal) oss << "%" << inst.dst << " = ";
                oss << instOpName(inst.op);
                if (!inst.isTyped) oss << "[dyn]";
                if (inst.op == IrInstOp::Binary || inst.op == IrInstOp::Compare ||
                    inst.op == IrInstOp::DynamicBinary || inst.op == IrInstOp::DynamicCompare) {
                    oss << "(" << binaryOpName(inst.binaryOp) << ")";
                } else if (inst.op == IrInstOp::Unary || inst.op == IrInstOp::DynamicUnary) {
                    oss << "(" << (inst.unaryOp == IrUnaryOp::LogicalNot ? "!" : "-") << ")";
                } else if (inst.op == IrInstOp::Call) {
                    oss << " @" << inst.callee;
                }
                for (const auto& arg : inst.args) {
                    oss << " " << formatOperand(arg);
                }
                if (!inst.text.empty()) oss << " \"" << inst.text << "\"";
                if (!inst.auxText.empty()) oss << " <" << inst.auxText << ">";
                oss << "\n";
            }
            oss << "    ";
            switch (bb.term.kind) {
            case IrTerminator::Kind::Jump:
                oss << "jmp B" << bb.term.target << "\n";
                break;
            case IrTerminator::Kind::Branch:
                oss << "br " << formatOperand(bb.term.value) << " ? B" << bb.term.target << " : B" << bb.term.falseTarget << "\n";
                break;
            case IrTerminator::Kind::Return:
                oss << "ret";
                if (!bb.term.value.isNone()) oss << " " << formatOperand(bb.term.value);
                oss << "\n";
                break;
            case IrTerminator::Kind::Throw:
                oss << "throw \"" << bb.term.text << "\"\n";
                break;
            case IrTerminator::Kind::Unreachable:
                oss << "unreachable\n";
                break;
            }
        }
        oss << "}\n\n";
    }
    return oss.str();
}

IrStats computeIrStats(const IrProgram& program)
{
    IrStats stats;
    stats.functionCount = program.functions.size();
    for (const auto& fn : program.functions) {
        stats.blockCount += fn.blocks.size();
        for (const auto& bb : fn.blocks) {
            for (const auto& inst : bb.insts) {
                ++stats.instructionCount;
                if (inst.op == IrInstOp::DynamicBinary || inst.op == IrInstOp::DynamicUnary ||
                    inst.op == IrInstOp::DynamicCompare) {
                    ++stats.dynamicOpCount;
                } else if (!inst.isTyped) {
                    ++stats.dynamicOpCount;
                } else if (inst.op == IrInstOp::Binary || inst.op == IrInstOp::Unary ||
                           inst.op == IrInstOp::Compare || inst.op == IrInstOp::StringConcat ||
                           inst.op == IrInstOp::ArrayGet || inst.op == IrInstOp::ArraySet ||
                           inst.op == IrInstOp::ArrayAppend || inst.op == IrInstOp::ArrayLength) {
                    ++stats.typedOpCount;
                }
                if (inst.op == IrInstOp::Validate) ++stats.validateCount;
                if (inst.op == IrInstOp::Convert) ++stats.convertCount;
            }
        }
    }
    return stats;
}

} // namespace rift::ir
