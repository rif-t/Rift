#pragma once

#include "decimal.h"
#include "integer.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace rift::ir {

using LocalId = std::uint32_t;
using BlockId = std::uint32_t;
using FuncId = std::uint32_t;

inline constexpr LocalId kInvalidLocal = static_cast<LocalId>(-1);
inline constexpr BlockId kInvalidBlock = static_cast<BlockId>(-1);
inline constexpr FuncId kInvalidFunc = static_cast<FuncId>(-1);

struct IrSourcePos {
    std::size_t line = 1;
    std::size_t column = 1;
    bool operator==(const IrSourcePos&) const = default;
};

using NativeI128 = rift::NativeI128;

enum class TypeKind : std::uint8_t {
    Void,
    Bool,
    I8,
    I16,
    I32,
    I64,
    I128,
    U8,
    U16,
    U32,
    U64,
    U128,
    F32,
    F64,
    Decimal,
    Char,
    String,
    TypeName,
    Any,
    UntypedArray // `[]` literal before contextual element typing
};

struct IrType {
    TypeKind kind = TypeKind::Any;
    std::uint8_t arrayDepth = 0;
    bool isIntAlias = false; // distinguishes `int` from `int32` for type_of()

    bool operator==(const IrType&) const = default;

    bool sameStorage(const IrType& other) const noexcept
    {
        return kind == other.kind && arrayDepth == other.arrayDepth;
    }

    bool isVoid() const noexcept { return arrayDepth == 0 && kind == TypeKind::Void; }
    bool isAny() const noexcept { return arrayDepth == 0 && kind == TypeKind::Any; }
    bool isBool() const noexcept { return arrayDepth == 0 && kind == TypeKind::Bool; }
    bool isChar() const noexcept { return arrayDepth == 0 && kind == TypeKind::Char; }
    bool isString() const noexcept { return arrayDepth == 0 && kind == TypeKind::String; }
    bool isDecimal() const noexcept { return arrayDepth == 0 && kind == TypeKind::Decimal; }
    bool isFloat() const noexcept { return arrayDepth == 0 && (kind == TypeKind::F32 || kind == TypeKind::F64); }
    bool isArray() const noexcept { return arrayDepth > 0 || kind == TypeKind::UntypedArray; }
    bool isTypedArray() const noexcept
    {
        return arrayDepth > 0 && kind != TypeKind::Any && kind != TypeKind::Void &&
               kind != TypeKind::TypeName && kind != TypeKind::UntypedArray;
    }
    bool isSignedInt() const noexcept
    {
        return arrayDepth == 0 &&
               (kind == TypeKind::I8 || kind == TypeKind::I16 || kind == TypeKind::I32 ||
                kind == TypeKind::I64 || kind == TypeKind::I128);
    }
    bool isUnsignedInt() const noexcept
    {
        return arrayDepth == 0 &&
               (kind == TypeKind::U8 || kind == TypeKind::U16 || kind == TypeKind::U32 ||
                kind == TypeKind::U64 || kind == TypeKind::U128);
    }
    bool isInteger() const noexcept { return isSignedInt() || isUnsignedInt(); }
    bool isNumeric() const noexcept { return isInteger() || isFloat() || isDecimal(); }
    bool isNativeScalar() const noexcept { return arrayDepth == 0 && (isBool() || isNumeric() || isChar() || isString()); }
    bool isTrivialCopy() const noexcept
    {
        return arrayDepth == 0 &&
               (isBool() || isInteger() || isFloat() || isChar());
    }
    bool isNonTrivial() const noexcept
    {
        return isArray() || isString() || isAny() || kind == TypeKind::TypeName;
    }

    unsigned intBitWidth() const noexcept
    {
        if (arrayDepth != 0) return 0;
        switch (kind) {
        case TypeKind::I8:
        case TypeKind::U8: return 8;
        case TypeKind::I16:
        case TypeKind::U16: return 16;
        case TypeKind::I32:
        case TypeKind::U32: return 32;
        case TypeKind::I64:
        case TypeKind::U64: return 64;
        case TypeKind::I128:
        case TypeKind::U128: return 128;
        default: return 0;
        }
    }

    IrType elementType() const noexcept
    {
        if (arrayDepth == 0) return IrType{TypeKind::Any, 0, false};
        return IrType{kind, static_cast<std::uint8_t>(arrayDepth - 1), isIntAlias};
    }

    IrType arrayOf() const noexcept
    {
        return IrType{kind, static_cast<std::uint8_t>(arrayDepth + 1), isIntAlias};
    }

    std::string riftName() const;
    std::string elementRiftName() const;
    std::string cppTypeName() const;
};

