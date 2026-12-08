# Compile-check fixture for cmake.protocol_compile_checks.
#
# The protocol table DSL (lumex/core/protocol/dsl) must refuse a table it
# cannot generate with the message of its own check. Every
# LUMEX_PROTOCOL_BAD_CASE in check.cpp must fail to compile with that
# message, and LUMEX_PROTOCOL_GOOD_CASE (the same rows, valid) must compile:
#   1 a row with fewer field names than fields
#   2 a row with more field names than fields
#   3 a layout with fewer names than fields
#   4 a row identifier that is a platform macro name (DELETE) without X_AS
#   5 the same in LUMEX_PROTOCOL_CHECK_IDENTIFIERS (ERROR)
#   6 a layer row named after a platform macro (min)
#   7 two reply types
#   8 an option given twice
#   9 a value that is no option
#  10 a type that is no field in a field group
#  11 get_option of an option the row does not have
#  12 accepted_in with enumerators of two enumerations
#  13 a field with two scales
#  14 a row identifier that is a C++ keyword (delete)
#  15 a row identifier that is a macro of the translation unit
#  16 a field group naming a type hidden by a vocabulary word (stream)
#  17 a reply naming a vocabulary word (level)
#  18 a reply naming the row's own type (row status, layout status_t)
#  19 a reply that is no field, layout or reply kind
#  20 a misaligned row of binary_layout<natural_alignment<0> >
#  21 a floating field in a decimal fixed-width layout
#  22 an optional tail that is not the last field
#  23 the reply of a row without reply
#  24 a reply kind of the dialogue decoded by the core
#  25 a request with the wrong number of arguments
#  26 two parts of a split sharing a bit
#  27 a fractional argument for an integer field without scale
#  28 a header vocabulary that does not derive from dsl::vocabulary
#  29 a layout that names itself among its fields
#  30 a registry key given an enumerator of another registry
#  31 two rows with one integer key on the wire, asked for the index
#  32 a registry row with two types
#  33 a registry row named after a platform macro without P_AS
#  34 a registry value given a string
#  35 the index of a binary layer without a key width or a key reader
#  36 a registry with a floating entry used by registry_value_
#  37 a header whose write_header is private
#  38 a header whose write_header has the wrong parameters
#  39 a header whose write_header is no static member
#  40 a tokenized layer whose header names write_header
#  41 dispatch_message on a layer without a key reader
#  42 encode_message on a layer whose key reader has no writer twin
#  43 a reply kind whose describe hook has the wrong parameters
#  44 a reply kind whose text is no static function
#  45 an option of another layer whose text is no member function
#  46 a vocabulary whose protocol check is no member template
#  47 a vocabulary whose protocol check refuses the table
#  48 an option of another layer named like a key of the core options
#  49 an option of another layer whose option_repeats is no type
#  50 a scenario sending a dangerous row without confirm
#  51 a scenario with confirm on a row that is not dangerous
#  52 a scenario sending a row of another protocol
#  53 a scenario expecting a row of another protocol
#  54 a scenario branching on a row of another protocol
#  55 a scenario branching on a reply kind of the dialogue
#  56 a scenario waiting for a state that is no integer or enumerator
#  57 a field name that is a C++ keyword (a layout)
#  58 a field name that is a platform macro name (a row)
#  59 field::get<I> past the last field of a value
#  60 a field name that is a macro of the translation unit (conforming
#     preprocessors)
#  61 a row of six parts (conforming preprocessors)
#  62 a row of eight parts (conforming preprocessors)
#  63 an X_AS row of seven parts (conforming preprocessors)
#  64 a names group without parentheses (conforming preprocessors)
#  65 a field group without parentheses (conforming preprocessors)
#  66 a negative timeout
#  67 a negative number of retries
#  68 an escaped field name whose identifier is a C++ keyword
#  69 a misplaced 2-byte field inside a named layout, natural_alignment
#  70 a name written in quotes (a layout)
#  71 a name written in quotes (a row)
#  72 a field named lumex_layout (a layout)
#  73 a field named lumex_command (a row)
#  74 a field named lumex_value (a layout)
#  75 a field named LumexRecord (a layout)
#  76 a field named lumex_request_value (a row)
#  77 an escaped name of one element
#  78 an escaped name of three elements
#  79 an escaped name whose second element is not a string
#  80 a layout of 61 names
#  81 a row of 61 names
#  82 a field name that is a macro of the translation unit (a row; conforming
#     preprocessors)
#  83 a reply group without parentheses (conforming preprocessors)
#  84 an options group without parentheses (conforming preprocessors)
#  85 a timeout over 32 bits
#  86 a negative stream interval
#  87 a number of retries over 32 bits
#  88 a row of five parts (conforming preprocessors)
#  89 a row of four parts (conforming preprocessors)
#  90 a row of two parts (conforming preprocessors)
#  91 a row of one part (conforming preprocessors)
#  92 an X_AS row of three parts (conforming preprocessors)
#  93 a names group of macros in a row whose other parts hold commas, quotes
#     and brackets (conforming preprocessors)
# The cases 57 to 68 and 70 to 93 must fail first with the message of the
# library: the first error line of the output (the first line with `error:` or
# `error C<n>:`, not the echoed command line) matches the regex of the case;
# the cases 80 and 81 have no other error.
# The shape checks (60 to 65, 82 to 84 and 88 to 93)
# run on conforming preprocessors only: with MSVC they are not run, because
# the fixture does not pass /Zc:preprocessor (the traditional preprocessor
# keeps today's behaviour: no check).
# The compiler's messages are matched in English. Everything runs at
# configure time (try_compile), at C++11 (MSVC: C++14, its lowest) and C++20.

