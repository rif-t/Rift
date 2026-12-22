#include "compiler.h"
#include "builtin_utils.h"
#include "operator_utils.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace rift {
namespace {

enum class NativeType : std::uint8_t {
    Void,
    Bool,
    I32,
    I64,
    F32,
    F64,
    Char,
    String,
    I32Array,
    I64Array,
    F64Array,
    Any
};

bool isTypedArray(NativeType type)
{
    return type == NativeType::I32Array || type == NativeType::I64Array || type == NativeType::F64Array;
}

NativeType elementTypeOf(NativeType arrayType)
{
    switch (arrayType) {
    case NativeType::I32Array: return NativeType::I32;
    case NativeType::I64Array: return NativeType::I64;
    case NativeType::F64Array: return NativeType::F64;
    default: return NativeType::Any;
    }
}

NativeType nativeTypeFor(std::string_view type)
{
    if (type.empty() || type == "void") return NativeType::Void;
    if (type == "bool") return NativeType::Bool;
    if (type == "int" || type == "int32") return NativeType::I32;
    if (type == "int64") return NativeType::I64;
    if (type == "float") return NativeType::F32;
    if (type == "double") return NativeType::F64;
    if (type == "char") return NativeType::Char;
    if (type == "string") return NativeType::String;
    if (type == "int[]" || type == "int32[]") return NativeType::I32Array;
    if (type == "int64[]") return NativeType::I64Array;
    if (type == "double[]") return NativeType::F64Array;
    return NativeType::Any;
}

const char* cppTypeName(NativeType type)
{
    switch (type) {
    case NativeType::Void: return "void";
    case NativeType::Bool: return "bool";
    case NativeType::I32: return "std::int32_t";
    case NativeType::I64: return "std::int64_t";
    case NativeType::F32: return "float";
    case NativeType::F64: return "double";
    case NativeType::Char: return "char16_t";
    case NativeType::String: return "std::u16string";
    case NativeType::I32Array: return "CowArray<std::int32_t>";
    case NativeType::I64Array: return "CowArray<std::int64_t>";
    case NativeType::F64Array: return "CowArray<double>";
    case NativeType::Any: return "rift::RuntimeValue";
    }
    return "rift::RuntimeValue";
}

std::string defaultValueExpr(NativeType type)
{
    switch (type) {
    case NativeType::Bool: return "false";
    case NativeType::I32: return "0";
    case NativeType::I64: return "0";
    case NativeType::F32: return "0.0f";
    case NativeType::F64: return "0.0";
    case NativeType::Char: return "char16_t{0}";
    case NativeType::String: return "std::u16string{}";
    case NativeType::I32Array: return "CowArray<std::int32_t>{}";
    case NativeType::I64Array: return "CowArray<std::int64_t>{}";
    case NativeType::F64Array: return "CowArray<double>{}";
    case NativeType::Any: return "std::monostate{}";
    case NativeType::Void: return "";
    }
    return "std::monostate{}";
}

std::string escapeCppString(std::string_view input)
{
    std::string out = "\"";
    for (unsigned char c : input) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20 || c >= 0x7f) {
                static constexpr char hex[] = "0123456789abcdef";
                out += "\\x";
                out.push_back(hex[(c >> 4) & 0xf]);
                out.push_back(hex[c & 0xf]);
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out += "\"";
    return out;
}

std::string escapeCppU16String(const std::u16string& input)
{
    std::ostringstream oss;
    oss << "std::u16string{";
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (i) oss << ',';
        oss << "char16_t{" << static_cast<unsigned>(input[i]) << '}';
    }
    oss << '}';
    return oss.str();
}

std::string formatFloatLiteral(float value)
{
    std::ostringstream oss;
    oss << std::setprecision(std::numeric_limits<float>::max_digits10) << value;
    std::string text = oss.str();
    if (text.find('.') == std::string::npos && text.find('e') == std::string::npos && text.find('E') == std::string::npos)
        text += ".0";
    text += 'f';
    return text;
}

std::string formatDoubleLiteral(double value)
{
    std::ostringstream oss;
    oss << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    std::string text = oss.str();
    if (text.find('.') == std::string::npos && text.find('e') == std::string::npos && text.find('E') == std::string::npos)
        text += ".0";
    return text;
}

const char* operatorEnumExpr(Operator op)
{
    switch (op) {
    case Operator::Assign: return "rift::Operator::Assign";
    case Operator::Add: return "rift::Operator::Add";
    case Operator::Subtract: return "rift::Operator::Subtract";
    case Operator::Multiply: return "rift::Operator::Multiply";
    case Operator::Divide: return "rift::Operator::Divide";
    case Operator::Remainder: return "rift::Operator::Remainder";
    case Operator::Power: return "rift::Operator::Power";
    case Operator::Equal: return "rift::Operator::Equal";
    case Operator::NotEqual: return "rift::Operator::NotEqual";
    case Operator::Less: return "rift::Operator::Less";
    case Operator::LessEqual: return "rift::Operator::LessEqual";
    case Operator::Greater: return "rift::Operator::Greater";
    case Operator::GreaterEqual: return "rift::Operator::GreaterEqual";
    case Operator::LogicalAnd: return "rift::Operator::LogicalAnd";
    case Operator::LogicalOr: return "rift::Operator::LogicalOr";
    case Operator::LogicalNot: return "rift::Operator::LogicalNot";
    case Operator::None: return "rift::Operator::None";
    }
    return "rift::Operator::None";
}

std::string fastCallEnumExpr(FastCall call)
{
    switch (call) {
    case FastCall::SizeOf: return "rift::FastCall::SizeOf";
    case FastCall::Sizeof: return "rift::FastCall::Sizeof";
    case FastCall::MaxValue: return "rift::FastCall::MaxValue";
    case FastCall::MinValue: return "rift::FastCall::MinValue";
    case FastCall::ToString: return "rift::FastCall::ToString";
    case FastCall::TypeOf: return "rift::FastCall::TypeOf";
    case FastCall::Typeof: return "rift::FastCall::Typeof";
    case FastCall::IsInteger: return "rift::FastCall::IsInteger";
    case FastCall::IsNumeric: return "rift::FastCall::IsNumeric";
    case FastCall::IsBool: return "rift::FastCall::IsBool";
    case FastCall::ToInt: return "rift::FastCall::ToInt";
    case FastCall::ToUint: return "rift::FastCall::ToUint";
    case FastCall::ToFloat: return "rift::FastCall::ToFloat";
    case FastCall::ToDouble: return "rift::FastCall::ToDouble";
    case FastCall::ToDecimal: return "rift::FastCall::ToDecimal";
    case FastCall::ToInt8: return "rift::FastCall::ToInt8";
    case FastCall::ToInt16: return "rift::FastCall::ToInt16";
    case FastCall::ToInt32: return "rift::FastCall::ToInt32";
    case FastCall::ToInt64: return "rift::FastCall::ToInt64";
    case FastCall::ToInt128: return "rift::FastCall::ToInt128";
    case FastCall::ToUInt8: return "rift::FastCall::ToUInt8";
    case FastCall::ToUInt16: return "rift::FastCall::ToUInt16";
    case FastCall::ToUInt32: return "rift::FastCall::ToUInt32";
    case FastCall::ToUInt64: return "rift::FastCall::ToUInt64";
    case FastCall::ToUInt128: return "rift::FastCall::ToUInt128";
    default: return "rift::FastCall::None";
    }
}

bool exprUsesLoopControl(const Expression* expr)
{
    if (!expr) return false;
    const FastCall fc = fastCallOf(*expr);
    if (isLoopMember(fc) || fc == FastCall::LoopSkip || fc == FastCall::LoopBreakIf) return true;
    if (expr->type == Expression::Type::Identifier || expr->type == Expression::Type::Member) {
        const std::string& n = expr->name;
        if (n.ends_with(".iteration") || n.ends_with(".limit") ||
            n.ends_with(".break") || n.ends_with(".continue") || n.ends_with(".restart"))
            return true;
    }
    if (expr->type == Expression::Type::Call &&
        (expr->name.ends_with(".skip") || expr->name.ends_with(".break_if")))
        return true;
    if (exprUsesLoopControl(expr->left.get()) || exprUsesLoopControl(expr->right.get()) || exprUsesLoopControl(expr->third.get()))
        return true;
    for (const auto& arg : expr->arguments) if (exprUsesLoopControl(arg.get())) return true;
    for (const auto& idx : expr->indices) if (exprUsesLoopControl(idx.get())) return true;
    return false;
}

bool stmtUsesLoopControl(const Statement& stmt);

bool stmtsUseLoopControl(const std::vector<Statement>& stmts)
{
    for (const auto& s : stmts) if (stmtUsesLoopControl(s)) return true;
    return false;
}

