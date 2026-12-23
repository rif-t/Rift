file(MAKE_DIRECTORY "${RIFT_TEST_DIR}")

function(normalize_newlines output_variable input_value)
    string(REPLACE "\r\n" "\n" normalized "${input_value}")
    string(REPLACE "\r" "\n" normalized "${normalized}")
    set(${output_variable} "${normalized}" PARENT_SCOPE)
endfunction()

function(compare_native_with_interpreter name source_path)
    if(WIN32)
        set(exe_path "${RIFT_TEST_DIR}/${name}.exe")
    else()
        set(exe_path "${RIFT_TEST_DIR}/${name}")
    endif()

    # Run interpreter
    execute_process(
        COMMAND "${RIFT_EXECUTABLE}" "${source_path}"
        WORKING_DIRECTORY "${RIFT_TEST_DIR}"
        RESULT_VARIABLE interp_status
        OUTPUT_VARIABLE interp_stdout
        ERROR_VARIABLE interp_stderr
    )

    # Compile to native executable
    execute_process(
        COMMAND "${RIFT_EXECUTABLE}" build "${source_path}" -o "${exe_path}"
        WORKING_DIRECTORY "${RIFT_TEST_DIR}"
        RESULT_VARIABLE build_status
        OUTPUT_VARIABLE build_stdout
        ERROR_VARIABLE build_stderr
    )
    if(NOT "${build_status}" STREQUAL "0")
        message(FATAL_ERROR "${name}: native build failed (exit ${build_status}); stdout: [${build_stdout}]; stderr: [${build_stderr}]")
    endif()
    if(NOT EXISTS "${exe_path}")
        message(FATAL_ERROR "${name}: native build did not produce ${exe_path}")
    endif()

    # Run standalone native executable
    execute_process(
        COMMAND "${exe_path}"
        WORKING_DIRECTORY "${RIFT_TEST_DIR}"
        RESULT_VARIABLE native_status
        OUTPUT_VARIABLE native_stdout
        ERROR_VARIABLE native_stderr
    )

    normalize_newlines(i_out "${interp_stdout}")
    normalize_newlines(i_err "${interp_stderr}")
    normalize_newlines(n_out "${native_stdout}")
    normalize_newlines(n_err "${native_stderr}")

    if(NOT "${native_status}" STREQUAL "${interp_status}" OR
       NOT "${n_out}" STREQUAL "${i_out}" OR
       NOT "${n_err}" STREQUAL "${i_err}")
        message(FATAL_ERROR
            "${name}: native mismatch!\n"
            "  interpreter: exit=${interp_status} stdout=[${i_out}] stderr=[${i_err}]\n"
            "  native:      exit=${native_status} stdout=[${n_out}] stderr=[${n_err}]")
    endif()
endfunction()

function(test_native_source name source)
    set(source_path "${RIFT_TEST_DIR}/${name}.rift")
    file(WRITE "${source_path}" "${source}")
    compare_native_with_interpreter("${name}" "${source_path}")
endfunction()

# Compile and compare all bundled examples
foreach(idx 0 1 2 3 4 5)
    compare_native_with_interpreter("example_${idx}" "${RIFT_SOURCE_ROOT}/examples/example-${idx}.rift")
endforeach()

# Imports test
compare_native_with_interpreter("module_import" "${RIFT_SOURCE_ROOT}/tests/fixtures/module_loader/main.rift")

# Recursion + nested loops + double math + string building
test_native_source(recursion_and_math [=[using std
func fib(n: int) -> int {
    if n <= 1 {
        return n
    }
    return fib(n - 1) + fib(n - 2)
}

func main() {
    println(fib(10))
    acc: int = 0
    for i := 0; i < 80; i++ {
        for j := 0; j < 80; j++ {
            acc += (i * 3 + j) % 7
        }
    }
    println(acc)
    x: double = 1.5
    for k := 0; k < 50; k++ {
        x = (x * 1.01) + 0.25
    }
    println(x > 10.0)
    s: string = ""
    for m := 0; m < 10; m++ {
        s += "ab"
    }
    println(s)
}
]=])

# Arrays, COW semantics, append, nested arrays
test_native_source(arrays_cow [=[using std
func mutateCopy(a: int32[]) -> int32 {
    a[0] = 99
    return a[0]
}

func main() {
    arr: int32[] = [1, 2, 3]
    copy: int32[] = arr
    copy[1] = 20
    arr.append(4)
    println(arr[0], ",", arr[1], ",", arr[2], ",", arr[3], ",", arr.length)
    println(copy[0], ",", copy[1], ",", copy[2], ",", copy.length)
    println(mutateCopy(arr), ",", arr[0])
    grid: int32[][] = [[1, 2], [3, 4]]
    gridCopy: int32[][] = grid
    gridCopy[0][1] = 42
    println(grid[0][1], ",", gridCopy[0][1])
}
]=])