IrType parseRiftType(std::string_view typeName);
bool isStandardRiftType(std::string_view typeName);

enum class IrBinaryOp : std::uint8_t {
    Add,
    Subtract,
    Multiply,
    Divide,
    Remainder,
    Power,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    LogicalAnd,
    LogicalOr
};

enum class IrUnaryOp : std::uint8_t {
    Negate,
    LogicalNot
};

enum class IrBuiltin : std::uint8_t {
    None,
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

struct IrConst {
    using Storage = std::variant<
        std::monostate,
        bool,
        std::int64_t,
        std::uint64_t,
        NativeI128,
        UInt128,
        float,
        double,
        Decimal,
        char16_t,
        std::u16string,
        std::string // type name literal
    >;

    IrType type;
    Storage value;
    bool isUntypedIntLiteral = false;

    static IrConst makeBool(bool v) { return {IrType{TypeKind::Bool}, v, false}; }
    static IrConst makeSigned(std::int64_t v, TypeKind k, bool isIntAlias = false, bool untypedLit = false)
    {
        return {IrType{k, 0, isIntAlias}, v, untypedLit};
    }
    static IrConst makeUnsigned(std::uint64_t v, TypeKind k)
    {
        return {IrType{k, 0, false}, v, false};
    }
    static IrConst makeI128(NativeI128 v) { return {IrType{TypeKind::I128}, v, false}; }
    static IrConst makeU128(UInt128 v) { return {IrType{TypeKind::U128}, v, false}; }
    static IrConst makeF32(float v) { return {IrType{TypeKind::F32}, v, false}; }
    static IrConst makeF64(double v) { return {IrType{TypeKind::F64}, v, false}; }
    static IrConst makeDecimal(Decimal v) { return {IrType{TypeKind::Decimal}, v, false}; }
    static IrConst makeChar(char16_t v) { return {IrType{TypeKind::Char}, v, false}; }
    static IrConst makeString(std::u16string v) { return {IrType{TypeKind::String}, std::move(v), false}; }
    static IrConst makeTypeName(std::string v) { return {IrType{TypeKind::TypeName}, std::move(v), false}; }
    static IrConst makeMonostate() { return {IrType{TypeKind::Any}, std::monostate{}, false}; }

    bool equals(const IrConst& other) const;
};

struct IrOperand {
    enum class Kind : std::uint8_t {
        None,
        Local,
        Const
    };

    Kind kind = Kind::None;
    LocalId local = kInvalidLocal;
    IrConst constant;

    static IrOperand none() { return {}; }
    static IrOperand makeLocal(LocalId id) { IrOperand o; o.kind = Kind::Local; o.local = id; return o; }
    static IrOperand makeConst(IrConst c) { IrOperand o; o.kind = Kind::Const; o.constant = std::move(c); return o; }

    bool isNone() const noexcept { return kind == Kind::None; }
    bool isLocal() const noexcept { return kind == Kind::Local; }
    bool isConst() const noexcept { return kind == Kind::Const; }
};

struct IrLocal {
    LocalId id = kInvalidLocal;
    std::string name;
    IrType type;
    bool isParam = false;
    bool isConst = false;
    bool isTemp = false;
    bool isLoopState = false;
    bool trackInit = false;       // native scalar/array declared without initializer
    bool isDynamicAuto = false;   // `x := anyExpr` tracks runtime type string
    std::string dynamicTypeVar;   // C++ helper name or IR slot info
    LocalId dynamicTypeLocal = kInvalidLocal; // optional string local holding runtime type name
};

enum class IrInstOp : std::uint8_t {
    Assign,             // dst = args[0]
    SetUninitialized,   // mark dst uninitialized
    SetInitialized,     // mark dst initialized
    EnsureInit,         // throw if args[0] is uninitialized (text = var name)
    ResetSlot,          // release non-trivial value in dst at scope exit
    InferType,          // dst (type string local) = inferType(args[0])
    Validate,           // dst = validate(args[0], type or dynamic type local, text = name)
    Convert,            // dst = convert(args[0] -> resultType, text = name)

    Binary,             // dst = op(args[0], args[1]) [typed]
    Unary,              // dst = op(args[0]) [typed]
    Compare,            // dst (bool) = op(args[0], args[1]) [typed]
    StringConcat,       // dst (string) = concat(args[0], args[1])

    DynamicBinary,      // dst (any) = runtime numeric/add op
    DynamicUnary,       // dst (any/bool) = runtime negate / logical not
    DynamicCompare,     // dst (bool) = runtime compare

    Call,               // [dst] = callee(args...)
    TypeBuiltin,        // dst = std.types.<builtin>(args...)
    Print,              // print/println(flag = newline, args...)

