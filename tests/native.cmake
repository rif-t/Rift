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
