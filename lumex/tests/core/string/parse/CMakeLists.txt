# The diagnostic adapter has an additional, optional formatting dependency.
set(_parse_links lumex::string lumex::string_view lumex::math lumex::expected)
if(TARGET lumex::fmt)
    list(APPEND _parse_links lumex::fmt)
else()
    set(_parse_exclude LumexNumberDiagnostics.cxx11.tests.cpp)
endif()

lumex_add_standard_suites(StringParse
    MODULE string
    LINK ${_parse_links}
    EXCLUDE ${_parse_exclude}
)