    ArrayNew,           // dst = [args...]
    ArrayGet,           // dst = args[0][args[1..]]
    ArraySet,           // args[0][args[1..n-2]] = args[n-1]
    ArrayAppend,        // args[0].append(args[1]) (flag = isConst, text = varName)
    ArrayLength,        // dst (int32) = args[0].length

    LoopCheckLimit,     // dst (bool) = hasLimit && iter >= limit  (args: hasLimit, iter, limit)
    LoopGetLimit,       // dst (uint64) = hasLimit ? limit : throw (args: hasLimit, limit)
    LoopSetLimit,       // args[0](hasLimit)=true, args[1](limit)=toLoopCount(args[2])
    LoopAddSkip,        // args[0](skips) += toLoopCount(args[1]) (checked)
    LoopIncIter,        // checked ++args[0](iter)

    SetSourcePos,       // update diagnostic line/col
    RuntimeError        // throw std::runtime_error(text)
};

struct IrInst {
    IrInstOp op = IrInstOp::Assign;
    IrBinaryOp binaryOp = IrBinaryOp::Add;
    IrUnaryOp unaryOp = IrUnaryOp::Negate;
    IrBuiltin builtin = IrBuiltin::None;
    LocalId dst = kInvalidLocal;
    IrType resultType;
    std::vector<IrOperand> args;
    FuncId callee = kInvalidFunc;
    std::string text;
    std::string auxText;      // e.g., target rift type name for Validate / ArrayNew / Convert
    LocalId auxLocal = kInvalidLocal; // e.g., dynamicTypeLocal for Validate/ArrayAppend
    bool flag = false;        // newline for Print, isConst for ArrayAppend, exact/mixed hint for Convert, inspectVar for TypeBuiltin
    bool isTyped = true;      // false when instruction performs dynamic RuntimeValue dispatch
    IrSourcePos source;
};

struct IrTerminator {
    enum class Kind : std::uint8_t {
        Unreachable,
        Jump,
        Branch,
        Return,
        Throw
    };

    Kind kind = Kind::Unreachable;
    BlockId target = kInvalidBlock;
    BlockId falseTarget = kInvalidBlock;
    IrOperand value;
    std::string text;
    IrSourcePos source;
};

struct IrBlock {
    BlockId id = kInvalidBlock;
    std::vector<IrInst> insts;
    IrTerminator term;
    std::vector<BlockId> preds;
    std::vector<BlockId> succs;
};

struct IrFunction {
    FuncId id = kInvalidFunc;
    std::string name;
    std::vector<LocalId> params;
    IrType returnType;
    std::string returnRiftType;
    std::vector<IrLocal> locals;
    std::vector<IrBlock> blocks;

    LocalId addLocal(std::string name, IrType type, bool isParam = false, bool isConst = false,
                     bool isTemp = false, bool isLoopState = false)
    {
        const auto id = static_cast<LocalId>(locals.size());
        IrLocal loc;
        loc.id = id;
        loc.name = std::move(name);
        loc.type = type;
        loc.isParam = isParam;
        loc.isConst = isConst;
        loc.isTemp = isTemp;
        loc.isLoopState = isLoopState;
        locals.push_back(std::move(loc));
        return id;
    }

    BlockId addBlock()
    {
        const auto id = static_cast<BlockId>(blocks.size());
        IrBlock bb;
        bb.id = id;
        blocks.push_back(std::move(bb));
        return id;
    }
};

struct IrProgram {
    std::vector<IrFunction> functions;
    FuncId mainFunc = kInvalidFunc;
};

struct IrStats {
    std::size_t functionCount = 0;
    std::size_t blockCount = 0;
    std::size_t instructionCount = 0;
    std::size_t typedOpCount = 0;
    std::size_t dynamicOpCount = 0;
    std::size_t validateCount = 0;
    std::size_t convertCount = 0;
};

void computeCfg(IrFunction& fn);
void computeCfg(IrProgram& program);
void validateIr(const IrProgram& program);
std::string dumpIr(const IrProgram& program);
IrStats computeIrStats(const IrProgram& program);

// Optimizer
struct IrOptStats {
    std::size_t constantsFolded = 0;
    std::size_t constantsPropagated = 0;
    std::size_t arithSimplified = 0;
    std::size_t conversionsEliminated = 0;
    std::size_t tempsEliminated = 0;
    std::size_t branchesSimplified = 0;
    std::size_t blocksRemoved = 0;
    std::size_t deadInstsRemoved = 0;
};

IrOptStats optimizeIr(IrProgram& program);

// Codegen
std::string emitCppFromIr(const IrProgram& program, bool usePch = false);

} // namespace rift::ir
