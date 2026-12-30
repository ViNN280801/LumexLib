"""Check the build command without importing the GUI or requiring psutil."""
import ast
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from typing import Callable, Optional
from unittest.mock import Mock


source = Path(sys.argv.pop(1))
tree = ast.parse(source.read_text(encoding="utf-8"))
builder = next(node for node in tree.body
               if isinstance(node, ast.ClassDef) and node.name == "CMakeBuilder")
method = next(node for node in builder.body
              if isinstance(node, ast.FunctionDef) and node.name == "build")
code = compile(ast.Module(body=[method], type_ignores=[]), str(source), "exec")


class ParallelJobs(unittest.TestCase):
    def test_build_command(self):
        # An omitted --parallel leaves both parsing and validation to CMake.
        for level, jobs, gib, expected in (
            (None, None, 1, 1),
            ("", None, 3, 3),
            (None, None, 4, 6),
            ("1", None, 4, None),
            ("4", None, 1, None),
            ("invalid", None, 4, None),
            ("1", 2, 4, 2),
            ("4", 0, 4, 1),
            ("invalid", 12, 4, 8),
        ):
            with self.subTest(level=level, jobs=jobs, gib=gib):
                env = {} if level is None else {"CMAKE_BUILD_PARALLEL_LEVEL": level}
                memory = SimpleNamespace(available=gib * 1024**3)
                namespace = dict(
                    Callable=Callable, Optional=Optional, os_environ=env.copy(),
                    psutil_cpu_count=lambda logical: 8 if logical else 6,
                    psutil_virtual_memory=Mock(return_value=memory),
                )
                exec(code, namespace)
                run = Mock(return_value=level != "invalid" or jobs is not None)
                instance = SimpleNamespace(
                    build_dir="build dir", parallel_jobs=jobs, run_command=run
                )
                cancel = Mock(return_value=False)
                result = namespace["build"](instance, "Release", cancel_check=cancel)

                command = ["cmake", "--build", "build dir", "--config", "Release"]
                if expected is not None:
                    command.extend(["--parallel", str(expected)])
                run.assert_called_once_with(command, cancel_check=cancel)
                self.assertEqual(namespace["os_environ"], env)
                self.assertIs(result, run.return_value)


if __name__ == "__main__":
    unittest.main()