cmake_minimum_required(VERSION 3.16)
project(LumexProtocolCompileChecks LANGUAGES CXX)

if(NOT LUMEX_SOURCE_DIR)
    message(FATAL_ERROR "pass -DLUMEX_SOURCE_DIR=<LumexLib checkout>")
endif()

set(ENV{LC_ALL} C)
set(ENV{LANGUAGE} C)

set(_source "${CMAKE_CURRENT_SOURCE_DIR}/check.cpp")
# The DSL is header-only; the error category is not used here, so the
# headers compile without the library.
set(_includes "${LUMEX_SOURCE_DIR}")
if(MSVC)
    set(_werror /WX /Zc:__cplusplus /permissive- /EHsc)
    set(_all_standards 14 20)
else()
    set(_werror -Werror)
    set(_all_standards 11 20)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # A --gcc-toolchain flag of the calling tree is unused when compiling.
        list(APPEND _werror -Wno-unused-command-line-argument)
    endif()
endif()

# _lumex_case(<n> "<regex of the message>")
set(_cases "")
function(_lumex_case number regex)
    set(_cases ${_cases} ${number} PARENT_SCOPE)
    set(_case_regex_${number} "${regex}" PARENT_SCOPE)
endfunction()

set(_names_regex "has a different number of field names than fields")
set(_macro_regex "is the name of a platform macro")
_lumex_case(1 "row SET_LEVEL ${_names_regex}")
_lumex_case(2 "row SET_LEVEL ${_names_regex}")
_lumex_case(3 "layout bad_layout ${_names_regex}")
_lumex_case(4 "row identifier DELETE ${_macro_regex}")
_lumex_case(5 "row identifier ERROR ${_macro_regex}")
_lumex_case(6 "row identifier min ${_macro_regex}")
_lumex_case(7 "a reply group holds at most one type")
_lumex_case(8 "a row option is given twice")
_lumex_case(9 "a row option must be timeout")
_lumex_case(10 "every element of a field group must be a field type")
_lumex_case(11 "get_option of an option the row does not have")
_lumex_case(12 "takes enumerators of one enumeration")
_lumex_case(13 "give scale<> at most once")
_lumex_case(14 "row identifier delete is a C\\+\\+ keyword")
_lumex_case(15 "row identifier WIDGET_CODE is a macro in this translation unit")
_lumex_case(16 "field group of the row PING names a word of the table vocabulary")
_lumex_case(17 "reply of the row PING names a word of the table vocabulary")
_lumex_case(18 "reply of the row status names the row's own type status_t")
_lumex_case(19 "reply of the row PING is not a field, a layout or a reply kind")
_lumex_case(20 "a 2-byte field is not at an even offset")
_lumex_case(21 "a floating field in a decimal fixed-width layout")
_lumex_case(22 "optional_tail_ must be the last field of its group")
_lumex_case(23 "the row has no reply")
_lumex_case(24 "is a reply kind of the dialogue")
_lumex_case(25 "give one argument per field of the row")
_lumex_case(26 "two parts of split_<Word, ...> share a bit")
_lumex_case(27 "an integer field without scale<> takes an integer")
_lumex_case(28 "the lumex_vocabulary of a header derives from dsl::vocabulary")
_lumex_case(29 "a field of the layout node_t names its own type")
_lumex_case(30 "a registry_key_ takes an enumerator of its own registry")
_lumex_case(31 "two rows of the protocol have the same integer key on the wire")
_lumex_case(32 "the type group of a row holds exactly one field")
_lumex_case(33 "row identifier DELETE ${_macro_regex}")
_lumex_case(34 "a registry_value_ takes an engineering value")
_lumex_case(35 "names the width of the key on the wire")
_lumex_case(36 "every entry of the registry has an integer")
set(_header_regex "names write_header, but not as an accessible static")
_lumex_case(37 "${_header_regex}")
_lumex_case(38 "${_header_regex}")
_lumex_case(39 "${_header_regex}")
_lumex_case(40 "a tokenized layer writes its key itself")
_lumex_case(41 "the layer has no key reader")
_lumex_case(42 "the key reader of the layer has no writer twin")
_lumex_case(43 "the reply kind names lumex_describe_reply, but not as")
_lumex_case(44 "the reply kind names lumex_reply_text, but not as")
_lumex_case(45 "the option names view_text, but not as")
_lumex_case(46 "the vocabulary names lumex_check_protocol, but not as")
_lumex_case(47 "the vocabulary of the protocol refuses its table")
_lumex_case(48 "is a constexpr name other than the keys of the core")
_lumex_case(49 "the option names option_repeats, but not")
_lumex_case(50 "send<Row> of a dangerous row needs confirm")
_lumex_case(51 "confirm on a row that is not dangerous")
_lumex_case(52 "send<Row>: Row is a row of the protocol of the scenario")
_lumex_case(53 "expect<Row>: Row is a row of the protocol of the scenario")
_lumex_case(54 "branch_on_reply<Row>: Row is a row of the protocol of the scenario")
_lumex_case(55 "branch_on_reply<Row>: the reply of Row is a field or a layout")
_lumex_case(56 "wait_state \\(state\\): the state is an integer or an enumerator")