# Named loops, limit, skip, break_if, restart, for-else
test_native_source(loop_controls [=[using std
func main() {
    hits: int = 0
    outer: for i := 0; i < 10; i++ {
        for j := 0; j < 10; j++ {
            if i == 1 && j == 2 {
                outer.continue
            }
            if i == 3 && j == 4 {
                outer.break
            }
            hits++
        }
    }
    println(hits)

    sum: int = 0
    restarted: bool = false
    for i := 0; i < 5; i++ {
        loop.limit = 4
        if i == 1 {
            loop.skip(1)
        }
        if i == 2 && !restarted {
            restarted = true
            i = 0
            loop.restart
        }
        sum += i
    } else {
        sum += 1000
    }
    println(sum)

    count: int = 0
    while true {
        count++
        loop.break_if(count == 5)
    }
    println(count)
}
]=])

# Overflow error preserves exact line/column diagnostic
test_native_source(overflow_error [=[using std
func main() {
    x: int32 = 2147483647
    y: int32 = x + 1
    println(y)
}
]=])

# Wide integers, decimal, any, auto
test_native_source(wide_and_dynamic [=[using std
using std.types
func main() {
    a: int128 = 1000000000000000000000000
    b: int128 = 234567890123456789012345
    println(a + b)
    d: decimal = to_decimal(1.25)
    println(d + to_decimal(2.75))
    dyn: any = 42
    inferred := dyn
    println(type_of(inferred), " ", inferred)
    dyn = "hello"
    println(type_of(dyn), " ", dyn)
}
]=])

# All 10 integer widths: boundaries, arithmetic, promotion, mixed comparisons, power
test_native_source(all_integer_widths [=[using std
using std.types
func main() {
    i8: int8 = -128
    i16: int16 = -32768
    i32: int32 = -2147483648
    i64: int64 = -9223372036854775808
    i128: int128 = -170141183460469231731687303715884105728
    u8: uint8 = 255
    u16: uint16 = 65535
    u32: uint32 = 4294967295
    u64: uint64 = 18446744073709551615
    u128: uint128 = 340282366920938463463374607431768211455
    println(i8 + 1, " ", i16 + 1, " ", i32 + 1, " ", i64 + 1)
    println(i128 + 1)
    println(u8 - 1, " ", u16 - 1, " ", u32 - 1, " ", u64 - 1)
    println(u128 - 1)
    println(u64 / 3, " ", u64 % 3)
    println(i8 < u8, " ", i64 < u64, " ", u8 > i8)
    println(to_int8(-128.9), " ", to_uint8(255.9), " ", to_uint16(1000))
    p: int64 = 3
    println(p ^ 5)
    println(type_of(i8), " ", type_of(i16), " ", type_of(u8), " ", type_of(u16), " ", type_of(u64), " ", type_of(i128), " ", type_of(u128))
}
]=])

# Overflow / underflow parity errors across widths
test_native_source(int8_overflow_err [=[using std
func main() {
    a: int8 = 127
    println(a + a)
}
]=])

test_native_source(uint8_underflow_err [=[using std
func main() {
    a: uint8 = 2
    b: uint8 = 5
    println(a - b)
}
]=])

test_native_source(uint64_overflow_err [=[using std
func main() {
    m: uint64 = 18446744073709551615
    println(m + 1)
}
]=])

test_native_source(int128_div_overflow_err [=[using std
func main() {
    m: int128 = -170141183460469231731687303715884105728
    println(m / -1)
}
]=])

# Floating-point, decimal precision, and char/string concat
test_native_source(float_decimal_strings [=[using std
using std.types
func main() {
    f: float = 1.5f
    f = (f * 2.0f) + 0.5f
    d: double = 1.25
    d /= 0.5
    println(f, " ", d)
    a: decimal = 0.123456789012345678m
    b: decimal = 0.1m + 0.2m
    c: decimal = to_decimal(2) / to_decimal(3)
    println(a, " ", b, " ", c, " ", -b, " ", a > b)
    s: string = "hi"
    ch: char = '!'
    println("{} {} {}", s + ch, ch + s, ch + ch)
    s += ch
    println(s)
}
]=])

test_native_source(float_overflow_err [=[using std
using std.types
func main() {
    x: float = max_value(float)
    println(x * 2)
}
]=])

