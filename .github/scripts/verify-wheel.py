"""Install and exercise the exact release wheel without the source tree on sys.path."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import tomllib
import venv
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[2]
PROJECT = tomllib.loads((ROOT / "pyproject.toml").read_text(encoding="utf-8"))["project"]


def verify_archive(path):
    with ZipFile(path) as archive:
        names = archive.namelist()
        metadata, = (name for name in names if name.endswith(".dist-info/METADATA"))
        notices = metadata.removesuffix("METADATA") + "licenses/"
        for source in (ROOT / "LICENSE", *sorted((ROOT / "licenses").glob("*.txt"))):
            assert archive.read(notices + source.relative_to(ROOT).as_posix()) == source.read_bytes()
        assert any(name.startswith("diptracelib/_diptrace_native.") for name in names)
        assert "diptracelib/apps/diptrace_convert/convert.py" in names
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
        for command in PROJECT["scripts"]:
            run(executables / (command + ".exe" if windows else command), "--help")
        project = work / "project"
        run(git, "init", "--quiet", project)
        git_companion = executables / ("git-diptrace.exe" if windows else "git-diptrace")
        run(git_companion, "--repo", project, "init")
        run(git, "-C", project, "diptrace", "selection")


if __name__ == "__main__":
    _, filename = sys.argv
    verify_installation(Path(filename).resolve())