_lumex_case(57 "the field name delete of the layout keyword_layout is a C\\+\\+ keyword")
_lumex_case(58 "the field name major of the row SET is the name of a platform macro")
_lumex_case(59 "field::get<I>: the index is past the last field")
_lumex_case(60 "a field name of the layout macro_layout is a macro of this translation unit")
_lumex_case(61 "the row SET has 6 part\\(s\\); a row is X \\(id, key")
_lumex_case(62 "the row SET has 8 part\\(s\\); a row is X \\(id, key")
_lumex_case(63 "the row SET has 7 part\\(s\\); a row is X_AS \\(id")
_lumex_case(64 "the row SET: the field name group is not in parentheses")
_lumex_case(65 "the row SET: the field group is not in parentheses")
_lumex_case(66 "the row PING: timeout, retries and stream take a value from 0")
_lumex_case(67 "the row PING: timeout, retries and stream take a value from 0")
_lumex_case(68 "the field name delete of the layout escaped_keyword_layout is a C\\+\\+ keyword")
_lumex_case(69 "a 2-byte field is not at an even offset")
_lumex_case(70 "the field name .mode. of the layout quoted_layout is in quotes")
_lumex_case(71 "the field name .mode. of the row SET is in quotes")
_lumex_case(72 "the field name lumex_layout of the layout reserved_layout is a name of the value type")
_lumex_case(73 "the field name lumex_command of the row SET is a name of the value type")
_lumex_case(74 "the field name lumex_value of the layout reserved_layout is a name of the value type")
_lumex_case(75 "the field name LumexRecord of the layout reserved_layout is a name of the value type")
_lumex_case(76 "the field name lumex_request_value of the row SET is a name of the value type")
_lumex_case(77 "the field name \\(major_\\) of the layout escape_layout is not \\(identifier")
_lumex_case(78 "the field name \\(major_, .major., level\\) of the layout escape_layout is not \\(identifier")
_lumex_case(79 "the second element of the field name \\(major_, major\\) of the layout escape_layout is not a string")
_lumex_case(80 "a names group holds at most 60 names \\(the layout long_layout has more\\)")
_lumex_case(81 "a names group holds at most 60 names \\(the row SET has more\\)")
_lumex_case(82 "a field name of the row SET is a macro of this translation unit")
_lumex_case(83 "the row SET: the reply group is not in parentheses")
_lumex_case(84 "the row SET: the option group is not in parentheses")
_lumex_case(85 "the row PING: timeout, retries and stream take a value from 0")
_lumex_case(86 "the row PING: timeout, retries and stream take a value from 0")
_lumex_case(87 "the row PING: timeout, retries and stream take a value from 0")
_lumex_case(88 "the row SET has 5 part\\(s\\); a row is X \\(id, key")
_lumex_case(89 "the row SET has 4 part\\(s\\); a row is X \\(id, key")
_lumex_case(90 "the row SET has 2 part\\(s\\); a row is X \\(id, key")
_lumex_case(91 "the row SET has 1 part\\(s\\); a row is X \\(id, key")
_lumex_case(92 "the row SET has 3 part\\(s\\); a row is X_AS \\(id")
_lumex_case(93 "a field name of the row SET is a macro of this translation unit")

