"""Check the final per-component link metadata without installing Conan."""

import runpy
import sys
import unittest
from collections import defaultdict
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch


def components(system, compiler, shared):
    """Run the actual recipe with a fresh metadata record for each target."""
    modules = {
        "conan": SimpleNamespace(ConanFile=object),
        "conan.tools.cmake": SimpleNamespace(CMake=None, CMakeToolchain=None, cmake_layout=None),
        "conan.tools.files": SimpleNamespace(copy=None, load=None),
    }
    recipe = Path(__file__).resolve().parents[4] / "conanfile.py"
    with patch.dict(sys.modules, modules):
        package = runpy.run_path(str(recipe))["LumexLibConan"]()

    def record():
        return SimpleNamespace(defines=[], system_libs=[], set_property=lambda *_: None)

    package.settings = SimpleNamespace(os=system, compiler=compiler)
    package.options = SimpleNamespace(shared=shared)
    package.cpp_info = record()
    package.cpp_info.components = defaultdict(record)
    package.package_info()
    return dict(package.cpp_info.components)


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