bool stmtUsesLoopControl(const Statement& stmt)
{
    if (!stmt.loopName.empty()) return true;
    if (stmt.type == Statement::Type::Break) return true;
    if (stmt.type == Statement::Type::Assignment && stmt.name.ends_with(".limit")) return true;
    if (stmt.variable) {
        for (const auto& v : stmt.variable->values) if (exprUsesLoopControl(v.get())) return true;
    }
    if (exprUsesLoopControl(stmt.expression.get())) return true;
    for (const auto& idx : stmt.indices) if (exprUsesLoopControl(idx.get())) return true;
    for (const auto& arg : stmt.arguments) if (exprUsesLoopControl(arg.get())) return true;
    for (const auto& br : stmt.branches) {
        if (exprUsesLoopControl(br.condition.get()) || stmtsUseLoopControl(br.statements)) return true;
    }
    if (stmtsUseLoopControl(stmt.elseStatements)) return true;
    if (stmtsUseLoopControl(stmt.initializer)) return true;
    if (stmtsUseLoopControl(stmt.post)) return true;
    if (stmtsUseLoopControl(stmt.loopStatements)) return true;
    if (stmtsUseLoopControl(stmt.loopElseStatements)) return true;
    return false;
}

bool isSimpleLoop(const Statement& stmt)
{
    return stmt.loopName.empty() &&
        stmt.loopElseStatements.empty() &&
        !exprUsesLoopControl(stmt.expression.get()) &&
        !stmtsUseLoopControl(stmt.initializer) &&
        !stmtsUseLoopControl(stmt.post) &&
        !stmtsUseLoopControl(stmt.loopStatements);
}

struct TypedExpr {
    std::string code;
    NativeType type = NativeType::Any;
};

struct VarInfo {
    std::string cppName;
    std::string riftType;       // declared/static rift type; empty if dynamic auto
    std::string typeVarName;    // non-empty if dynamic auto stores runtime type string
    NativeType nativeType = NativeType::Any;
    bool isConst = false;
    bool trackInit = false;     // true if native scalar declared without initializer
    std::string initVarName;
};

class CodeGenerator {
public:
    CodeGenerator(const Program& program, const AnalysisResult& analysis)
        : program_(program), analysis_(analysis)
    {
        for (std::size_t i = 0; i < program_.functions.size(); ++i) {
            funcIndices_[&program_.functions[i]] = i;
            funcNames_[program_.functions[i].name] = i;
        }
    }

    std::string generate()
    {
        out_ << "#include <rift/native_runtime.h>\n";
        out_ << "#include <cmath>\n";
        out_ << "#include <cstdint>\n";
        out_ << "#include <exception>\n";
        out_ << "#include <iostream>\n";
        out_ << "#include <limits>\n";
        out_ << "#include <string>\n";
        out_ << "#include <utility>\n";
        out_ << "#include <vector>\n\n";
        out_ << "namespace rift_gen {\n";
        out_ << "using namespace rift::native;\n\n";

        // Forward declarations
        for (std::size_t i = 0; i < program_.functions.size(); ++i) {
            emitSignature(i);
            out_ << ";\n";
        }
        out_ << "\n";

        // Definitions
        for (std::size_t i = 0; i < program_.functions.size(); ++i) {
            emitFunction(i);
        }

        out_ << "} // namespace rift_gen\n\n";

        const auto mainIt = funcNames_.find("main");
        out_ << "int main() {\n";
        out_ << "    try {\n";
        if (mainIt != funcNames_.end()) {
            out_ << "        rift_gen::rf_fn_" << mainIt->second << "();\n";
        }
        out_ << "    } catch (const std::exception& e) {\n";
        out_ << "        std::cerr << \"Error: \" << e.what() << '\\n';\n";
        out_ << "        return 1;\n";
        out_ << "    }\n";
        out_ << "    return 0;\n";
        out_ << "}\n";
        return out_.str();
    }

private:
    const Program& program_;
    const AnalysisResult& analysis_;
    std::ostringstream out_;
    std::unordered_map<const Function*, std::size_t> funcIndices_;
    std::unordered_map<std::string, std::size_t> funcNames_;
    std::vector<std::unordered_map<std::string, VarInfo>> scopes_;
    std::size_t nextVar_ = 0;
    std::size_t nextTmp_ = 0;
    std::size_t indent_ = 0;
    const Function* currentFunc_ = nullptr;
    NativeType currentReturnType_ = NativeType::Void;
    bool currentFuncUsesLoops_ = false;
    std::size_t lastLine_ = 1;
    std::size_t lastCol_ = 1;

    std::string ind() const { return std::string(indent_ * 4, ' '); }
    std::string freshVar() { return "v" + std::to_string(nextVar_++); }
    std::string freshTmp() { return "_t" + std::to_string(nextTmp_++); }

    std::string resolvedTypeOf(const Expression& expr) const
    {
        const auto it = analysis_.expressions.find(&expr);
        return it == analysis_.expressions.end() ? std::string{} : it->second.resolvedType;
    }

