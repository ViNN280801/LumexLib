#include "lumex/applied/logger/LumexLogger"

#ifndef LUMEX_STATIC
#error "The installed logger must disable DLL imports on its own"
#endif

int
main ()
{
  using lumex::applied::logger::logger::LumexLogger;
  return LumexLogger::get_instance ().get_trigger_file_name ().empty () ? 1
                                                                        : 0;
}
