"""Run the public API tests and examples against an isolated CMake installation."""

from contextlib import ExitStack
from importlib.util import find_spec
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


def check_installation(stage, repository):
    sys.path.insert(0, str(stage))
    import diptracelib as lib
    from diptracelib import _diptrace_native

    package = stage / 'diptracelib'
    if (Path(lib.__file__).resolve().parent != package
            or Path(_diptrace_native.__file__).resolve().parent != package
            or lib.Document is not _diptrace_native.Document
            or find_spec('diptracelib.common.model') is not None
            or find_spec('diptracelib.apps.diptrace_git.__main__') is None
            or find_spec('diptracelib.apps.diptrace_convert') is not None
            or find_spec('diptracelib.apps.diptrace_check') is not None
            or (stage / 'lib').exists() or (stage / 'apps').exists()):
        raise RuntimeError('the test requires the installed native public API')

    test = Path(shutil.copy(repository / 'lib/tests/test_native_api.py', stage))
    cases = runpy.run_path(str(test))['NativeApiTests']
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(cases)
    workflows = runpy.run_path(str(repository / 'lib/tests/test_examples.py'))['ExampleTests']
    suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(workflows))
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    if not result.wasSuccessful() or result.skipped or result.testsRun == 0:
        return 1

    return 0


def main():
    script = Path(__file__).resolve()
    if sys.argv[1] == '--check-installed':
        _, stage, extension_dir, compiler = sys.argv[1:]
        with ExitStack() as runtime:
            if sys.platform == 'win32':
                for directory in (Path(extension_dir), Path(compiler).parent):
                    runtime.enter_context(os.add_dll_directory(directory))
            return check_installation(Path(stage), script.parents[3])

    cmake, build, config, extension_dir, compiler = sys.argv[1:]
    with TemporaryDirectory(prefix='native-facade-', dir=build) as directory:
        stage = Path(directory).resolve()
        command = [cmake, '--install', build, '--component', 'PythonNative', '--prefix', str(stage)]
        if config:
            command.extend(('--config', config))
        subprocess.run(command, check=True)
        return subprocess.run([sys.executable, '-I', '-B', str(script), '--check-installed', str(stage),
                               extension_dir, compiler], cwd=stage).returncode


if __name__ == '__main__':
    sys.exit(main())