    const VarInfo* lookupVar(const std::string& name) const
    {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            const auto found = it->find(name);
            if (found != it->end()) return &found->second;
        }
        return nullptr;
    }

    void emitSignature(std::size_t index)
    {
        const auto& fn = program_.functions[index];
        const NativeType retType = nativeTypeFor(fn.returnType);
        out_ << cppTypeName(retType) << " rf_fn_" << index << '(';
        for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
            if (i) out_ << ", ";
            const NativeType pt = nativeTypeFor(fn.parameters[i].second);
            if (pt == NativeType::String || pt == NativeType::Any || isTypedArray(pt))
                out_ << "const " << cppTypeName(pt) << "& p" << i;
            else
                out_ << cppTypeName(pt) << " p" << i;
        }
        out_ << ')';
    }

    void emitFunction(std::size_t index)
    {
        const auto& fn = program_.functions[index];
        currentFunc_ = &fn;
        currentReturnType_ = nativeTypeFor(fn.returnType);
        currentFuncUsesLoops_ = stmtsUseLoopControl(fn.statements);
        nextVar_ = 0;
        nextTmp_ = 0;
        scopes_.clear();
        scopes_.emplace_back();
        lastLine_ = 1;
        lastCol_ = 1;

        emitSignature(index);
        out_ << " {\n";
        indent_ = 1;
        out_ << ind() << "std::size_t _el = 1, _ec = 1;\n";
        if (currentFuncUsesLoops_) {
            out_ << ind() << "std::vector<LoopState> _loops;\n";
        }
        out_ << ind() << "try {\n";
        indent_ = 2;

        // Bind parameters into local variables so mutations / const / typeof work identically.
        for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
            const auto& [pname, ptype] = fn.parameters[i];
            const NativeType nt = nativeTypeFor(ptype);
            VarInfo info;
            info.cppName = freshVar();
            info.riftType = ptype;
            info.nativeType = nt;
            info.isConst = false;
            if (nt == NativeType::Any) {
                out_ << ind() << cppTypeName(nt) << ' ' << info.cppName
                     << " = validate(p" << i << ", " << escapeCppString(ptype) << ", " << escapeCppString(pname) << ");\n";
            } else {
                out_ << ind() << cppTypeName(nt) << ' ' << info.cppName << " = p" << i << ";\n";
            }
            scopes_.back()[pname] = std::move(info);
        }

        emitStatements(fn.statements);

        if (currentReturnType_ != NativeType::Void) {
            out_ << ind() << "throw std::runtime_error("
                 << escapeCppString("Function '" + fn.name + "' completed without returning a value") << ");\n";
        }

        indent_ = 1;
        out_ << ind() << "} catch (const std::runtime_error& _e) {\n";
        out_ << ind() << "    throwAt(_el, _ec, _e.what());\n";
        out_ << ind() << "}\n";
        indent_ = 0;
        out_ << "}\n\n";
        scopes_.clear();
        currentFunc_ = nullptr;
    }

    void updatePos(const SourceSpan& span)
    {
        if (span.start.line == 0) return;
        if (span.start.line != lastLine_ || span.start.column != lastCol_) {
            lastLine_ = span.start.line;
            lastCol_ = span.start.column;
            out_ << ind() << "_el = " << lastLine_ << "; _ec = " << lastCol_ << ";\n";
        }
    }

    std::string emitAsType(const TypedExpr& expr, NativeType target, std::string_view riftType, const std::string& nameForError)
    {
        if (target == NativeType::Any) {
            if (expr.type == NativeType::Any) {
                if (riftType == "any" || riftType.empty()) return expr.code;
                return "validate(" + expr.code + ", " + escapeCppString(riftType) + ", " + escapeCppString(nameForError) + ")";
            }
            const std::string boxed = "boxVal(" + expr.code + ")";
            if (riftType == "any" || riftType.empty()) return boxed;
            return "validate(" + boxed + ", " + escapeCppString(riftType) + ", " + escapeCppString(nameForError) + ")";
        }
        if (expr.type == target) return expr.code;
        if (expr.type == NativeType::Void) {
            return "([&]() -> " + std::string(cppTypeName(target)) + " { throw std::runtime_error(" +
                escapeCppString("Expected a value for '" + nameForError + "'") + "); }())";
        }
        const std::string boxed = expr.type == NativeType::Any ? expr.code : "boxVal(" + expr.code + ")";
        const std::string errName = escapeCppString(nameForError);
        switch (target) {
        case NativeType::I32: return "unboxI32(" + boxed + ", " + errName + ")";
        case NativeType::I64: return "unboxI64(" + boxed + ", " + errName + ")";
        case NativeType::F32: return "unboxF32(" + boxed + ", " + errName + ")";
        case NativeType::F64: return "unboxF64(" + boxed + ", " + errName + ")";
        case NativeType::Bool: return "unboxBool(" + boxed + ", " + errName + ")";
        case NativeType::Char: return "unboxChar(" + boxed + ", " + errName + ")";
        case NativeType::String: return "unboxString(" + boxed + ", " + errName + ")";
        case NativeType::I32Array: return "unboxArrayI32(" + boxed + ", " + errName + ")";
        case NativeType::I64Array: return "unboxArrayI64(" + boxed + ", " + errName + ")";
        case NativeType::F64Array: return "unboxArrayF64(" + boxed + ", " + errName + ")";
        case NativeType::Void:
        case NativeType::Any:
            return boxed;
        }
        return boxed;
    }

    std::string emitBoxed(const TypedExpr& expr)
    {
        if (expr.type == NativeType::Any) return expr.code;
        if (expr.type == NativeType::Void) return "(" + expr.code + ", rift::RuntimeValue{std::monostate{}})";
        return "boxVal(" + expr.code + ")";
    }

    std::string emitBool(const Expression& expr)
    {
        const TypedExpr te = emitExpr(expr);
        if (te.type == NativeType::Bool) return te.code;
        return "requireBool(" + emitBoxed(te) + ", \"condition\")";
    }

    std::string emitBoolCtx(const Expression& expr, const char* context)
    {
        const TypedExpr te = emitExpr(expr);
        if (te.type == NativeType::Bool) return te.code;
        return "requireBool(" + emitBoxed(te) + ", " + escapeCppString(context) + ")";
    }

    void emitStatements(const std::vector<Statement>& statements)
    {
        for (const auto& stmt : statements) {
            emitStatement(stmt);
        }
    }

    void emitStatement(const Statement& stmt)
    {
        switch (stmt.type) {
        case Statement::Type::VariableDeclaration: {
            const auto& decl = *stmt.variable;
            for (std::size_t i = 0; i < decl.names.size(); ++i) {
                const auto& name = decl.names[i];
                VarInfo info;
                info.cppName = freshVar();
                info.isConst = decl.isConst;
                if (decl.values.empty()) {
                    info.riftType = decl.type;
                    info.nativeType = nativeTypeFor(decl.type);
                    if (info.nativeType == NativeType::Void) info.nativeType = NativeType::Any;
                    if (info.nativeType != NativeType::Any) {
                        info.trackInit = true;
                        info.initVarName = "_in_" + info.cppName;
                        out_ << ind() << cppTypeName(info.nativeType) << ' ' << info.cppName << " = " << defaultValueExpr(info.nativeType) << ";\n";
                        out_ << ind() << "bool " << info.initVarName << " = false;\n";
                    } else {
                        out_ << ind() << "rift::RuntimeValue " << info.cppName << " = std::monostate{};\n";
                    }
                } else {
                    const auto& valExpr = *decl.values[i];
                    updatePos(valExpr.source);
                    const std::string resolved = resolvedTypeOf(valExpr);
                    const bool isAuto = decl.type == "auto";
                    const bool dynamicAuto = isAuto && (resolved.empty() || resolved == "any" || resolved == "void" || resolved == "type");
                    const std::string staticType = isAuto ? resolved : decl.type;
                    info.riftType = dynamicAuto ? std::string{} : staticType;
                    info.nativeType = dynamicAuto ? NativeType::Any : nativeTypeFor(staticType);
                    if (info.nativeType == NativeType::Void) info.nativeType = NativeType::Any;

                    const TypedExpr init = emitExpr(valExpr);
                    if (dynamicAuto) {
                        info.typeVarName = "_ty_" + info.cppName;
                        out_ << ind() << "rift::RuntimeValue " << info.cppName << " = " << emitBoxed(init) << ";\n";
                        out_ << ind() << "std::string " << info.typeVarName << " = inferType(" << info.cppName << ");\n";
                        out_ << ind() << info.cppName << " = validate(" << info.cppName << ", " << info.typeVarName << ", " << escapeCppString(name) << ");\n";
                    } else if (isTypedArray(info.nativeType) && valExpr.type == Expression::Type::Array) {
                        const NativeType elemNt = elementTypeOf(info.nativeType);
                        const std::string elemRift = info.nativeType == NativeType::I32Array ? "int32"
                            : (info.nativeType == NativeType::I64Array ? "int64" : "double");
                        out_ << ind() << cppTypeName(info.nativeType) << ' ' << info.cppName << "(std::vector<" << cppTypeName(elemNt) << ">{";
                        for (std::size_t k = 0; k < valExpr.arguments.size(); ++k) {
                            if (k) out_ << ", ";
                            const TypedExpr elem = emitExpr(*valExpr.arguments[k]);
                            out_ << emitAsType(elem, elemNt, elemRift, "array element");
                        }
                        out_ << "});\n";
                    } else {
                        out_ << ind() << cppTypeName(info.nativeType) << ' ' << info.cppName
                             << " = " << emitAsType(init, info.nativeType, staticType, name) << ";\n";
                    }
                }
                scopes_.back()[name] = std::move(info);
            }
            return;
        }
        case Statement::Type::Assignment: {
            const Operator op = operationOf(stmt);
            if (stmt.name.ends_with(".limit")) {
                updatePos(stmt.expression->source);
                const std::string target = stmt.name.substr(0, stmt.name.size() - 6);
                const TypedExpr val = emitExpr(*stmt.expression);
                out_ << ind() << "setLoopLimit(_loops, " << escapeCppString(target) << ", " << emitBoxed(val) << ");\n";
                return;
            }
            const VarInfo* var = lookupVar(stmt.name);
            if (!var) {
                out_ << ind() << "throw std::runtime_error(" << escapeCppString("Undefined variable: " + stmt.name) << ");\n";
                return;
            }
            if (var->isConst) {
                out_ << ind() << "throw std::runtime_error(" << escapeCppString("Cannot assign to const variable: " + stmt.name) << ");\n";
                return;
            }
            if (!stmt.indices.empty()) {
                updatePos(stmt.indices[0]->source);
                if (isTypedArray(var->nativeType) && stmt.indices.size() == 1) {
                    const TypedExpr idx = emitExpr(*stmt.indices[0]);
                    updatePos(stmt.expression->source);
                    const TypedExpr assigned = emitExpr(*stmt.expression);
                    const NativeType elemNt = elementTypeOf(var->nativeType);
                    const std::string elemRift = var->nativeType == NativeType::I32Array ? "int32"
                        : (var->nativeType == NativeType::I64Array ? "int64" : "double");
                    const std::string valCode = emitAsType(assigned, elemNt, elemRift, "array element");
                    if (idx.type == NativeType::I32 || idx.type == NativeType::I64) {
                        out_ << ind() << var->cppName << ".setSigned(" << idx.code << ", " << valCode << ");\n";
                    } else {
                        out_ << ind() << var->cppName << ".set(toLoopCount(" << emitBoxed(idx) << ", \"Array index\"), " << valCode << ");\n";
                    }
                    return;
                }
                if (stmt.indices.size() == 1) {
                    const TypedExpr idx = emitExpr(*stmt.indices[0]);
                    updatePos(stmt.expression->source);
                    const TypedExpr assigned = emitExpr(*stmt.expression);
                    out_ << ind() << "indexSet1(" << var->cppName << ", " << emitBoxed(idx) << ", " << emitBoxed(assigned) << ");\n";
                    return;
                }
                const std::string idxVec = freshTmp();
                out_ << ind() << "std::vector<rift::RuntimeValue> " << idxVec << ";\n";
                out_ << ind() << idxVec << ".reserve(" << stmt.indices.size() << ");\n";
                for (const auto& idxExpr : stmt.indices) {
                    const TypedExpr idx = emitExpr(*idxExpr);
                    out_ << ind() << idxVec << ".push_back(" << emitBoxed(idx) << ");\n";
                }
                updatePos(stmt.expression->source);
                const TypedExpr assigned = emitExpr(*stmt.expression);
                out_ << ind() << "indexSet(" << var->cppName << ", " << idxVec << ", " << emitBoxed(assigned) << ");\n";
                return;
            }
            if (stmt.expression) updatePos(stmt.expression->source);
            if (op == Operator::Assign) {
                const TypedExpr rhs = emitExpr(*stmt.expression);
                const std::string typeExpr = var->typeVarName.empty() ? escapeCppString(var->riftType) : var->typeVarName;
                if (var->nativeType == NativeType::Any) {
                    if (var->riftType == "any" && var->typeVarName.empty()) {
                        out_ << ind() << var->cppName << " = " << emitBoxed(rhs) << ";\n";
                    } else {
                        out_ << ind() << var->cppName << " = validate(" << emitBoxed(rhs) << ", " << typeExpr << ", " << escapeCppString(stmt.name) << ");\n";
                    }
                } else {
                    out_ << ind() << var->cppName << " = " << emitAsType(rhs, var->nativeType, var->riftType, stmt.name) << ";\n";
                    if (var->trackInit) out_ << ind() << var->initVarName << " = true;\n";
                }
                return;
            }
            // Compound assignment
            if (var->trackInit) {
                out_ << ind() << "if (!" << var->initVarName << ") throw std::runtime_error("
                     << escapeCppString("Variable used before initialization: " + stmt.name) << ");\n";
            } else if (var->nativeType == NativeType::Any) {
                out_ << ind() << "if (std::holds_alternative<std::monostate>(" << var->cppName << ")) throw std::runtime_error("
                     << escapeCppString("Compound assignment to uninitialized variable: " + stmt.name) << ");\n";
            }
            if (var->nativeType == NativeType::Bool) {
                out_ << ind() << "throw std::runtime_error(\"Boolean variables do not support compound arithmetic assignment\");\n";
                return;
            }
            const bool isUnit = !stmt.expression;
            const TypedExpr rhs = isUnit
                ? TypedExpr{"1", NativeType::I32}
                : emitExpr(*stmt.expression);

            if (var->nativeType == NativeType::I32 && rhs.type == NativeType::I32 &&
                (op == Operator::Add || op == Operator::Subtract || op == Operator::Multiply || op == Operator::Divide || op == Operator::Remainder)) {
                const char* helper = op == Operator::Add ? "addI32" : op == Operator::Subtract ? "subI32" :
                    op == Operator::Multiply ? "mulI32" : op == Operator::Divide ? "divI32" : "modI32";
                out_ << ind() << var->cppName << " = " << helper << '(' << var->cppName << ", " << rhs.code << ");\n";
                return;
            }
            if (var->nativeType == NativeType::I64 && (rhs.type == NativeType::I64 || (isUnit && rhs.type == NativeType::I32)) &&
                (op == Operator::Add || op == Operator::Subtract || op == Operator::Multiply || op == Operator::Divide || op == Operator::Remainder)) {
                const char* helper = op == Operator::Add ? "addI64" : op == Operator::Subtract ? "subI64" :
                    op == Operator::Multiply ? "mulI64" : op == Operator::Divide ? "divI64" : "modI64";
                const std::string rhsCode = rhs.type == NativeType::I64 ? rhs.code : "static_cast<std::int64_t>(" + rhs.code + ")";
                out_ << ind() << var->cppName << " = " << helper << '(' << var->cppName << ", " << rhsCode << ");\n";
                return;
            }
            if (var->nativeType == NativeType::F64 && rhs.type == NativeType::F64 &&
                (op == Operator::Add || op == Operator::Subtract || op == Operator::Multiply || op == Operator::Divide || op == Operator::Remainder || op == Operator::Power)) {
                if (op == Operator::Add) out_ << ind() << var->cppName << " = checkFinite(" << var->cppName << " + " << rhs.code << ");\n";
                else if (op == Operator::Subtract) out_ << ind() << var->cppName << " = checkFinite(" << var->cppName << " - " << rhs.code << ");\n";
                else if (op == Operator::Multiply) out_ << ind() << var->cppName << " = checkFinite(" << var->cppName << " * " << rhs.code << ");\n";
                else if (op == Operator::Divide) out_ << ind() << var->cppName << " = divF64(" << var->cppName << ", " << rhs.code << ");\n";
                else if (op == Operator::Remainder) out_ << ind() << var->cppName << " = modF64(" << var->cppName << ", " << rhs.code << ");\n";
                else out_ << ind() << var->cppName << " = checkFinite(std::pow(" << var->cppName << ", " << rhs.code << "));\n";
                return;
            }
            if (var->nativeType == NativeType::String && op == Operator::Add) {
                if (rhs.type == NativeType::String) {
                    out_ << ind() << var->cppName << " += " << rhs.code << ";\n";
                    return;
                }
                if (rhs.type == NativeType::Char) {
                    out_ << ind() << var->cppName << ".push_back(" << rhs.code << ");\n";
                    return;
                }
            }
            const std::string rhsBoxed = isUnit ? "boxVal(std::int32_t{1})" : emitBoxed(rhs);
            const std::string curBoxed = var->nativeType == NativeType::Any ? var->cppName : "boxVal(" + var->cppName + ")";
            const std::string res = op == Operator::Add
                ? "compoundAddAssign(" + curBoxed + ", " + rhsBoxed + ")"
                : "applyNumeric(" + std::string(operatorEnumExpr(op)) + ", " + curBoxed + ", " + rhsBoxed + ")";
            const std::string typeExpr = var->typeVarName.empty() ? escapeCppString(var->riftType) : var->typeVarName;
            if (var->nativeType == NativeType::Any) {
                out_ << ind() << var->cppName << " = validate(" << res << ", " << typeExpr << ", " << escapeCppString(stmt.name) << ");\n";
            } else {
                out_ << ind() << var->cppName << " = " << emitAsType({res, NativeType::Any}, var->nativeType, var->riftType, stmt.name) << ";\n";
            }
            return;
        }
        case Statement::Type::Print: {
            const std::string tmp = freshTmp();
            out_ << ind() << "{\n";
            ++indent_;
            out_ << ind() << "std::vector<rift::RuntimeValue> " << tmp << ";\n";
            out_ << ind() << tmp << ".reserve(" << stmt.arguments.size() << ");\n";
            for (const auto& arg : stmt.arguments) {
                updatePos(arg->source);
                const TypedExpr te = emitExpr(*arg);
                out_ << ind() << tmp << ".push_back(" << emitBoxed(te) << ");\n";
            }
            out_ << ind() << "printValues(" << (stmt.newline ? "true" : "false") << ", " << tmp << ");\n";
            --indent_;
            out_ << ind() << "}\n";
            return;
        }
        case Statement::Type::If: {
            for (std::size_t i = 0; i < stmt.branches.size(); ++i) {
                const auto& br = stmt.branches[i];
                if (i == 0) {
                    updatePos(br.condition->source);
                    out_ << ind() << "if (" << emitBoolCtx(*br.condition, "if condition") << ") {\n";
                    ++indent_;
                } else {
                    out_ << ind() << "else {\n";
                    ++indent_;
                    updatePos(br.condition->source);
                    out_ << ind() << "if (" << emitBoolCtx(*br.condition, "if condition") << ") {\n";
                    ++indent_;
                }
                scopes_.emplace_back();
                emitStatements(br.statements);
                scopes_.pop_back();
                --indent_;
                out_ << ind() << "}\n";
            }
            if (!stmt.elseStatements.empty()) {
                out_ << ind() << "else {\n";
                ++indent_;
                scopes_.emplace_back();
                emitStatements(stmt.elseStatements);
                scopes_.pop_back();
                --indent_;
                out_ << ind() << "}\n";
            }
            for (std::size_t i = 1; i < stmt.branches.size(); ++i) {
                --indent_;
                out_ << ind() << "}\n";
            }
            return;
        }
        case Statement::Type::For:
        case Statement::Type::While: {
            const bool isFor = stmt.type == Statement::Type::For;
            if (isSimpleLoop(stmt)) {
                out_ << ind() << "{\n";
                ++indent_;
                scopes_.emplace_back();
                if (isFor) emitStatements(stmt.initializer);
                out_ << ind() << "while (";
                if (stmt.expression) {
                    out_ << emitBoolCtx(*stmt.expression, isFor ? "for-loop condition" : "while condition");
                } else {
                    out_ << "true";
                }
                out_ << ") {\n";
                ++indent_;
                scopes_.emplace_back();
                emitStatements(stmt.loopStatements);
                scopes_.pop_back();
                if (isFor) emitStatements(stmt.post);
                --indent_;
                out_ << ind() << "}\n";
                scopes_.pop_back();
                --indent_;
                out_ << ind() << "}\n";
                return;
            }
            // Full loop with LoopState, named break/continue/restart, limit, skip, and else.
            const std::string runElse = freshTmp();
            const std::string completed = freshTmp();
            const std::string restart = freshTmp();
            const std::string broke = freshTmp();
            out_ << ind() << "{\n";
            ++indent_;
            scopes_.emplace_back();
            if (isFor) emitStatements(stmt.initializer);
            out_ << ind() << "bool " << runElse << " = true;\n";
            out_ << ind() << "{\n";
            ++indent_;
            out_ << ind() << "_loops.push_back(LoopState{" << escapeCppString(stmt.loopName) << ", 0, false, 0, 0, " << (isFor ? "true" : "false") << "});\n";
            out_ << ind() << "LoopGuard _lg" << nextTmp_++ << "{_loops};\n";
            out_ << ind() << "bool " << completed << " = false;\n";
            out_ << ind() << "while (true) {\n";
            ++indent_;
            out_ << ind() << "bool " << broke << " = false;\n";
            out_ << ind() << "bool " << restart << " = false;\n";
            out_ << ind() << "bool _cont" << nextTmp_ << " = false;\n";
            const std::string contFlag = "_cont" + std::to_string(nextTmp_++);
            if (stmt.expression) {
                out_ << ind() << "try {\n";
                ++indent_;
                updatePos(stmt.expression->source);
                out_ << ind() << "if (!(" << emitBoolCtx(*stmt.expression, isFor ? "for-loop condition" : "while condition") << ")) { "
                     << completed << " = true; break; }\n";
                --indent_;
                out_ << ind() << "} catch (const FlowSignal& _sig) {\n";
                ++indent_;
                out_ << ind() << "if (!matchesLoopTarget(_loops.back(), _sig.target)) throw;\n";
                out_ << ind() << "if (_sig.kind == FlowKind::Break) { " << broke << " = true; }\n";
                out_ << ind() << "else if (_sig.kind == FlowKind::Restart) { " << restart << " = true; }\n";
                out_ << ind() << "else { " << contFlag << " = true; }\n";
                --indent_;
                out_ << ind() << "}\n";
                out_ << ind() << "if (" << broke << ") break;\n";
                out_ << ind() << "if (" << restart << ") { _loops.back().iterations = 0; _loops.back().hasLimit = false; " << runElse << " = false; continue; }\n";
                out_ << ind() << "if (" << contFlag << ") {\n";
                ++indent_;
                if (isFor) {
                    out_ << ind() << "try {\n";
                    ++indent_;
                    emitStatements(stmt.post);
                    --indent_;
                    out_ << ind() << "} catch (const FlowSignal& _sig) {\n";
                    ++indent_;
                    out_ << ind() << "if (!matchesLoopTarget(_loops.back(), _sig.target)) throw;\n";
                    out_ << ind() << "if (_sig.kind == FlowKind::Break) { " << broke << " = true; }\n";
                    out_ << ind() << "else if (_sig.kind == FlowKind::Restart) { " << restart << " = true; }\n";
                    --indent_;
                    out_ << ind() << "}\n";
                    out_ << ind() << "if (" << broke << ") break;\n";
                    out_ << ind() << "if (" << restart << ") { _loops.back().iterations = 0; _loops.back().hasLimit = false; " << runElse << " = false; }\n";
                }
                out_ << ind() << "continue;\n";
                --indent_;
                out_ << ind() << "}\n";
            }
            out_ << ind() << "if (_loops.back().hasLimit && _loops.back().iterations >= _loops.back().limit) { " << completed << " = true; break; }\n";
            out_ << ind() << "if (_loops.back().skipsRemaining > 0) {\n";
            ++indent_;
            out_ << ind() << "--_loops.back().skipsRemaining;\n";
            if (isFor) {
                out_ << ind() << "try {\n";
                ++indent_;
                emitStatements(stmt.post);
                --indent_;
                out_ << ind() << "} catch (const FlowSignal& _sig) {\n";
                ++indent_;
                out_ << ind() << "if (!matchesLoopTarget(_loops.back(), _sig.target)) throw;\n";
                out_ << ind() << "if (_sig.kind == FlowKind::Break) { " << broke << " = true; }\n";
                out_ << ind() << "else if (_sig.kind == FlowKind::Restart) { " << restart << " = true; }\n";
                --indent_;
                out_ << ind() << "}\n";
                out_ << ind() << "if (" << broke << ") break;\n";
                out_ << ind() << "if (" << restart << ") { _loops.back().iterations = 0; _loops.back().hasLimit = false; " << runElse << " = false; }\n";
            }
            out_ << ind() << "continue;\n";
            --indent_;
            out_ << ind() << "}\n";
            out_ << ind() << "if (_loops.back().iterations == std::numeric_limits<std::uint64_t>::max()) throw std::runtime_error(\"Loop iteration counter overflow\");\n";
            out_ << ind() << "++_loops.back().iterations;\n";
            out_ << ind() << "try {\n";
            ++indent_;
            scopes_.emplace_back();
            emitStatements(stmt.loopStatements);
            scopes_.pop_back();
            --indent_;
            out_ << ind() << "} catch (const FlowSignal& _sig) {\n";
            ++indent_;
            out_ << ind() << "if (!matchesLoopTarget(_loops.back(), _sig.target)) throw;\n";
            out_ << ind() << "if (_sig.kind == FlowKind::Break) { " << broke << " = true; }\n";
            out_ << ind() << "else if (_sig.kind == FlowKind::Restart) { " << restart << " = true; }\n";
            --indent_;
            out_ << ind() << "}\n";
            out_ << ind() << "if (" << broke << ") break;\n";
            out_ << ind() << "if (" << restart << ") { _loops.back().iterations = 0; _loops.back().hasLimit = false; " << runElse << " = false; continue; }\n";
            if (isFor) {
                out_ << ind() << "try {\n";
                ++indent_;
                emitStatements(stmt.post);
                --indent_;
                out_ << ind() << "} catch (const FlowSignal& _sig) {\n";
                ++indent_;
                out_ << ind() << "if (!matchesLoopTarget(_loops.back(), _sig.target)) throw;\n";
                out_ << ind() << "if (_sig.kind == FlowKind::Break) { " << broke << " = true; }\n";
                out_ << ind() << "else if (_sig.kind == FlowKind::Restart) { " << restart << " = true; }\n";
                --indent_;
                out_ << ind() << "}\n";
                out_ << ind() << "if (" << broke << ") break;\n";
                out_ << ind() << "if (" << restart << ") { _loops.back().iterations = 0; _loops.back().hasLimit = false; " << runElse << " = false; continue; }\n";
            }
            --indent_;
            out_ << ind() << "}\n";
            out_ << ind() << "if (!" << completed << ") " << runElse << " = false;\n";
            --indent_;
            out_ << ind() << "}\n";
            if (!stmt.loopElseStatements.empty()) {
                out_ << ind() << "if (" << runElse << ") {\n";
                ++indent_;
                scopes_.emplace_back();
                emitStatements(stmt.loopElseStatements);
                scopes_.pop_back();
                --indent_;
                out_ << ind() << "}\n";
            }
            scopes_.pop_back();
            --indent_;
            out_ << ind() << "}\n";
            return;
        }
        case Statement::Type::Break: {
            out_ << ind() << "throw FlowSignal{FlowKind::Break, " << escapeCppString(stmt.name) << "};\n";
            return;
        }
        case Statement::Type::Return: {
            if (currentReturnType_ == NativeType::Void) {
                if (stmt.expression) {
                    updatePos(stmt.expression->source);
                    const TypedExpr val = emitExpr(*stmt.expression);
                    out_ << ind() << "(void)(" << val.code << ");\n";
                    out_ << ind() << "throw std::runtime_error("
                         << escapeCppString("Void function '" + currentFunc_->name + "' cannot return a value") << ");\n";
                } else {
                    out_ << ind() << "return;\n";
                }
            } else {
                if (!stmt.expression) {
                    out_ << ind() << "throw std::runtime_error("
                         << escapeCppString("Function '" + currentFunc_->name + "' must return a value of type " + currentFunc_->returnType) << ");\n";
                } else {
                    updatePos(stmt.expression->source);
                    const TypedExpr val = emitExpr(*stmt.expression);
                    out_ << ind() << "return " << emitAsType(val, currentReturnType_, currentFunc_->returnType, "return value") << ";\n";
                }
            }
            return;
        }
        case Statement::Type::ExpressionStatement: {
            if (stmt.expression) {
                updatePos(stmt.expression->source);
                const TypedExpr te = emitExpr(*stmt.expression);
                if (te.type == NativeType::Void) out_ << ind() << te.code << ";\n";
                else out_ << ind() << "(void)(" << te.code << ");\n";
            }
            return;
        }
        }
    }

    TypedExpr emitExpr(const Expression& expr)
    {
        switch (expr.type) {
        case Expression::Type::Number: {
            if (const auto* i = std::get_if<WideInteger>(&expr.value)) {
                const unsigned bits = i->bitWidth ? i->bitWidth : 32;
                if (!i->isUnsigned && bits == 32 && i->magnitude.high == 0) {
                    if (!i->negative && i->magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
                        return {"std::int32_t{" + std::to_string(static_cast<std::int32_t>(i->magnitude.low)) + "}", NativeType::I32};
                    }
                    if (i->negative && i->magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
                        return {"std::int32_t{-" + std::to_string(static_cast<std::int32_t>(i->magnitude.low)) + "}", NativeType::I32};
                    }
                }
                if (!i->isUnsigned && bits == 64 && i->magnitude.high == 0) {
                    if (!i->negative && i->magnitude.low <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                        return {"std::int64_t{" + std::to_string(static_cast<std::int64_t>(i->magnitude.low)) + "}", NativeType::I64};
                    }
                }
                return {"makeIntFromLiteral(" + std::to_string(i->magnitude.high) + "ULL, " +
                    std::to_string(i->magnitude.low) + "ULL, " +
                    (i->negative ? "true" : "false") + ", " +
                    (i->isUnsigned ? "true" : "false") + ", " +
                    std::to_string(static_cast<unsigned>(i->bitWidth)) + ")", NativeType::Any};
            }
            if (const auto* f = std::get_if<float>(&expr.value)) {
                return {formatFloatLiteral(*f), NativeType::F32};
            }
            if (const auto* d = std::get_if<double>(&expr.value)) {
                return {formatDoubleLiteral(*d), NativeType::F64};
            }
            if (const auto* dec = std::get_if<Decimal>(&expr.value)) {
                return {"makeDecimalFromParts(" + std::to_string(dec->coefficient.high) + "ULL, " +
                    std::to_string(dec->coefficient.low) + "ULL, " +
                    (dec->negative ? "true" : "false") + ", " +
                    std::to_string(dec->scale) + "u)", NativeType::Any};
            }
            return {"rift::RuntimeValue{std::monostate{}}", NativeType::Any};
        }
        case Expression::Type::String:
            return {escapeCppU16String(std::get<std::u16string>(expr.value)), NativeType::String};
        case Expression::Type::Character:
            return {"char16_t{" + std::to_string(static_cast<unsigned>(std::get<char16_t>(expr.value))) + "}", NativeType::Char};
        case Expression::Type::Boolean:
            return {std::get<bool>(expr.value) ? "true" : "false", NativeType::Bool};
        case Expression::Type::TypeName:
            return {"rift::RuntimeValue{std::string{" + escapeCppString(expr.name) + "}}", NativeType::Any};
        case Expression::Type::Array: {
            std::string elemType;
            const std::string resolved = resolvedTypeOf(expr);
            if (resolved.ends_with("[]")) elemType = resolved.substr(0, resolved.size() - 2);
            const NativeType arrNt = nativeTypeFor(resolved);
            if (isTypedArray(arrNt)) {
                const NativeType elemNt = elementTypeOf(arrNt);
                std::ostringstream oss;
                oss << cppTypeName(arrNt) << "(std::vector<" << cppTypeName(elemNt) << ">{";
                for (std::size_t i = 0; i < expr.arguments.size(); ++i) {
                    if (i) oss << ", ";
                    oss << emitAsType(emitExpr(*expr.arguments[i]), elemNt, elemType, "array element");
                }
                oss << "})";
                return {oss.str(), arrNt};
            }
            std::ostringstream oss;
            oss << "makeArray(" << escapeCppString(elemType) << ", std::vector<rift::RuntimeValue>{";
            for (std::size_t i = 0; i < expr.arguments.size(); ++i) {
                if (i) oss << ", ";
                oss << emitBoxed(emitExpr(*expr.arguments[i]));
            }
            oss << "})";
            return {oss.str(), NativeType::Any};
        }
        case Expression::Type::Identifier: {
            const auto dot = expr.name.rfind('.');
            const FastCall fc = dot != std::string::npos ? fastCallOf(expr) : FastCall::None;
            if (isLoopMember(fc)) {
                const std::string target = expr.name.substr(0, dot);
                return emitLoopMember(target, fc);
            }
            const VarInfo* var = lookupVar(expr.name);
            if (!var) {
                return {"([&]() -> rift::RuntimeValue { throw std::runtime_error(" +
                    escapeCppString("Undefined variable: " + expr.name) + "); }())", NativeType::Any};
            }
            if (var->trackInit) {
                return {"([&]() -> " + std::string(cppTypeName(var->nativeType)) + " { if (!" + var->initVarName +
                    ") throw std::runtime_error(" + escapeCppString("Variable used before initialization: " + expr.name) +
                    "); return " + var->cppName + "; }())", var->nativeType};
            }
            if (var->nativeType == NativeType::Any) {
                return {"([&]() -> rift::RuntimeValue { ensureInitialized(" + var->cppName + ", " +
                    escapeCppString(expr.name) + "); return cloneVal(" + var->cppName + "); }())", NativeType::Any};
            }
            return {var->cppName, var->nativeType};
        }
        case Expression::Type::Member: {
            if (expr.name == "length") {
                const TypedExpr recv = emitExpr(*expr.left);
                if (isTypedArray(recv.type)) {
                    return {"(" + recv.code + ").lengthI32()", NativeType::I32};
                }
                return {"arrayLength(" + emitBoxed(recv) + ")", NativeType::Any};
            }
            const FastCall fc = fastCallOf(expr);
            if (expr.left->type == Expression::Type::Identifier && isLoopMember(fc)) {
                return emitLoopMember(expr.left->name, fc);
            }
            return {"([&]() -> rift::RuntimeValue { throw std::runtime_error(" +
                escapeCppString("Unknown array member: " + expr.name) + "); }())", NativeType::Any};
        }
        case Expression::Type::Index: {
            const TypedExpr base = emitExpr(*expr.left);
            if (isTypedArray(base.type) && expr.indices.size() == 1) {
                const TypedExpr idx = emitExpr(*expr.indices[0]);
                const NativeType elemNt = elementTypeOf(base.type);
                if (idx.type == NativeType::I32 || idx.type == NativeType::I64) {
                    return {"(" + base.code + ").getSigned(" + idx.code + ")", elemNt};
                }
                return {"(" + base.code + ").get(toLoopCount(" + emitBoxed(idx) + ", \"Array index\"))", elemNt};
            }
            if (expr.indices.size() == 1) {
                const TypedExpr idx = emitExpr(*expr.indices[0]);
                return {"indexGet1(" + emitBoxed(base) + ", " + emitBoxed(idx) + ")", NativeType::Any};
            }
            std::ostringstream oss;
            oss << "indexGet(" << emitBoxed(base) << ", std::vector<rift::RuntimeValue>{";
            for (std::size_t i = 0; i < expr.indices.size(); ++i) {
                if (i) oss << ", ";
                oss << emitBoxed(emitExpr(*expr.indices[i]));
            }
            oss << "})";
            return {oss.str(), NativeType::Any};
        }
        case Expression::Type::Unary: {
            const Operator op = operationOf(expr);
            const TypedExpr operand = emitExpr(*expr.left);
            if (op == Operator::LogicalNot) {
                if (operand.type == NativeType::Bool) return {"(!(" + operand.code + "))", NativeType::Bool};
                return {"(!requireBool(" + emitBoxed(operand) + ", \"Logical negation operand\"))", NativeType::Bool};
            }
            if (operand.type == NativeType::I32) return {"negI32(" + operand.code + ")", NativeType::I32};
            if (operand.type == NativeType::I64) return {"negI64(" + operand.code + ")", NativeType::I64};
            if (operand.type == NativeType::F32) return {"(-(" + operand.code + "))", NativeType::F32};
            if (operand.type == NativeType::F64) return {"(-(" + operand.code + "))", NativeType::F64};
            return {"negateVal(" + emitBoxed(operand) + ")", NativeType::Any};
        }
        case Expression::Type::Binary: {
            const Operator op = operationOf(expr);
            if (op == Operator::LogicalAnd) {
                const std::string l = emitBoolCtx(*expr.left, "Logical AND operand");
                const std::string r = emitBoolCtx(*expr.right, "Logical AND operand");
                return {"((" + l + ") && (" + r + "))", NativeType::Bool};
            }
            if (op == Operator::LogicalOr) {
                const std::string l = emitBoolCtx(*expr.left, "Logical OR operand");
                const std::string r = emitBoolCtx(*expr.right, "Logical OR operand");
                return {"((" + l + ") || (" + r + "))", NativeType::Bool};
            }
            const TypedExpr l = emitExpr(*expr.left);
            const TypedExpr r = emitExpr(*expr.right);
            const bool isCmp = op == Operator::Equal || op == Operator::NotEqual || op == Operator::Less ||
                op == Operator::LessEqual || op == Operator::Greater || op == Operator::GreaterEqual;
            if (isCmp) {
                const char* sym = op == Operator::Equal ? "==" : op == Operator::NotEqual ? "!=" :
                    op == Operator::Less ? "<" : op == Operator::LessEqual ? "<=" : op == Operator::Greater ? ">" : ">=";
                if ((l.type == r.type) &&
                    (l.type == NativeType::I32 || l.type == NativeType::I64 || l.type == NativeType::F32 ||
                     l.type == NativeType::F64 || l.type == NativeType::Bool || l.type == NativeType::Char || l.type == NativeType::String)) {
                    if ((l.type == NativeType::Bool || l.type == NativeType::String) &&
                        (op != Operator::Equal && op != Operator::NotEqual)) {
                        // Delegate ordering comparison rules to runtime for exact error message.
                        return {"compare(" + emitBoxed(l) + ", " + emitBoxed(r) + ", " + operatorEnumExpr(op) + ")", NativeType::Bool};
                    }
                    return {"((" + l.code + ") " + sym + " (" + r.code + "))", NativeType::Bool};
                }
                return {"compare(" + emitBoxed(l) + ", " + emitBoxed(r) + ", " + operatorEnumExpr(op) + ")", NativeType::Bool};
            }
            if (l.type == NativeType::I32 && r.type == NativeType::I32) {
                if (op == Operator::Add) return {"addI32(" + l.code + ", " + r.code + ")", NativeType::I32};
                if (op == Operator::Subtract) return {"subI32(" + l.code + ", " + r.code + ")", NativeType::I32};
                if (op == Operator::Multiply) return {"mulI32(" + l.code + ", " + r.code + ")", NativeType::I32};
                if (op == Operator::Divide) return {"divI32(" + l.code + ", " + r.code + ")", NativeType::I32};
                if (op == Operator::Remainder) return {"modI32(" + l.code + ", " + r.code + ")", NativeType::I32};
            }
            if (l.type == NativeType::I64 && r.type == NativeType::I64) {
                if (op == Operator::Add) return {"addI64(" + l.code + ", " + r.code + ")", NativeType::I64};
                if (op == Operator::Subtract) return {"subI64(" + l.code + ", " + r.code + ")", NativeType::I64};
                if (op == Operator::Multiply) return {"mulI64(" + l.code + ", " + r.code + ")", NativeType::I64};
                if (op == Operator::Divide) return {"divI64(" + l.code + ", " + r.code + ")", NativeType::I64};
                if (op == Operator::Remainder) return {"modI64(" + l.code + ", " + r.code + ")", NativeType::I64};
            }
            if (l.type == NativeType::F64 && r.type == NativeType::F64) {
                if (op == Operator::Add) return {"checkFinite((" + l.code + ") + (" + r.code + "))", NativeType::F64};
                if (op == Operator::Subtract) return {"checkFinite((" + l.code + ") - (" + r.code + "))", NativeType::F64};
                if (op == Operator::Multiply) return {"checkFinite((" + l.code + ") * (" + r.code + "))", NativeType::F64};
                if (op == Operator::Divide) return {"divF64(" + l.code + ", " + r.code + ")", NativeType::F64};
                if (op == Operator::Remainder) return {"modF64(" + l.code + ", " + r.code + ")", NativeType::F64};
                if (op == Operator::Power) return {"checkFinite(std::pow(" + l.code + ", " + r.code + "))", NativeType::F64};
            }
            if (l.type == NativeType::F32 && r.type == NativeType::F32) {
                if (op == Operator::Add) return {"checkFiniteF32((" + l.code + ") + (" + r.code + "))", NativeType::F32};
                if (op == Operator::Subtract) return {"checkFiniteF32((" + l.code + ") - (" + r.code + "))", NativeType::F32};
                if (op == Operator::Multiply) return {"checkFiniteF32((" + l.code + ") * (" + r.code + "))", NativeType::F32};
                if (op == Operator::Divide) return {"divF32(" + l.code + ", " + r.code + ")", NativeType::F32};
                if (op == Operator::Remainder) return {"modF32(" + l.code + ", " + r.code + ")", NativeType::F32};
                if (op == Operator::Power) return {"checkFiniteF32(std::pow(" + l.code + ", " + r.code + "))", NativeType::F32};
            }
            if (op == Operator::Add && l.type == NativeType::String && r.type == NativeType::String) {
                return {"((" + l.code + ") + (" + r.code + "))", NativeType::String};
            }
            if (op == Operator::Add && l.type == NativeType::String && r.type == NativeType::Char) {
                return {"([&]() { std::u16string _s = " + l.code + "; _s.push_back(" + r.code + "); return _s; }())", NativeType::String};
            }
            if (op == Operator::Add && l.type == NativeType::Char && r.type == NativeType::String) {
                return {"([&]() { std::u16string _s; _s.push_back(" + l.code + "); _s += " + r.code + "; return _s; }())", NativeType::String};
            }
            return {"addValues(" + std::string(operatorEnumExpr(op)) + ", " + emitBoxed(l) + ", " + emitBoxed(r) + ")", NativeType::Any};
        }
        case Expression::Type::Conditional: {
            const std::string cond = emitBoolCtx(*expr.left, "Conditional expression condition");
            const TypedExpr t = emitExpr(*expr.right);
            const TypedExpr f = emitExpr(*expr.third);
            const std::string resolved = resolvedTypeOf(expr);
            const NativeType resType = nativeTypeFor(resolved);
            if (t.type == f.type && t.type == resType && resType != NativeType::Void && resType != NativeType::Any) {
                return {"((" + cond + ") ? (" + t.code + ") : (" + f.code + "))", resType};
            }
            const std::string exprCode = "((" + cond + ") ? (" + emitBoxed(t) + ") : (" + emitBoxed(f) + "))";
            if (resolved == "float" || resolved == "double" || resolved == "decimal" ||
                resolved == "int" || resolved.starts_with("int") || resolved.starts_with("uint")) {
                return {"validate(" + exprCode + ", " + escapeCppString(resolved) + ", \"conditional expression\")", NativeType::Any};
            }
            return {exprCode, NativeType::Any};
        }
        case Expression::Type::Call: {
            const FastCall fc = fastCallOf(expr);
            if (fc == FastCall::Append) {
                const auto& recv = *expr.left;
                const VarInfo* var = lookupVar(recv.name);
                if (!var) {
                    return {"([&]() -> rift::RuntimeValue { throw std::runtime_error(" +
                        escapeCppString("Undefined array: " + recv.name) + "); }())", NativeType::Any};
                }
                const TypedExpr item = emitExpr(*expr.arguments.front());
                if (isTypedArray(var->nativeType)) {
                    const NativeType elemNt = elementTypeOf(var->nativeType);
                    const std::string elemRift = var->nativeType == NativeType::I32Array ? "int32"
                        : (var->nativeType == NativeType::I64Array ? "int64" : "double");
                    const std::string setInit = var->trackInit ? (var->initVarName + " = true, ") : "";
                    return {"(" + setInit + var->cppName + ".append(" + emitAsType(item, elemNt, elemRift, "array element") +
                        ", " + (var->isConst ? "true" : "false") + ", " + escapeCppString(recv.name) + "))", NativeType::Void};
                }
                const std::string typeExpr = var->typeVarName.empty() ? escapeCppString(var->riftType) : var->typeVarName;
                return {"(appendItem(" + var->cppName + ", " + typeExpr + ", " + (var->isConst ? "true" : "false") +
                    ", " + escapeCppString(recv.name) + ", " + emitBoxed(item) + "))", NativeType::Void};
            }
            if (fc == FastCall::LoopSkip || fc == FastCall::LoopBreakIf) {
                const auto dot = expr.name.rfind('.');
                const std::string target = expr.name.substr(0, dot);
                const TypedExpr arg = emitExpr(*expr.arguments.front());
                if (fc == FastCall::LoopSkip) {
                    return {"skipLoop(_loops, " + escapeCppString(target) + ", " + emitBoxed(arg) + ")", NativeType::Void};
                }
                const std::string cond = arg.type == NativeType::Bool ? arg.code : "requireBool(" + emitBoxed(arg) + ", \"loop.break_if argument\")";
                return {"([&]() { if (" + cond + ") emitLoopFlow(_loops, " + escapeCppString(target) + ", FlowKind::Break); }())", NativeType::Void};
            }
            if (isTypeBuiltin(fc)) {
                if (isTypeOfBuiltin(fc) && expr.arguments.size() == 1 && expr.arguments[0]->type == Expression::Type::TypeName) {
                    return {"rift::RuntimeValue{std::string{" + escapeCppString(expr.arguments[0]->name) + "}}", NativeType::Any};
                }
                const bool inspectVar = (fc == FastCall::SizeOf || fc == FastCall::Sizeof || isTypeOfBuiltin(fc)) &&
                    expr.arguments.size() == 1 && expr.arguments[0]->type == Expression::Type::Identifier;
                if (inspectVar) {
                    const VarInfo* var = lookupVar(expr.arguments[0]->name);
                    if (var) {
                        const std::string initCheck = var->trackInit
                            ? "if (!" + var->initVarName + ") throw std::runtime_error(" + escapeCppString("Variable used before initialization: " + expr.arguments[0]->name) + "); "
                            : (var->nativeType == NativeType::Any
                                ? "ensureInitialized(" + var->cppName + ", " + escapeCppString(expr.arguments[0]->name) + "); "
                                : "");
                        const std::string typeVal = var->typeVarName.empty()
                            ? (var->riftType == "any" ? emitBoxed({var->cppName, var->nativeType}) : "rift::RuntimeValue{std::string{" + escapeCppString(var->riftType) + "}}")
                            : "rift::RuntimeValue{" + var->typeVarName + "}";
                        if (isTypeOfBuiltin(fc)) {
                            if (var->riftType == "any") {
                                return {"([&]() -> rift::RuntimeValue { " + initCheck +
                                    "const auto& _tv = " + var->cppName + "; "
                                    "if (std::holds_alternative<std::string>(_tv)) return _tv; "
                                    "return typeBuiltin(" + fastCallEnumExpr(fc) +
                                    ", std::vector<rift::RuntimeValue>{_tv}); }())", NativeType::Any};
                            }
                            return {"([&]() -> rift::RuntimeValue { " + initCheck + "return " + typeVal + "; }())", NativeType::Any};
                        }
                        return {"([&]() -> rift::RuntimeValue { " + initCheck + "return typeBuiltin(" + fastCallEnumExpr(fc) +
                            ", std::vector<rift::RuntimeValue>{" + typeVal + "}); }())", NativeType::Any};
                    }
                }
                std::ostringstream oss;
                oss << "typeBuiltin(" << fastCallEnumExpr(fc) << ", std::vector<rift::RuntimeValue>{";
                for (std::size_t i = 0; i < expr.arguments.size(); ++i) {
                    if (i) oss << ", ";
                    oss << emitBoxed(emitExpr(*expr.arguments[i]));
                }
                oss << "})";
                return {oss.str(), NativeType::Any};
            }
            const Function* target = fastFunctionOf(expr);
            if (!target) {
                const auto found = funcNames_.find(expr.name);
                if (found != funcNames_.end()) target = &program_.functions[found->second];
            }
            if (!target) {
                return {"([&]() -> rift::RuntimeValue { throw std::runtime_error(" +
                    escapeCppString("Undefined function: " + expr.name) + "); }())", NativeType::Any};
            }
            const std::size_t idx = funcIndices_.at(target);
            std::ostringstream oss;
            oss << "rf_fn_" << idx << '(';
            for (std::size_t i = 0; i < expr.arguments.size(); ++i) {
                if (i) oss << ", ";
                const auto& [pname, ptype] = target->parameters[i];
                const TypedExpr arg = emitExpr(*expr.arguments[i]);
                oss << emitAsType(arg, nativeTypeFor(ptype), ptype, pname);
            }
            oss << ')';
            return {oss.str(), nativeTypeFor(target->returnType)};
        }
        }
        return {"rift::RuntimeValue{std::monostate{}}", NativeType::Any};
    }

    TypedExpr emitLoopMember(const std::string& target, FastCall fc)
    {
        if (fc == FastCall::LoopIteration) {
            return {"boxU64(loopIteration(_loops, " + escapeCppString(target) + "))", NativeType::Any};
        }
        if (fc == FastCall::LoopLimit) {
            return {"boxU64(loopLimit(_loops, " + escapeCppString(target) + "))", NativeType::Any};
        }
        const char* kind = fc == FastCall::LoopBreak ? "FlowKind::Break" :
            fc == FastCall::LoopContinue ? "FlowKind::Continue" : "FlowKind::Restart";
        return {"([&]() -> rift::RuntimeValue { emitLoopFlow(_loops, " + escapeCppString(target) + ", " + kind + "); }())", NativeType::Any};
    }
};

