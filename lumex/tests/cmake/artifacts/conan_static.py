"""Check the source export and component metadata without installing Conan."""

import os
import runpy
import subprocess
import sys
import tempfile
import unittest
from collections import defaultdict
from fnmatch import fnmatchcase
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch


ROOT = Path(__file__).resolve().parents[4]


def load_recipe(cmake=None, toolchain=None):
    modules = {
        "conan": SimpleNamespace(ConanFile=object),
        "conan.errors": SimpleNamespace(ConanException=RuntimeError),
        "conan.tools.cmake": SimpleNamespace(
            CMake=lambda _: cmake, CMakeToolchain=lambda _: toolchain, cmake_layout=None),
        "conan.tools.files": SimpleNamespace(copy=None, load=None),
    }
    with patch.dict(sys.modules, modules):
        return runpy.run_path(str(ROOT / "conanfile.py"))["LumexLibConan"]()


def configured_recipe(system, compiler, shared, backend=None, **tools):
    package = load_recipe(**tools)
    package.settings = SimpleNamespace(os=system, compiler=compiler, get_safe=lambda _: None)
    package.options = SimpleNamespace(**package.default_options)
    package.options.rm_safe = lambda name: vars(package.options).pop(name, None)
    package.config_options()
    package.options.shared = shared
    if backend is not None:
        package.options.hid_backend = backend
    package.configure()
    return package


def components(system, compiler, shared, backend=None):
    """Run the actual recipe with a fresh metadata record for each target."""
    package = configured_recipe(system, compiler, shared, backend)

    def record():
        return SimpleNamespace(defines=[], system_libs=[], frameworks=[], set_property=lambda *_: None)

    package.cpp_info = record()
    package.cpp_info.components = defaultdict(record)
    package.package_info()
    return dict(package.cpp_info.components)


class ExportedSources(unittest.TestCase):
    def setUp(self):
        patterns = load_recipe().exports_sources
        self.includes = [p for p in patterns if not p.startswith("!")]
        self.excludes = [p[1:] for p in patterns if p.startswith("!")]

    def exported(self, path):
        return (any(fnmatchcase(path, pattern) for pattern in self.includes)
                and not any(fnmatchcase(path, pattern) for pattern in self.excludes))

    def test_submodule_sources_without_git_metadata(self):
        helper = "CMakeRoutines/core/MsvcVcvarsConfig.cmake"
        self.assertTrue((ROOT / helper).is_file())
        self.assertTrue(self.exported(helper))
        self.assertTrue(self.exported("CMakeRoutines/.gitignore"))
        for path in ("CMakeRoutines/.git", "CMakeRoutines/.git/config",
                     "CMakeRoutines/.git/refs/heads/main"):
            with self.subTest(path=path):
                self.assertFalse(self.exported(path))

    def test_ctest_inputs(self):
        required = (
            ".clang-format",
            "compile.py",
            "conanfile.py",
            "create_release.ps1",
            "create_release.sh",
            "Scripts/CodeTools/check_ascii_files.py",
            "Scripts/CodeTools/check_constexpr_special_members.py",
            "Scripts/CodeTools/check_file_blocks.py",
            "Scripts/CodeTools/check_fmt_examples_coverage.py",
            "Scripts/CodeTools/check_header_using.py",
            "Scripts/CodeTools/check_headers_standalone.py",
            "Scripts/CodeTools/check_include_order.py",
            "Scripts/CodeTools/check_license_headers.py",
            "Scripts/CodeTools/check_msvc_pragmas.py",
            "Scripts/CodeTools/check_no_typedef.py",
            "Scripts/CodeTools/check_std_header_guards.py",
            "Scripts/CodeTools/protocol_preprocessor.py",
        )
        for path in required:
            with self.subTest(path=path):
                self.assertTrue((ROOT / path).is_file(), "Missing source file")
                self.assertTrue(self.exported(path), "Missing from exports_sources")


