"""Install and exercise the exact release wheel without the source tree on sys.path."""

from configparser import ConfigParser
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import venv
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[2]


def verify_archive(path):
    with ZipFile(path) as archive:
        names = archive.namelist()
        metadata, = (name for name in names if name.endswith(".dist-info/METADATA"))
        dist_info = metadata.removesuffix("METADATA")
        notices = dist_info + "licenses/"
        for source in (ROOT / "LICENSE", *sorted((ROOT / "licenses").glob("*.txt"))):
            assert archive.read(notices + source.relative_to(ROOT).as_posix()) == source.read_bytes()
        assert any(name.startswith("diptracelib/_diptrace_native.") for name in names)
        app_entries = {name.split("/")[2] for name in names
                       if name.startswith("diptracelib/apps/") and not name.endswith("/")}
        assert app_entries == {"__init__.py", "common", "diptrace_git"}, app_entries
        entry_points = ConfigParser()
        entry_points.read_string(archive.read(dist_info + "entry_points.txt").decode("utf-8"))
        assert set(entry_points["console_scripts"]) == {"git-diptrace"}
        html = archive.read("diptracelib/apps/diptrace_git/git-diptrace.html")
        man_page, = (name for name in names if name.endswith(".data/data/share/man/man1/git-diptrace.1"))
        assert b"install-help" in html and b".SH INSTALL-HELP" in archive.read(man_page)
        assert not any(name.startswith(("lib/", "apps/")) or "/tests/" in name for name in names)


def verify_installation(wheel):
    windows = sys.platform == "win32"
    git = shutil.which("git")
    assert git, "Git is needed to exercise the installed Git companion"
    verify_archive(wheel)
    with TemporaryDirectory(prefix="diptracelib-wheel-") as directory:
        work = Path(directory)
        environment = work / "venv"
        venv.EnvBuilder(with_pip=True).create(environment)
        executables = environment / ("Scripts" if windows else "bin")
        python = executables / ("python.exe" if windows else "python")
        clean = dict(os.environ)
        for name in ("LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH", "DYLD_FALLBACK_LIBRARY_PATH",
                     "DYLD_INSERT_LIBRARIES", "PYTHONPATH", "PYTHONHOME"):
            clean.pop(name, None)
        system = Path(os.environ["SystemRoot"]) / "System32" if windows else Path("/usr/bin")
        clean["PATH"] = os.pathsep.join(map(str, (executables, Path(git).parent, system)))

        def run(*command):
            subprocess.run(command, cwd=work, env=clean, check=True)

        run(python, "-I", "-m", "pip", "install", "--no-index", "--no-deps", wheel)
        site = subprocess.check_output(
            [python, "-I", "-c", "import sysconfig; print(sysconfig.get_path('platlib'))"],
            cwd=work, env=clean, text=True,
        ).strip()
        run(python, "-I", "-B", ROOT / "lib/bindings/tests/installed.py", site, work)
        run(python, "-I", "-B", "-m", "unittest", "discover", "-s", ROOT / "lib/tests", "-v")
        git_companion = executables / ("git-diptrace.exe" if windows else "git-diptrace")
        run(git_companion, "--help")
        project = work / "circuit café"
        run(git, "init", "--quiet", project)
        git_docs = work / "Git help"
        git_docs.mkdir()
        # Older Git looks for its index before opening help in this directory.
        (git_docs / "git.html").write_text("<title>Git help fixture</title>", encoding="utf-8")
        run(git, "-C", project, "config", "help.htmlPath", git_docs.as_posix())
        run(git, "-C", project, "diptrace", "init")
        if not windows:
            run(git_companion, "--repo", project, "install-help")
        assert (git_docs / "git-diptrace.html").is_file()
        opened = subprocess.check_output(
            [git, "-C", project, "-c", "help.format=web", "-c", "help.browser=diptrace-test",
             "-c", "browser.diptrace-test.cmd=printf '%s\\n'", "diptrace", "--help"],
            cwd=work, env=clean, text=True,
        )
        assert opened.strip().replace("\\", "/").endswith("/Git help/git-diptrace.html"), opened
        nested = project / "nested"
        nested.mkdir()
        run(git, "-C", project, "config", "help.htmlPath", "../Git help")
        run(git_companion, "--repo", nested, "install-help")
        design = project / "example.dch"
        run(python, "-I", "-B", "-c",
            "import sys\n"
            "import diptracelib as lib\n"
            "lib.write(lib.new_schematic(), sys.argv[1])\n",
            design)
        run(git, "-C", project, "diptrace", "enable", design.name)
        assert (project / "example.dch.git.xml").is_file()
        run(git, "-C", project, "add", "--", "example.dch.git.xml")
        run(git, "-C", project, "diptrace", "selection")


if __name__ == "__main__":
    _, filename = sys.argv
    verify_installation(Path(filename).resolve())
