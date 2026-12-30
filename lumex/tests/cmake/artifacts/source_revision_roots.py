"""Check the revision files from the distribution and install scripts with local Git repositories."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[4]
TOOLS = Path("Scripts/ReleaseTools")
UTILS = ROOT / "CMakeRoutines/utils"
LIBRARY = "LumexCore_utility.dll" if os.name == "nt" else "libLumexCore_utility.so"
REPORT = "LumexLib-build-info.json"
REVISION = "LumexLib-source-revision.rev"


class SourceRevisionRoots(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="revision roots ")
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name).resolve()
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_") and k != "DESTDIR"}
        templates = self.work / "templates"
        templates.mkdir()
        self.env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, XDG_CONFIG_HOME=str(self.work),
                        GIT_TEMPLATE_DIR=str(templates), GIT_ALLOW_PROTOCOL="file", PYTHONDONTWRITEBYTECODE="1")
        self.source = self.work / "library source"
        self.parent = self.work / "other project"
        self.parent.mkdir()
        self.copy_scripts(self.source)
        for path in (self.source, self.parent):
            self.git(path, "init", "-q")
            self.git(path, "add", ".")
            self.git(path, "commit", "-qm", path.name, "--allow-empty")
        self.expected = self.git(self.source, "rev-parse", "HEAD")
        self.foreign = self.git(self.parent, "rev-parse", "HEAD")
        self.assertNotEqual(self.expected, self.foreign)
        self.bin = self.work / "bin"
        self.bin.mkdir()
        (self.bin / LIBRARY).write_bytes(b"\x7fELF fixture")

    def git(self, directory, *args):
        return subprocess.check_output(
            ["git", "-c", "user.name=Fixture", "-c", "user.email=test@example.invalid", *args],
            cwd=directory, env=self.env, encoding="utf-8", timeout=30).strip()

    def copy_scripts(self, source):
        (source / TOOLS).mkdir(parents=True)
        for script in (ROOT / TOOLS).glob("*.py"):
            shutil.copyfile(script, source / TOOLS / script.name)

    def generate(self, source, *, install=False, inherited=False):
        env = self.env.copy()
        if inherited:
            foreign = self.parent / ".git"
            env.update(GIT_DIR=str(foreign), GIT_WORK_TREE=str(self.parent), GIT_COMMON_DIR=str(foreign),
                       GIT_INDEX_FILE=str(foreign / "index"), GIT_OBJECT_DIRECTORY=str(foreign / "objects"))
        context = {"target_name": "LumexCore_utility", "source_dir": str(source)}
        (self.work / "LumexCore_utility-build-info-context.json").write_text(json.dumps(context), encoding="utf-8")

        def run(script, **options):
            args = [f"-D{k}={Path(v).as_posix()}" for k, v in options.items()]
            subprocess.run([CMAKE, *args, "-P", ROOT / "cmake" / script],
                           cwd=self.work, env=env, check=True, timeout=60)

        if install:
            output = self.work / "installed"
            libdir = output / ("bin" if os.name == "nt" else "lib")
            libdir.mkdir(parents=True)
            shutil.copyfile(self.bin / LIBRARY, libdir / LIBRARY)
            run("InstallSourceRevision.cmake", CMAKE_INSTALL_PREFIX=output,
                LUMEX_SOURCE_REVISION_PYTHON=sys.executable, LUMEX_SOURCE_REVISION_SOURCE_DIR=source)
            run("InstallBuildInfo.cmake", CMAKE_INSTALL_PREFIX=output, LUMEX_BUILD_INFO_UTILS_DIR=UTILS,
                LUMEX_BUILD_INFO_PYTHON=sys.executable, LUMEX_BUILD_INFO_SOURCE_DIR=source,
                LUMEX_BUILD_INFO_BINARY_DIR=self.work)
        else:
            output = self.work / "distribution"
            # The fixture library needs no runtime dependencies. PublishDistr
            # writes its revision file only after including this script.
            runtime = self.work / "runtime.cmake"
            runtime.touch()
            run("PublishDistr.cmake", bin_dir=self.bin, distr_dir=output, python_exe=sys.executable,
                source_dir=source, build_info_utils_dir=UTILS, build_info_binary_dir=self.work,
                copy_runtime_script=runtime)
        listing = (output / REVISION).read_text(encoding="utf-8")
        report = json.loads((output / REPORT).read_text(encoding="utf-8"))
        self.assertIn(LIBRARY, listing)
        self.assertEqual(report["libraries"][0]["target"]["name"], "LumexCore_utility")
        self.assertEqual(report["project"]["source_dir"], str(source))
        return listing, report["git"]

    def check_archive(self, source, **kwargs):
        listing, info = self.generate(source, **kwargs)
        self.assertEqual(listing.splitlines()[:3], [
            "source-revision", "superproject unavailable", "submodules (none or unavailable)"])
        self.assertNotIn(self.foreign, listing)
        self.assertFalse(info["available"])
        self.assertEqual(set(info), {"available", "reason"})

    def test_archive_inside_checkout(self):
        archive = self.parent / "source archive"
        self.copy_scripts(archive)
        self.assertEqual(self.git(archive, "rev-parse", "HEAD"), self.foreign)
        self.check_archive(archive)
        self.check_archive(archive, install=True, inherited=True)

    def test_invalid_git_directory_does_not_enable_parent_discovery(self):
        archive = self.parent / "source archive"
        self.copy_scripts(archive)
        (archive / ".git").mkdir()
        self.check_archive(archive)

    def test_gitfile_for_a_different_worktree(self):
        archive = self.parent / "source archive"
        self.copy_scripts(archive)
        self.git(self.parent, "config", "core.worktree", self.parent.as_posix())
        (archive / ".git").write_text("gitdir: ../.git\n", encoding="utf-8")
        root = self.git(archive, "--git-dir=.git", "rev-parse", "--show-toplevel")
        self.assertTrue(Path(root).samefile(self.parent))
        self.check_archive(archive)

    def test_checkout_lost_and_restored_without_relink(self):
        self.check_checkout(self.source)
        library = self.work / "distribution" / LIBRARY
        older = library.stat().st_mtime - 60
        os.utime(library, (older, older))

        marker = self.source / ".git"
        saved = marker.rename(self.work / "saved checkout")
        marker.mkdir()
        self.check_archive(self.source)
        marker.rmdir()
        saved.rename(marker)
        self.check_checkout(self.source)

    def test_archive_replaces_cached_parent_revision(self):
        archive = self.parent / "source archive"
        self.copy_scripts(archive)
        output = self.work / "distribution"
        output.mkdir()
        library = output / LIBRARY
        shutil.copyfile(self.bin / LIBRARY, library)
        older = library.stat().st_mtime - 60
        os.utime(library, (older, older))
        stale = {
            "project": {"source_dir": str(archive)},
            "git": {"available": True, "toplevel": str(self.parent), "commit_hash": self.foreign},
            "libraries": [{"target": {"name": "LumexCore_utility"}, "binary": {"path": str(library)}}],
        }
        (output / REPORT).write_text(json.dumps(stale), encoding="utf-8")
        self.check_archive(archive)

    def check_checkout(self, path, *, dirty=False, submodule=False):
        listing, info = self.generate(path, inherited=True)
        suffix = "-dirty" if dirty else ""
        self.assertEqual(listing.splitlines()[1], f"superproject {self.expected}{suffix}")
        toplevel = listing.splitlines()[2]
        self.assertTrue(toplevel.startswith("toplevel "))
        self.assertTrue(Path(toplevel[len("toplevel "):]).samefile(path))
        self.assertTrue(info["available"])
        self.assertEqual(info["commit_hash"], self.expected)
        self.assertEqual(info["dirty"], dirty)
        self.assertIs(info["is_submodule"], submodule)
        self.assertTrue(Path(info["toplevel"]).samefile(path))

    def test_dirty_checkout(self):
        (self.source / "untracked").touch()
        self.check_checkout(self.source, dirty=True)

    def test_standalone_writer_still_accepts_a_subdirectory(self):
        output = self.work / REVISION
        scripts = self.source / TOOLS
        subprocess.run([sys.executable, scripts / "generate_git_source_revision.py",
                        "--start-dir", scripts, "--sidecar-out", output],
                       cwd=self.work, env=self.env, check=True, timeout=30)
        self.assertEqual(output.read_text(encoding="utf-8").splitlines()[1], f"superproject {self.expected}")

    def test_linked_worktree(self):
        linked = self.parent / "linked tree"
        self.git(self.source, "worktree", "add", "--detach", linked.as_posix())
        self.assertTrue((linked / ".git").is_file())
        self.check_checkout(linked)

    def test_submodule(self):
        # Create the gitfile once. On Windows, submodule add can fail when
        # rewriting it after the clone.
        name = "library module"
        url = self.source.as_posix()
        repo = self.parent / ".git/modules/library"
        repo.parent.mkdir()
        self.git(self.parent, "clone", "-q", "--no-hardlinks", "--separate-git-dir=" + repo.as_posix(), url, name)
        self.git(self.parent, "config", "-f", ".gitmodules", "submodule.library.path", name)
        self.git(self.parent, "config", "-f", ".gitmodules", "submodule.library.url", url)
        self.git(self.parent, "add", "--no-warn-embedded-repo", ".gitmodules", name)
        self.git(self.parent, "config", "submodule.library.url", url)

        entry = self.git(self.parent, "ls-files", "--stage", "--", name)
        self.assertEqual(entry, f"160000 {self.expected} 0\t{name}")
        module = self.parent / name
        self.assertTrue((module / ".git").is_file())
        self.check_checkout(module, submodule=True)

        self.copy_scripts(self.parent)
        listing, info = self.generate(self.parent)
        self.assertEqual(info["commit_hash"], self.foreign)
        self.assertIn(f"superproject {self.foreign}-dirty", listing)
        self.assertIn(f"\nsubmodules\n{self.expected} {name}", listing)


if __name__ == "__main__":
    if not shutil.which("git"):
        print("Git is unavailable")
        sys.exit(77)
    CMAKE = sys.argv.pop(1)
    unittest.main()