test_native_source(decimal_overflow_err [=[using std
using std.types
func main() {
    x: decimal = max_value(decimal)
    println(x + 1)
}
]=])

# Specialized typed arrays across primitive types + 2D/3D nested COW
test_native_source(typed_arrays_all [=[using std
func main() {
    a8: int8[] = [1, -2, 127]
    a8copy := a8
    a8copy[0] = 42
    a8.append(-5)
    println(a8[0], ",", a8[3], ",", a8copy[0], ",", a8.length)

    au8: uint8[] = [0, 128, 255]
    au8.append(10)
    println(au8[2], ",", au8[3])

    af: float[] = [1.5f, 2.5f]
    af.append(3.0f)
    println(af[0] + af[1] + af[2])

    ad: decimal[] = [0.1m, 0.2m]
    ad.append(0.3m)
    println(ad[0] + ad[1] + ad[2])

    ab: bool[] = [true, false]
    ab.append(true)
    println(ab[0], ",", ab[1], ",", ab[2])

    as: string[] = ["hello", "rift"]
    asCopy := as
    asCopy[1] = "native"
    println("{},{}", as[1], asCopy[1])

    ai128: int128[] = []
    ai128.append(100000000000000000000000)
    ai128.append(-5)
    ai128.append(7)
    println(ai128[0] + ai128[2])

    cube: int16[][][] = [[[1, 2], [3, 4]], [[5, 6], [7, 8]]]
    cubeCopy := cube
    cubeCopy[1][0][1] = 99
    println(cube[1][0][1], ",", cubeCopy[1][0][1])
}
]=])

# Uninitialized variable runtime check parity
test_native_source(uninit_var_err [=[using std
func main() {
    x: int32
    println(x + 1)
}
]=])

# Const semantics and optimizer edge cases (division by zero must NOT be folded away!)
test_native_source(const_and_opt_edges [=[using std
func main() {
    const k: int = 12 * 3 + 4
    c: bool = (5 > 2) && (1 < 3)
    if c {
        println(k * 1 + 0, ",", k - k)
    } else {
        println(999)
    }
    arr: int[] = [10, 20, 30]
    println(arr.length)
}
]=])

test_native_source(div_by_zero_err [=[using std
func main() {
    x: int = 10
    y: int = 0
    println(x / y)
}
]=])

# Exhaustive loop control semantics (nested, restart preserves skip, post break, while else)
test_native_source(loop_controls_exhaustive [=[using std
func main() {
    index := 0
    restarted := false
    for index < 6; index++ {
        if index == 0 && !restarted {
            restarted = true
            loop.skip(2)
            loop.restart
        }
        println(index, ":", loop.iteration)
    } else {
        println("should_not_run")
    }

    total := 0
    outer: for i := 0; i < 3; i++ {
        outer.limit = 3
        for j := 0; j < 3; j++ {
            loop.limit = 3
            total += outer.iteration + loop.iteration
            if outer.iteration == outer.limit && loop.iteration == 1 {
                outer.break
            }
        }
    }
    println(total)

    wc := 0
    while wc < 3 {
        wc++
        loop.continue
    } else {
        println("while_else_{}", wc)
    }

    pc := 0
    for pc < 5; loop.break {
        pc++
    } else {
        println("must_not_run")
    }
    println("pc_{}", pc)
}
]=])

# Dynamic `any` arithmetic, comparisons, and boolean operations
test_native_source(dynamic_any_parity [=[using std
using std.types
func invert(v: any) -> bool {
    return !v
}
func inspect(v: any) {
    println(type_of(v), " ", size_of(v))
}
func main() {
    x: int16 = 12
    inspect(x)
    println(invert(true))
    a: any = 10
    a += 5
    println(type_of(a), " ", a)
    b: any = "foo"
    b = "foobar"
    println(type_of(b), " ", b)
    c: any = [1, 2]
    d := c
    println(type_of(d), " ", d)
}
]=])

# IR dump & validation smoke test
execute_process(
    COMMAND "${RIFT_EXECUTABLE}" --emit-ir "${RIFT_SOURCE_ROOT}/examples/example-3.rift"
    RESULT_VARIABLE ir_status
    OUTPUT_VARIABLE ir_stdout
    ERROR_VARIABLE ir_stderr
)
if(NOT "${ir_status}" STREQUAL "0")
    message(FATAL_ERROR "emit-ir failed (exit ${ir_status}): ${ir_stderr}")
endif()
string(FIND "${ir_stdout}" "B0:" has_b0)
if(has_b0 EQUAL -1)
    message(FATAL_ERROR "emit-ir output missing basic block B0:\n${ir_stdout}")
endif()
