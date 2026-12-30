# LumexLib/conanfile.py
#
# Conan 2 recipe. Consumers use `find_package(LumexLib)` and link either one
# module target (`lumex::fmt`, `lumex::settings`, ...) or the umbrella
# `lumex::Lumex`. The components below mirror the CMake targets: keep them in
# step with `cmake/LumexModules.cmake` and every module's CMakeLists.txt
# (quality-gates section 10).

import os
import re

from conan import ConanFile
from conan.errors import ConanException
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy, load


class LumexLibConan(ConanFile):
    name = "lumex-core"
    license = "MIT"
    author = "Vladislav Semykin <vladislav.semykin@gmail.com>"
    url = "https://github.com/ViNN280801/LumexCore"
    description = (
        "Modular C++ utility library (C++11 floor; the std::format-style "
        "compile-time check needs C++20): formatting, "
        "strings, logging, settings, JSON, XML, filesystem, time, "
        "diagnostics"
    )
    topics = ("c++", "library", "lumex", "utilities", "format", "xml", "logging")
    package_type = "library"

    # Configuration
    settings = "os", "compiler", "build_type", "arch"
    options = {
        "shared": [True, False],
        "fPIC": [True, False],
        "hid_backend": ["hidraw", "libusb", "off"],
        "with_tests": [True, False],
        "with_docs": [True, False],
    }
    # Shared by default, as LUMEX_BUILD_SHARED_LIBS. Windows static
    # packages also build XML as an archive and disable DLL imports.
    # with_docs puts the Doxygen documentation into share/doc/html (it needs
    # Doxygen in the build environment).
    default_options = {
        "shared": True,
        "fPIC": True,
        "hid_backend": "hidraw",
        "with_tests": False,
        "with_docs": False,
    }
    # Export both sets of sources so the same recipe works with or without
    # with_tests. CMake installs only the dependencies of enabled modules.
    # CMakeRoutines supplies the build helpers. The install rules read the
    # benchmark and example sources. Doxygen uses Doxyfile.in and Scripts/Doxygen.
    # CTest runs the source checks and reads the build scripts and this
    # recipe from the source tree, separate from Conan's recipe directory.
    exports_sources = (
        ".clang-format",
        "CMakeLists.txt",
        "compile.py",
        "conanfile.py",
        "create_release.ps1",
        "create_release.sh",
        "LICENSE",
        "THIRD-PARTY-NOTICES.md",
        "VERSIONING.md",
        "Doxyfile.in",
        "cmake/*",
        "CMakeRoutines/*",
        # A submodule's .git file can contain a local checkout path.
        "!CMakeRoutines/.git",
        "!CMakeRoutines/.git/*",
        "3rdparty/library/*",
        "3rdparty/tests/*",
        "lumex/*",
        "benchmarks/*",
        "Scripts/CodeTools/check_*.py",
        "Scripts/CodeTools/protocol_preprocessor.py",
        "Scripts/Doxygen/*",
        "Scripts/ProtocolTools/*",
        "Scripts/ReleaseTools/*",
    )

    def set_version(self):
        """The version of `project(LumexLib VERSION ...)`."""
        content = load(self, os.path.join(self.recipe_folder, "CMakeLists.txt"))
        match = re.search(r"project\(\s*LumexLib\s+VERSION\s+([0-9.]+)", content)
        if match is None:
            raise ValueError("CMakeLists.txt: no project(LumexLib VERSION ...)")
        self.version = match.group(1)

    def config_options(self):
        if self.settings.os != "Linux":  # type: ignore
            self.options.rm_safe("hid_backend")  # type: ignore
        if self.settings.os == "Windows":  # type: ignore
            self.options.rm_safe("fPIC")  # type: ignore

    def configure(self):
        if self.options.shared:  # type: ignore
            self.options.rm_safe("fPIC")  # type: ignore

    def layout(self):
        cmake_layout(self)

    def generate(self):
        tc = CMakeToolchain(self)
        tc.variables["LUMEX_BUILD_SHARED_LIBS"] = self.options.shared  # type: ignore
        tc.variables["LUMEX_BUILD_TESTS"] = self.options.with_tests  # type: ignore
        tc.variables["LUMEX_BUILD_EXAMPLES"] = False
        tc.variables["LUMEX_BUILD_BENCHMARKS"] = False
        tc.variables["LUMEX_BUILD_DOCUMENTATION"] = self.options.with_docs  # type: ignore
        tc.variables["LUMEX_INSTALL"] = True
        # The sources of the examples and of the benchmarks go to share/examples
        # and share/benchmarks (nothing of either is built).
        tc.variables["LUMEX_INSTALL_EXAMPLES"] = True
        tc.variables["LUMEX_INSTALL_BENCHMARKS"] = True
        # Pass the selection on every configure. A local Conan build can
        # reuse a CMake cache created for another Linux HID package ID.
        if self.settings.os == "Linux":  # type: ignore
            backend = str(self.options.hid_backend)  # type: ignore
            tc.cache_variables["LUMEX_TRANSPORT_WITH_HID"] = backend != "off"
            if backend != "off":
                tc.cache_variables["LUMEX_HIDAPI_BACKEND"] = backend
        # Clang: the profile's compiler.libcxx picks the C++ standard library
        # (the package and its consumers must agree on it).
        if str(self.settings.compiler) in ("clang", "apple-clang"):  # type: ignore
            libcxx = str(self.settings.get_safe("compiler.libcxx") or "")
            if libcxx == "libc++":
                tc.cache_variables["LUMEX_CLANG_STDLIB"] = "LIBCXX"
            elif libcxx in ("libstdc++", "libstdc++11"):
                tc.cache_variables["LUMEX_CLANG_STDLIB"] = "DEFAULT"
        tc.generate()

    def build(self):
        cmake = CMake(self)
        try:
            cmake.configure()
        except ConanException:
            if self.settings.os == "Linux" and self.options.hid_backend != "off":  # type: ignore
                backend = str(self.options.hid_backend)  # type: ignore
                library = "libusb-1.0" if backend == "libusb" else "libudev"
                self.output.info(
                    f"If HID configuration failed, {backend} needs pkg-config and "
                    f"the {library} development files for the target. To build "
                    "without HID, use conan create . -o '&:hid_backend=off'."
                )
            raise
        cmake.build()
        # with_tests compiles the library suite into the build tree. ctest
        # runs here, before package(); the binaries are not installed.
        if self.options.with_tests:  # type: ignore
            cmake.test()

    def package(self):
        # cmake.install () lays out the package: bin/lib/include/dev, the
        # license and the udev rules in share/LumexLib, the sources of the
        # examples and of the benchmarks in share/examples and share/benchmarks
        # (every directory a project that builds against this package), and
        # share/doc/html with with_docs.
        cmake = CMake(self)
        cmake.install()
        # Keep Conan's licenses directory usable on its own. Copy the
        # installed set rather than every LICENSE under the source tree.
        copy(
            self,
            "*",
            src=os.path.join(self.package_folder, "share", "LumexLib"),
            dst=os.path.join(self.package_folder, "licenses"),
            excludes=("udev/*",),
        )

    def _component(self, name, target, libs=None, requires=None):
        """One component per CMake target `lumex::<target>`."""
        component = self.cpp_info.components[name]
        component.set_property("cmake_target_name", "lumex::" + target)
        component.libs = libs or []
        component.requires = requires or []
        # The vendored archives have their own linkage macros. Only a
        # compiled Lumex module carries the Lumex header switch.
        if (libs and not name.startswith("thirdparty_")
                and self.settings.os == "Windows"  # type: ignore
                and not self.options.shared):  # type: ignore
            component.defines.append("LUMEX_STATIC")
        # As the CMake export (cmake/LumexBuild.cmake): Lumex headers test
        # __cplusplus, which MSVC reports as 199711L without this flag.
        if self.settings.compiler == "msvc":  # type: ignore
            component.cxxflags = ["/Zc:__cplusplus"]
        return component

    def package_info(self):
        # Consumers call find_package(LumexLib) and link lumex::<module> or
        # the umbrella lumex::Lumex.
        self.cpp_info.set_property("cmake_file_name", "LumexLib")
        self.cpp_info.set_property("cmake_target_name", "lumex::Lumex")
        # share/ holds the optional parts (examples, benchmarks, doc, udev).
        self.cpp_info.resdirs = ["share"]
        windows = self.settings.os == "Windows"  # type: ignore
        # dladdr moved into libc only in glibc 2.34; older glibc keeps it in
        # libdl (CMake CMAKE_DL_LIBS). Other systems have it in libc.
        linux = self.settings.os == "Linux"  # type: ignore

        # ================= Core components =================
        # Header-only (CMake INTERFACE targets): no libs.
        # The checked integer functions return the library optional.
        self._component("core_math", "math", requires=["core_optional"])
        self._component("core_optional", "optional")
        self._component("core_span", "span")
        self._component("core_smart_ptr", "smart_ptr", requires=["core_utility"])
        # The lock-free engine is built on core/hazard_pointer. The package
        # always builds it, so the soft edge of the CMake target (it links
        # lumex::hazard_pointer and defines LUMEX_ATOMIC_HAS_HAZARD_POINTER
        # only when that target exists) is a plain requirement here.
        # The split-count engine is built on core/smart_ptr (soft edge in
        # CMake, plain requirement here).
        atomic = self._component(
            "core_atomic", "atomic",
            requires=["core_hazard_pointer", "core_smart_ptr"],
        )
        atomic.defines.append("LUMEX_ATOMIC_HAS_HAZARD_POINTER=1")
        atomic.defines.append("LUMEX_ATOMIC_HAS_SMART_PTR=1")
        if not windows:
            # As CMake's Threads::Threads: the lock-based implementation uses
            # std::mutex and std::condition_variable before C++20.
            atomic.system_libs.append("pthread")
        self._component("core_string", "string")
        self._component("core_generators_number", "number_generator")
        utility = self._component(
            "core_utility", "utility", ["LumexCore_utility"],
            ["core_math", "core_optional", "core_span"],
        )
        if windows and self.settings.compiler != "msvc":  # type: ignore
            # MinGW ignores the Windows linker pragmas in the inline
            # debug and dump code, even for a shared utility library.
            utility.system_libs.extend(["dbghelp", "shlwapi"])
        if not windows:
            # As CMake's Threads::Threads: the dump header uses std::thread
            # and pthread_sigmask; glibc before 2.34 keeps them in libpthread.
            utility.system_libs.append("pthread")
        if linux:
            # The debug header calls dladdr from inline code.
            utility.system_libs.append("dl")
        self._component("core_circular_buffer", "circular_buffer",
                        requires=["core_utility"])
        # As the CMake target: the semantic of the build (the default,
        # LUMEX_CONTRACTS_SEMANTIC=ENFORCE) reaches every consumer.
        contracts = self._component("core_contracts", "contracts",
                                    ["LumexCore_contracts"], ["core_utility"])
        contracts.defines.append("LUMEX_CONTRACTS_BUILD_SEMANTIC=enforce")
        self._component("core_expected", "expected", requires=["core_utility"])
        self._component("core_unicode", "unicode", requires=["core_utility"])
        self._component(
            "core_units", "units",
            requires=["core_expected", "core_math", "core_string_view",
                      "core_utility"],
        )
        self._component("core_fmt", "fmt", requires=["core_utility"])
        self._component("core_reflection", "reflection",
                        requires=["core_utility"])

        self._component(
            "core_base64", "base64", ["LumexCore_base64"],
            ["core_utility", "core_span", "core_string_view"],
        )
        self._component("core_crc", "crc", ["LumexCore_crc"],
                        ["core_utility", "core_span", "core_string_view"])
        self._component(
            "core_framing", "framing", ["LumexCore_framing"],
            ["core_contracts", "core_crc", "core_expected", "core_span",
             "core_utility"],
        )
        protocol = self._component(
            "core_protocol", "protocol", ["LumexCore_protocol"],
            ["core_expected", "core_reflection", "core_span",
             "core_string_view", "core_utility"],
        )
        # export_json needs the consumer's nlohmann/json, as applied_json does.
        protocol.defines.append("LUMEX_PROTOCOL_WITH_JSON=1")
        hazard_pointer = self._component(
            "core_hazard_pointer", "hazard_pointer",
            ["LumexCore_hazard_pointer"], ["core_utility", "core_span"],
        )
        if not windows:
            # The slot cache is released by a pthread key destructor.
            hazard_pointer.system_libs.append("pthread")
        self._component(
            "core_environment", "environment", ["LumexCore_environment"],
            ["core_utility"],
        )
        filesystem = self._component(
            "core_filesystem", "filesystem", ["LumexCore_filesystem"],
            ["core_unicode", "core_utility"],
        )
        if windows:
            filesystem.system_libs.append("shlwapi")
        self._component(
            "core_interprocess", "interprocess", ["LumexCore_interprocess"],
            ["core_expected", "core_filesystem", "core_reflection",
             "core_utility"],
        )
        self._component("core_string_view", "string_view")
        self._component(
            "core_time", "time", ["LumexCore_time"], ["core_environment"]
        )
        self._component(
            "core_temporary", "temporary", ["LumexCore_temporary"],
            ["core_environment", "core_filesystem"],
        )
        exceptions = self._component(
            "core_exceptions", "exceptions", ["LumexCore_exceptions"],
            ["core_environment", "core_filesystem", "core_string",
             "core_string_view", "core_time", "core_utility"],
        )
        if windows:
            exceptions.system_libs.append("dbghelp")
        elif linux:
            exceptions.system_libs.append("dl")
        elif self.settings.os == "FreeBSD":  # type: ignore
            # glibc has backtrace () built in; FreeBSD needs libexecinfo.
            exceptions.system_libs.append("execinfo")

        # ================= XML =================
        xml = self._component(
            "xml", "xml", ["LumexXml"],
            ["core_math", "core_string_view", "core_unicode", "core_utility"],
        )
        xml.includedirs = ["include", os.path.join("include", "lumex", "xml")]

        # ================= Applied components =================
        self._component(
            "applied_logging", "logging", ["LumexApplied_logging"],
            ["core_environment", "core_filesystem", "core_string", "core_time"],
        )
        hardware = self._component(
            "applied_hardware", "hardware", ["LumexApplied_hardware"],
            ["applied_logging", "core_unicode", "core_utility"],
        )
        if windows and not self.options.shared:  # type: ignore
            hardware.system_libs.extend(["iphlpapi", "d3d11", "dxgi"])
        self._component(
            "applied_resource_monitor", "resource_monitor",
            ["LumexApplied_resource_monitor"],
            ["core_expected", "core_filesystem", "applied_logging",
             "core_optional", "core_string_view", "core_time", "core_unicode"],
        )
        serial = self._component(
            "applied_serial", "serial", ["LumexApplied_serial"],
            ["core_unicode", "core_utility"],
        )
        if windows:
            serial.system_libs.extend(["setupapi", "advapi32"])
        # transport is always static and brings the vendored Asio (headers)
        # and Boost.Context (a static library for the yield_context token).
        asio = self._component("thirdparty_asio", "3rdparty_asio")
        asio.includedirs = ["include/lumex/3rdparty/asio"]
        asio.defines = ["ASIO_STANDALONE", "ASIO_NO_DEPRECATED"]
        if windows:
            asio.system_libs.extend(["ws2_32", "mswsock"])
        else:
            asio.system_libs.append("pthread")
        boost_context = self._component(
            "thirdparty_boost_context", "3rdparty_boost_context",
            ["lumex_3rdparty_boost_context"],
        )
        boost_context.includedirs = ["include/lumex/3rdparty/boost_context"]
        boost_context.defines = [
            "BOOST_ALL_NO_LIB", "BOOST_CONTEXT_STATIC_LINK",
            "BOOST_USE_WINFIB" if windows else "BOOST_USE_UCONTEXT",
        ]
        # The package builds the logger, the framing and the protocol modules,
        # so transport has its logger adapter (log/adapter), its framed
        # adapters (framed/) and its dialogue engine (protocol/) and links
        # all three.
        transport = self._component(
            "applied_transport", "transport", ["LumexApplied_transport"],
            ["applied_serial", "core_expected", "core_span", "core_contracts",
             "core_utility", "applied_logger", "core_framing",
             "core_protocol", "thirdparty_asio", "thirdparty_boost_context"],
        )
        transport.defines.extend([
            "LUMEX_TRANSPORT_WITH_SPAWN=1", "LUMEX_TRANSPORT_WITH_TESTING=1",
            "LUMEX_TRANSPORT_WITH_LOGGER=1", "LUMEX_TRANSPORT_WITH_FRAMING=1",
            "LUMEX_TRANSPORT_WITH_PROTOCOL=1",
        ])
        if not linux or self.options.hid_backend != "off":  # type: ignore
            hidapi = self._component(
                "thirdparty_hidapi", "3rdparty_hidapi", ["lumex_3rdparty_hidapi"],
            )
            hidapi.includedirs = ["include/lumex/3rdparty/hidapi"]
            if windows:
                hidapi.system_libs.extend(["setupapi", "hid", "cfgmgr32"])
            elif self.settings.os == "Macos":  # type: ignore
                hidapi.frameworks.extend(["IOKit", "CoreFoundation", "AppKit"])
            elif linux and self.options.hid_backend == "libusb":  # type: ignore
                hidapi.system_libs.extend(["usb-1.0", "pthread"])
            else:
                hidapi.system_libs.append("udev")
            transport.requires.append("thirdparty_hidapi")
            transport.defines.append("LUMEX_TRANSPORT_WITH_HID=1")
        if windows:
            transport.defines.append("_WIN32_WINNT=0x0A00")
        settings = self._component(
            "applied_settings", "settings", ["LumexApplied_settings"],
            ["core_filesystem", "applied_logging", "core_time", "xml"],
        )
        # The package is built with XML and the vendored nlohmann/json.
        settings.defines.extend(["LUMEX_SETTINGS_WITH_XML", "LUMEX_SETTINGS_WITH_JSON"])
        logger = self._component(
            "applied_logger", "logger", ["LumexApplied_logger"]
        )
        # Default LUMEX_LOGGER_CONFIG_FORMAT (PLAIN_TEXT): no reader library.
        logger.defines.append("LUMEX_LOGGER_CONFIG_FORMAT_PLAIN_TEXT")
        if windows:
            logger.system_libs.append("dbghelp")
        elif linux:
            logger.system_libs.append("dl")
        if not windows:
            # As CMake's Threads::Threads: the trigger file watcher starts a
            # std::thread; glibc before 2.34 keeps pthread_create in libpthread.
            logger.system_libs.append("pthread")
        # Header-only; compiles against the consumer's own nlohmann/json.
        self._component(
            "applied_json", "json",
            requires=["core_reflection", "core_string_view", "core_utility"],
        )