std::string findWindowsVcVars64()
{
    const std::vector<std::filesystem::path> vsRoots = {
        "C:/Program Files/Microsoft Visual Studio",
        "C:/Program Files (x86)/Microsoft Visual Studio"
    };
    for (const auto& root : vsRoots) {
        if (!std::filesystem::exists(root)) continue;
        for (const auto& ver : std::filesystem::directory_iterator(root)) {
            if (!ver.is_directory()) continue;
            for (const auto& ed : std::filesystem::directory_iterator(ver.path())) {
                const auto bat = ed.path() / "VC" / "Auxiliary" / "Build" / "vcvars64.bat";
                if (std::filesystem::exists(bat)) return bat.string();
            }
        }
    }
    return {};
}

std::string quoteArg(const std::string& s)
{
    return "\"" + s + "\"";
}

} // namespace

std::string generateNativeCpp(const Program& program, const AnalysisResult& analysis)
{
    CodeGenerator generator(program, analysis);
    return generator.generate();
}

void compileToNative(const Program& program, const CompileOptions& options)
{
    const AnalysisResult analysis = validateProgram(program);
    const std::string cpp = generateNativeCpp(program, analysis);

    if (!options.emitCppPath.empty()) {
        std::ofstream out(options.emitCppPath, std::ios::binary);
        if (!out) throw std::runtime_error("Cannot write C++ output file: " + options.emitCppPath);
        out << cpp;
        if (options.outputPath.empty()) return;
    }

    if (options.outputPath.empty()) {
        throw std::runtime_error("No output path specified for native compilation");
    }

    const std::filesystem::path outPath = std::filesystem::absolute(options.outputPath);
    std::filesystem::path cppPath = options.emitCppPath.empty()
        ? (std::filesystem::temp_directory_path() / ("rift_native_" + outPath.stem().string() + ".cpp"))
        : std::filesystem::absolute(options.emitCppPath);

    if (options.emitCppPath.empty()) {
        std::ofstream out(cppPath, std::ios::binary);
        if (!out) throw std::runtime_error("Cannot write temporary C++ file: " + cppPath.string());
        out << cpp;
    }

#ifdef RIFT_NATIVE_INCLUDE_DIR
    const std::string includeDir = RIFT_NATIVE_INCLUDE_DIR;
#else
    const std::string includeDir = "include";
#endif
#ifdef RIFT_NATIVE_LIB_PATH
    const std::string libPath = RIFT_NATIVE_LIB_PATH;
#else
    const std::string libPath = "";
#endif

    std::string cmd;
#ifdef _WIN32
    const bool hasClInPath = options.cxxCompiler.empty() && std::system("where cl >nul 2>nul") == 0;
    const std::string vcvars = (options.cxxCompiler.empty() && !hasClInPath) ? findWindowsVcVars64() : "";
    const std::filesystem::path objPath = outPath.parent_path() / (outPath.stem().string() + ".obj");
    std::string clCmd = (options.cxxCompiler.empty() ? std::string("cl") : quoteArg(options.cxxCompiler)) +
#ifdef _DEBUG
        " /nologo /std:c++latest /EHsc /MDd " + (options.optimize ? "/O2 " : "/Od ") +
#else
        " /nologo /std:c++latest /EHsc /MD " + (options.optimize ? "/O2 " : "/Od ") +
#endif
        "/I" + quoteArg(includeDir) + " " +
        "/I" + quoteArg(includeDir + "/rift") + " " +
        "/Fo" + quoteArg(objPath.string()) + " " +
        "/Fe" + quoteArg(outPath.string()) + " " +
        quoteArg(cppPath.string());
    if (!libPath.empty()) clCmd += " " + quoteArg(libPath);
    if (!vcvars.empty()) {
        cmd = "cmd /c \"" + quoteArg(vcvars) + " >nul && " + clCmd + "\"";
    } else {
        cmd = clCmd;
    }
#else
    const std::string compiler = options.cxxCompiler.empty() ? "c++" : options.cxxCompiler;
    cmd = compiler + " -std=c++23 " + (options.optimize ? "-O3 " : "-O0 ") +
        "-I" + quoteArg(includeDir) + " " +
        "-I" + quoteArg(includeDir + "/rift") + " " +
        quoteArg(cppPath.string());
    if (!libPath.empty()) cmd += " " + quoteArg(libPath);
    cmd += " -o " + quoteArg(outPath.string());
#endif

    const int rc = std::system(cmd.c_str());

#ifdef _WIN32
    if (!options.keepTempFiles) {
        std::error_code ec;
        std::filesystem::remove(objPath, ec);
    }
#endif
    if (options.emitCppPath.empty() && !options.keepTempFiles) {
        std::error_code ec;
        std::filesystem::remove(cppPath, ec);
    }
    if (rc != 0) {
        throw std::runtime_error("Native compilation failed (exit code " + std::to_string(rc) + ")");
    }
}

} // namespace rift
