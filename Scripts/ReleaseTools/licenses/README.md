# Runtime license texts

These inputs are for compiler libraries copied into the distribution. The packaging script lists the actual file names next to the texts it selected. The default texts cover these builds.

- GNU libstdc++, libgcc_s, libatomic and libgomp use the GNU General Public License version 3 and the GCC Runtime Library Exception version 3.1. The inputs are the GPL-3 text and the exception reproduced in the Debian gcc-8 copyright file. The upstream files are `COPYING3` and `COPYING.RUNTIME` in GCC.
- LLVM libc++, libc++abi and LLVM libunwind use Apache License 2.0 with the LLVM exceptions. The inputs are the Apache-2.0 text and the exception section of the Debian llvm-toolchain-19 copyright file.
- The MinGW-w64 winpthreads notice and its referenced Expat and BSD terms come from the winpthreads entries of the Debian mingw-w64 copyright file.

Check the toolchain used to make the package. For a different runtime or a distribution with its own notices, set the environment variable `LUMEX_RUNTIME_LICENSE_DIR` to a directory of complete texts, one per runtime, named after the library with `.txt` appended, for example `libunwind.so.1.txt`. With this override every staged runtime needs its own file. A library supplied by the system and absent from the distribution needs no input.