class HidPackaging(unittest.TestCase):
    def test_backend_is_a_linux_option(self):
        self.assertCountEqual(load_recipe().options["hid_backend"], ["hidraw", "libusb", "off"])
        self.assertEqual(configured_recipe("Linux", "gcc", True).options.hid_backend, "hidraw")
        for system, compiler in (("Windows", "msvc"), ("Macos", "apple-clang")):
            with self.subTest(system=system):
                tc = Mock(variables={}, cache_variables={})
                package = configured_recipe(system, compiler, True, toolchain=tc)
                self.assertFalse(hasattr(package.options, "hid_backend"))
                package.generate()
                for variables in (tc.variables, tc.cache_variables):
                    self.assertNotIn("LUMEX_TRANSPORT_WITH_HID", variables)
                    self.assertNotIn("LUMEX_HIDAPI_BACKEND", variables)
                targets = components(system, compiler, True)
                self.assertIn("thirdparty_hidapi", targets["applied_transport"].requires)
                self.assertIn("LUMEX_TRANSPORT_WITH_HID=1", targets["applied_transport"].defines)
        mac = components("Macos", "apple-clang", True)["thirdparty_hidapi"]
        self.assertEqual(mac.frameworks, ["IOKit", "CoreFoundation", "AppKit"])

    def test_linux_build_and_consumer_agree(self):
        for backend, libs in (("hidraw", ["udev"]), ("libusb", ["usb-1.0", "pthread"]), ("off", [])):
            for shared in (True, False):
                with self.subTest(backend=backend, shared=shared):
                    tc = Mock(variables={}, cache_variables={})
                    package = configured_recipe("Linux", "gcc", shared, backend, toolchain=tc)
                    package.generate()
                    enabled = backend != "off"
                    self.assertNotIn("LUMEX_TRANSPORT_WITH_HID", tc.variables)
                    self.assertNotIn("LUMEX_HIDAPI_BACKEND", tc.variables)
                    self.assertIs(tc.cache_variables["LUMEX_TRANSPORT_WITH_HID"], enabled)
                    self.assertEqual(tc.cache_variables.get("LUMEX_HIDAPI_BACKEND"),
                                     backend if enabled else None)
                    targets = components("Linux", "gcc", shared, backend)
                    transport = targets["applied_transport"]
                    self.assertEqual("thirdparty_hidapi" in targets, enabled)
                    self.assertEqual("thirdparty_hidapi" in transport.requires, enabled)
                    self.assertEqual([d for d in transport.defines if d.startswith("LUMEX_TRANSPORT_WITH_HID")],
                                     ["LUMEX_TRANSPORT_WITH_HID=1"] if enabled else [])
                    if enabled:
                        hidapi = targets["thirdparty_hidapi"]
                        self.assertEqual(hidapi.libs, ["lumex_3rdparty_hidapi"])
                        self.assertEqual(hidapi.includedirs, ["include/lumex/3rdparty/hidapi"])
                        self.assertEqual(hidapi.system_libs, libs)

    def test_reconfigure_one_build_directory(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder)
            build = source / "build"
            (source / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 3.16)\n'
                'project(ConanHid NONE)\n'
                'include("${LUMEX_SOURCE_DIR}/cmake/LumexOptions.cmake")\n'
                'if(LUMEX_TRANSPORT_WITH_HID)\n'
                '    set(selected "${LUMEX_HIDAPI_BACKEND}")\n'
                'else()\n'
                '    set(selected "off")\n'
                'endif()\n'
                'file(WRITE "${CMAKE_BINARY_DIR}/selected.txt" "${selected}")\n',
                encoding="utf-8")
            cmake = os.environ.get("LUMEX_TEST_CMAKE", "cmake")
            for backend in ("off", "libusb", "hidraw", "off"):
                with self.subTest(backend=backend):
                    tc = Mock(variables={}, cache_variables={})
                    configured_recipe("Linux", "gcc", True, backend, toolchain=tc).generate()
                    args = [f"-D{k}={v}" for k, v in tc.cache_variables.items()]
                    subprocess.run([cmake, "-S", source, "-B", build,
                                    f"-DLUMEX_SOURCE_DIR={ROOT.as_posix()}", *args],
                                   check=True)
                    self.assertEqual((build / "selected.txt").read_text(encoding="utf-8"), backend)

    def test_configuration_failure_preserves_error_and_explains_dependencies(self):
        for backend, library in (("hidraw", "libudev"), ("libusb", "libusb-1.0"), ("off", None)):
            with self.subTest(backend=backend):
                cmake = Mock()
                failure = RuntimeError("configuration failed")
                cmake.configure.side_effect = failure
                package = configured_recipe("Linux", "gcc", True, backend, cmake=cmake)
                package.output = Mock()
                package.output.error.side_effect = RuntimeError("warnings as errors")
                with self.assertRaises(RuntimeError) as caught:
                    package.build()
                self.assertIs(caught.exception, failure)
                package.output.error.assert_not_called()
                cmake.build.assert_not_called()
                if library:
                    message = package.output.info.call_args[0][0]
                    for text in (library, "pkg-config", "hid_backend=off"):
                        self.assertIn(text, message)
                else:
                    package.output.info.assert_not_called()


class StaticMetadata(unittest.TestCase):
    def test_linkage_is_local_to_lumex_archives(self):
        for system, compiler in (("Windows", "msvc"), ("Windows", "gcc"), ("Linux", "gcc")):
            for shared in (False, True):
                targets = components(system, compiler, shared)
                for name, component in targets.items():
                    with self.subTest(system=system, compiler=compiler, shared=shared, name=name):
                        archive = any(lib.startswith("Lumex") for lib in component.libs)
                        static = system == "Windows" and not shared and archive
                        self.assertEqual(component.defines.count("LUMEX_STATIC"), int(static))
                self.assertIn("BOOST_CONTEXT_STATIC_LINK", targets["thirdparty_boost_context"].defines)

    def test_logger_has_no_dependency_to_supply_the_switch(self):
        logger = components("Windows", "msvc", False)["applied_logger"]
        self.assertEqual(logger.requires, [])
        self.assertIn("LUMEX_STATIC", logger.defines)
        self.assertIn("LUMEX_LOGGER_CONFIG_FORMAT_PLAIN_TEXT", logger.defines)
        self.assertIn("dbghelp", logger.system_libs)

    def test_mingw_link_libraries(self):
        targets = components("Windows", "gcc", False)
        expected = {
            "core_utility": {"dbghelp", "shlwapi"},
            "core_filesystem": {"shlwapi"},
            "core_exceptions": {"dbghelp"},
            "applied_hardware": {"iphlpapi", "d3d11", "dxgi"},
            "applied_serial": {"setupapi", "advapi32"},
            "thirdparty_asio": {"ws2_32", "mswsock"},
            "thirdparty_hidapi": {"setupapi", "hid", "cfgmgr32"},
        }
        for name, libs in expected.items():
            with self.subTest(name=name):
                self.assertTrue(libs.issubset(targets[name].system_libs))
        shared = components("Windows", "gcc", True)
        self.assertNotIn("d3d11", shared["applied_hardware"].system_libs)
        self.assertIn("dbghelp", shared["core_utility"].system_libs)


if __name__ == "__main__":
    unittest.main()
