import os

from conan import ConanFile
from conan.errors import ConanException
from conan.tools.build import can_run
from conan.tools.cmake import CMake, cmake_layout


class LumexLibTestConan(ConanFile):
    settings = "os", "arch", "compiler", "build_type"
    generators = "CMakeDeps", "CMakeToolchain"

    def layout(self):
        cmake_layout(self)

    def requirements(self):
        self.requires(self.tested_reference_str)

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def test(self):
        package = self.dependencies["lumex-core"].package_folder
        vendor = os.path.join(package, "include", "lumex", "3rdparty")
        for header in (("asio", "asio.hpp"),
                       ("boost_context", "boost", "context", "fiber.hpp")):
            path = os.path.join(vendor, *header)
            if not os.path.isfile(path):
                raise ConanException("the package has no " + path)
        for name in os.listdir(vendor):
            if name not in ("asio", "boost_context", "hidapi"):
                raise ConanException("unexpected vendored dependency: " + name)
        hidapi = os.path.join(vendor, "hidapi")
        if ((self.settings.os == "Windows" or os.path.isdir(hidapi))
                and not os.path.isfile(os.path.join(hidapi, "hidapi.h"))):
            raise ConanException("the package has no hidapi.h in " + hidapi)

        # The package carries the sources of the examples and the helper they
        # include: share/examples/<module>/CMakeLists.txt builds against it.
        share = os.path.join(package, "share")
        for relative in (("examples", "cmake", "LumexExampleHelpers.cmake"),
                         ("examples", "span", "CMakeLists.txt"),
                         ("benchmarks", "README.md"),
                         ("LumexLib", "LICENSE")):
            path = os.path.join(share, *relative)
            if not os.path.isfile(path):
                raise ConanException("the package has no " + path)
        for directory in (os.path.join(share, "LumexLib"), os.path.join(package, "licenses")):
            collector = os.path.join(directory, "collect_licenses.cmake")
            self.run(f'cmake -Dcheck=ON -P "{collector}"')
        if can_run(self):
            cmd = os.path.join(self.cpp.build.bindir, "lumex_consumer")
            self.run(cmd, env="conanrun")
