#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "common/measure.hpp"
#include "lumex/core/interprocess/LumexInterprocess"
#include "read_stream.hpp"

namespace
{
using lock_type = lumex::core::interprocess::lock::interprocess_lock;

char const directory[] = "lumex-payload";
char const filename[] = "lumex-payload/owner.bin";

// Claim both names exclusively, even when invoked outside the Python runner.
class fixture
{
public:
  fixture ()
  {
#if defined(_WIN32)
    if (!CreateDirectoryA (directory, nullptr))
#else
    if (::mkdir (directory, 0700) != 0)
#endif
      throw std::runtime_error ("Cannot create fresh payload directory");
  }

  fixture (fixture const &) = delete;
  fixture (fixture &&) = delete;
  fixture &operator= (fixture const &) = delete;
  fixture &operator= (fixture &&) = delete;

  ~fixture ()
  {
    cleanup ();
  }

  void
  write_payload (std::string const &bytes)
  {
#if defined(_WIN32)
    HANDLE const file = CreateFileA (filename, GENERIC_WRITE, 0, nullptr,
                                     CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
      throw std::runtime_error ("Cannot create fresh payload file");
    owns_file_ = true;
    DWORD count = 0;
    bool const complete = WriteFile (file, bytes.data (),
                                     static_cast<DWORD> (bytes.size ()), &count,
                                     nullptr)
                          && count == bytes.size ();
    bool const closed = CloseHandle (file) != 0;
#else
    int const file = ::open (filename, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0)
      throw std::runtime_error ("Cannot create fresh payload file");
    owns_file_ = true;
    bool const complete = ::write (file, bytes.data (), bytes.size ())
                          == static_cast<ssize_t> (bytes.size ());
    bool const closed = ::close (file) == 0;
#endif
    if (!complete || !closed)
      throw std::runtime_error ("Cannot write complete payload");
  }

  bool
  cleanup ()
  {
    if (!active_)
      return true;
    active_ = false;
#if defined(_WIN32)
    bool const removed = !owns_file_ || DeleteFileA (filename);
    return RemoveDirectoryA (directory) && removed;
#else
    bool const removed = !owns_file_ || ::unlink (filename) == 0;
    return ::rmdir (directory) == 0 && removed;
#endif
  }

private:
  bool active_ = true;
  bool owns_file_ = false;
};

std::uint64_t
token (std::string const &text, std::size_t i)
{
  if (text.empty ())
    throw std::runtime_error ("Empty payload");
  return (static_cast<std::uint64_t> (text.size ()) << 8)
         | static_cast<unsigned char> (text.at (i % text.size ()));
}

void
run (char const *name, std::size_t size, std::size_t iterations)
{
  std::string bytes (size, '\0');
  for (std::size_t i = 0; i < size; ++i)
    bytes.at (i) = static_cast<char> (i % 127U);

  fixture sample;
  sample.write_payload (bytes);
  lock_type::path_t const path (filename);
  std::string const stream_path (filename);
  std::string const expected = bytes.substr (0, 65536U);
  auto const result = lock_type::read_payload (path);
  auto const reference = bench::read_stream (stream_path.c_str ());
  if (!result || result.value () != expected || reference != expected)
    throw std::runtime_error ("Payload mismatch");

  auto const read = [&path] (std::size_t i) {
    return token (lock_type::read_payload (path).value (), i);
  };
  auto const stream = [&stream_path] (std::size_t i) {
    return token (bench::read_stream (stream_path.c_str ()), i);
  };
  bench::compare (name, size, iterations, "Lumex", result.value ().capacity (),
                  read, "ifstream", reference.capacity (), stream);
  if (!sample.cleanup ())
    throw std::runtime_error ("Cannot remove payload fixture");
}
} // namespace

int
main ()
try
  {
    run ("read-64", 64, 1024);
    run ("read-capped", 65537, 256);
  }
catch (std::exception const &error)
  {
    std::cerr << error.what () << '\n';
    return 1;
  }