# What must fail first with the library's own message, and what needs a
# conforming preprocessor.
set(_first_error_cases 57 58 59 60 61 62 63 64 65 66 67 68 70 71 72 73 74 75 76 77 78 79 80 81 82 83 84 85 86 87 88 89 90 91 92 93)
set(_conforming_only_cases 60 61 62 63 64 65 82 83 84 88 89 90 91 92 93)
# The cases whose message is the only error: a group of 61 names is read like
# any other, so the compiler has nothing to add.
set(_single_error_cases 80 81)

function(_lumex_protocol_try result_var tag standard)
    try_compile(_ok "${CMAKE_BINARY_DIR}/try_${tag}"
        SOURCES "${_source}"
        CMAKE_FLAGS "-DINCLUDE_DIRECTORIES=${_includes}"
        COMPILE_DEFINITIONS ${_werror} ${ARGN}
        CXX_STANDARD ${standard}
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        OUTPUT_VARIABLE _output)
    set(${result_var} ${_ok} PARENT_SCOPE)
    set(${result_var}_OUTPUT "${_output}" PARENT_SCOPE)
endfunction()

set(_checked 0)
foreach(_std IN LISTS _all_standards)
    set(_tag "cxx${_std}")
    _lumex_protocol_try(_good good_${_tag} ${_std} -DLUMEX_PROTOCOL_GOOD_CASE)
    if(NOT _good)
        message(FATAL_ERROR
            "LUMEX_PROTOCOL_GOOD_CASE (${_tag}) must compile\n${_good_OUTPUT}")
    endif()

    foreach(_case IN LISTS _cases)
        if(MSVC AND _case IN_LIST _conforming_only_cases)
            continue()
        endif()
        _lumex_protocol_try(_bad bad_${_case}_${_tag} ${_std}
                            -DLUMEX_PROTOCOL_BAD_CASE=${_case})
        if(_bad)
            message(FATAL_ERROR
                "LUMEX_PROTOCOL_BAD_CASE=${_case} (${_tag}) compiled; the "
                "check that should reject it is missing")
        endif()
        # The case must fail with the message of its own check, not because
        # check.cpp has a typo.
        if(NOT _bad_OUTPUT MATCHES "${_case_regex_${_case}}")
            message(FATAL_ERROR
                "LUMEX_PROTOCOL_BAD_CASE=${_case} (${_tag}) failed, but "
                "not with /${_case_regex_${_case}}/\n${_bad_OUTPUT}")
        endif()
        # The first error is the library's message, not a cascade of the
        # compiler: the first line that holds `error:` (or `error C<n>:`) must
        # match the regex of the case. The echoed command line holds the
        # names of the macros, so a looser pattern would match it.
        if(_case IN_LIST _first_error_cases)
            string(REGEX MATCH "[^\n]*(error:|error C[0-9]+:)[^\n]*" _first
                "${_bad_OUTPUT}")
            if(NOT _first MATCHES "${_case_regex_${_case}}")
                message(FATAL_ERROR
                    "LUMEX_PROTOCOL_BAD_CASE=${_case} (${_tag}): the first "
                    "error is not /${_case_regex_${_case}}/: ${_first}")
            endif()
        endif()
        if(_case IN_LIST _single_error_cases)
            string(REGEX MATCHALL "error:|error C[0-9]+:" _all_errors
                "${_bad_OUTPUT}")
            list(LENGTH _all_errors _error_count)
            if(NOT _error_count EQUAL 1)
                message(FATAL_ERROR
                    "LUMEX_PROTOCOL_BAD_CASE=${_case} (${_tag}): ${_error_count} "
                    "errors, expected the one of the library\n${_bad_OUTPUT}")
            endif()
        endif()
        math(EXPR _checked "${_checked} + 1")
    endforeach()
endforeach()

message(STATUS "protocol compile checks: ${_checked} rejected cases as expected")
