# lumex/core/string/CMakeLists.txt

set(LUMEX_STRING_NAME LumexCore_string)
set(EXPORT_TO LumexCoreTargets)

add_library(${LUMEX_STRING_NAME} INTERFACE)
add_library(lumex::string ALIAS ${LUMEX_STRING_NAME})

target_include_directories(${LUMEX_STRING_NAME} INTERFACE
    $<BUILD_INTERFACE:${LumexLib_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

if(LUMEX_INSTALL)
    install(TARGETS ${LUMEX_STRING_NAME} EXPORT ${EXPORT_TO})

    install(
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/
        DESTINATION include/lumex/core/string
        FILES_MATCHING 
            PATTERN "*.hpp"
            PATTERN "LumexString"
            PATTERN "parse" EXCLUDE
    )

    # Keep the standalone string package usable without expected or fmt.
    if(LUMEX_BUILD_EXPECTED AND LUMEX_BUILD_MATH AND LUMEX_BUILD_STRING_VIEW)
        install(FILES parse/LumexParseNumber.hpp
            DESTINATION include/lumex/core/string/parse)
        if(LUMEX_BUILD_FMT)
            install(FILES parse/LumexNumberDiagnostics.hpp
                DESTINATION include/lumex/core/string/parse)
        endif()
    endif()
endif()
