// Built with -fno-exceptions (see CMakeLists.txt): uses at () and operator<<.
#include "lib.hpp"

// Keep the call in this translation unit, outside any shared inline helper.
char
lib_at (lumex::core::string_view::view::lumex_string_view view,
        std::size_t index)
{
  return view.at (index);
}

void
lib_print (std::ostream &out,
           lumex::core::string_view::view::lumex_string_view view)
{
  out << view;
}
