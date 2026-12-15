include("${CMAKE_CURRENT_LIST_DIR}/test_helpers.cmake")

run_rift_case(conversion_boundaries [=[using std
using std.types
func main() {
    low: int128 = -170141183460469231731687303715884105728
    high: uint128 = 340282366920938463463374607431768211455
    println(to_int8(-128.9))
    println(to_uint8(255.9))
    println(to_int128(-170141183460469231731687303715884105728.0))
    println(low)
    println(high)
}
]=] 0 "-128\n255\n-170141183460469231731687303715884105728\n-170141183460469231731687303715884105728\n340282366920938463463374607431768211455\n")

run_rift_case_contains(conversion_overflow [=[using std
using std.types
func main() { println(to_uint128(340282366920938463463374607431768211456.0)) }
]=] 1 "outside the 128-bit integer range")

run_rift_case(unsigned_subtraction [=[using std
func main() {
    left: uint8 = 5
    right: uint8 = 3
    result: uint8 = left - right
    println(result)
}
]=] 0 "2\n")

run_rift_case_contains(unsigned_subtraction_underflow [=[using std
func main() {
    left: uint8 = 3
    right: uint8 = 5
    result: uint8 = left - right
    println(result)
}
]=] 1 "Unsigned integer underflow")

run_rift_case(unsigned_compound_decrement [=[using std
func main() {
    value: uint8 = 5
    value -= 1
    value--
    println(value)
}
]=] 0 "3\n")

run_rift_case_contains(unsigned_negation [=[using std
func main() {
    value: uint8 = 3
    println(-value)
}
]=] 1 "Unsigned integer values cannot be negated")

run_rift_case(uint64_maximum [=[using std
func main() {
    maximum: uint64 = 18446744073709551615
    println(maximum)
}
]=] 0 "18446744073709551615\n")

run_rift_case(uint64_native_width_arithmetic [=[using std
func main() {
    maximum: uint64 = 18446744073709551615
    value: uint64 = 4294967295
    println(maximum / 3)
    println(maximum % 3)
    println(value * value)
}
]=] 0 "6148914691236517205\n0\n18446744065119617025\n")

run_rift_case(scalar_integer_width_boundaries [=[using std
func main() {
    min8: int8 = -128
    min16: int16 = -32768
    min32: int32 = -2147483648
    min64: int64 = -9223372036854775808
    min128: int128 = -170141183460469231731687303715884105728
    max8: uint8 = 255
    max16: uint16 = 65535
    max32: uint32 = 4294967295
    max64: uint64 = 18446744073709551615
    max128: uint128 = 340282366920938463463374607431768211455
    wideLeft: int128 = 4294967296
    wideRight: int128 = 4294967296
    println(min8 + 1)
    println(min16 + 1)
    println(min32 + 1)
    println(min64 + 1)
    println(min128 + 1)
    println(max8 - 1)
    println(max16 - 1)
    println(max32 - 1)
    println(max64 - 1)
    println(max128 - 1)
    println(wideLeft * wideRight)
    println(min64 < min64 + 1)
}
]=] 0 "-127\n-32767\n-2147483647\n-9223372036854775807\n-170141183460469231731687303715884105727\n254\n65534\n4294967294\n18446744073709551614\n340282366920938463463374607431768211454\n18446744073709551616\ntrue\n")

run_rift_case_contains(signed_width_overflow [=[using std
func main() {
    value: int8 = 127
    println(value + value)
}
]=] 1 "Integer overflow for int8")

run_rift_case_contains(signed_int64_fast_path_overflow [=[using std
func main() {
    maximum: int64 = 9223372036854775807
    println(maximum + 1)
}
]=] 1 "Integer overflow for int64")

run_rift_case_contains(unsigned_int64_fast_path_overflow [=[using std
func main() {
    maximum: uint64 = 18446744073709551615
    println(maximum + 1)
}
]=] 1 "Integer overflow for uint64")

run_rift_case_contains(signed_int64_multiply_fast_path_overflow [=[using std
func main() {
    maximum: int64 = 9223372036854775807
    println(maximum * 2)
}
]=] 1 "Integer overflow for int64")

run_rift_case(signed_subtract_minimum [=[using std
func main() {
    left: int8 = -5
    right: int8 = -128
    println(left - right)
}
]=] 0 "123\n")

run_rift_case(integer_literal_promotes_to_int [=[using std
func main() {
    value: int8 = 127
    println(value + 1)
}
]=] 0 "128\n")

run_rift_case_contains(signed_division_overflow [=[using std
func main() {
    minimum: int128 = -170141183460469231731687303715884105728
    println(minimum / -1)
}
]=] 1 "Integer overflow for int128")

run_rift_case_contains(unsigned_128_overflow [=[using std
func main() {
    maximum: uint128 = 340282366920938463463374607431768211455
    println(maximum + 1)
}
]=] 1 "128-bit integer overflow")

run_rift_case_contains(unsigned_128_overflow_with_low_carry [=[using std
func main() {
    left: uint128 = 340282366920938463463374607431768211455
    right: uint128 = 340282366920938463444927863358058659841
    println(left + right)
}
]=] 1 "128-bit integer overflow")
