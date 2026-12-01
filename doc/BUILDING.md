# Install and build

Use a Python wheel for scripts and command-line apps. For a standalone C++
application, [build and install the C++ library](#build-the-c-library) and link
to it through CMake. The C++ build runs without Python.

## Install a Python wheel

Once the first release is published, install the package in your Python
environment with `python -m pip install diptracelib`. The Python import name is
`diptracelib`. For the command-line tools alone, use `pipx install diptracelib`.

The release matrix targets CPython 3.12–3.14 on Windows x64, Linux x86-64
with glibc 2.28 or newer, and macOS 26 on Apple Silicon.
[GitHub Releases](https://github.com/stg/diptrace_library/releases)

Use CPython 3.12 or later and a `.whl` file that matches your Python version,
operating system and CPU architecture if you are installing a downloaded wheel.
To build a wheel from a source checkout, follow the [wheel build steps](#build-a-python-wheel).

From a project directory outside the source checkout, create a virtual
environment with the interpreter that will run your scripts. Substitute
`python3` for `python` if that is your interpreter's command.

```sh
python -m venv .venv
```

Replace `your-wheel.whl` with the path to the wheel you built or received.
On Linux or macOS, run these commands.

```sh
.venv/bin/python -m pip install "/path/to/your-wheel.whl"
.venv/bin/python -c "import diptracelib; print(diptracelib.Document.__module__)"
.venv/bin/diptrace-convert --help
```

On Windows, use PowerShell.

```powershell
.\.venv\Scripts\python.exe -m pip install "C:\path\to\your-wheel.whl"
.\.venv\Scripts\python.exe -c "import diptracelib; print(diptracelib.Document.__module__)"
.\.venv\Scripts\diptrace-convert.exe --help
```

The import prints `diptracelib._diptrace_native`. Continue with
[Getting Started](GETTING_STARTED.md) or the [command-line apps](../apps/README.md).

## Build a Python wheel

From the repository root, use CPython 3.12 or later, a C++20 toolchain,
CMake 3.20 or later, Ninja and zlib development files. The default build needs the FreeType and
HarfBuzz development libraries. HarfBuzz needs FreeType support and the
`harfbuzz::harfbuzz` CMake target. Pip installs the Python build dependencies
in an isolated build environment.

For a wheel with vector text only, pass
`-Ccmake.define.DIPTRACE_SYSTEM_FONTS=OFF` to the build command below.

### Linux and macOS

Install the compiler and development libraries for your platform, then run
the following with the Python version you intend to use.

```sh
python -m pip wheel . --no-deps --wheel-dir dist
```

For dependencies installed in a separate prefix, append
`-Ccmake.define.CMAKE_PREFIX_PATH=/path/to/dependencies` to the command. A
locally built wheel uses any shared libraries it was linked against. For Linux
distribution, build in a compatible environment and check the wheel's
dependencies with [auditwheel](https://github.com/pypa/auditwheel).

The macOS configuration targets Xcode 26 and macOS 26. Run
`export MACOSX_DEPLOYMENT_TARGET=26.0` before building the wheel or the C++ SDK.
Apple's libc++ provides the floating-point parser used by the core starting
with macOS 26. [libc++ availability declarations](https://github.com/llvm/llvm-project/blob/main/libcxx/include/__configuration/availability.h)

The Native core workflow builds the static font dependencies and checks the
installed C++ packages and CPython wheel on macOS 26 ARM64.
[Native core workflow](../.github/workflows/native-core.yml)

### Windows

Use the MSYS2 UCRT64 GNU toolchain and regular Windows CPython. In the MSYS2
UCRT64 shell, install the compiler and build dependencies. The first four
packages also suffice for the standalone C++ build with vector fonts.
[MSYS2 UCRT64 documentation](https://www.msys2.org/docs/environments/)

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,zlib,freetype,harfbuzz}
```

From the repository root in PowerShell, set the UCRT64 path for your
installation. Check that `python --version` selects your regular CPython
interpreter before building.

```powershell
$ucrt = 'C:\msys64\ucrt64'
$env:Path = "$ucrt\bin;$env:Path"
$env:CMAKE_GENERATOR = 'Ninja'
python -m pip wheel . --no-deps --wheel-dir dist/raw `
  "-Ccmake.define.CMAKE_CXX_COMPILER=$ucrt/bin/g++.exe" `
  "-Ccmake.define.CMAKE_PREFIX_PATH=$ucrt"
```

Repair the wheel to bundle the runtime DLLs. Replace `your-wheel.whl` with
the actual filename produced in `dist/raw`. Install the repaired wheel from
`dist` in a regular Windows shell without the build toolchain on `PATH`.
[delvewheel documentation](https://github.com/adang1345/delvewheel#usage)

```powershell
python -m pip install delvewheel
python -m delvewheel repair --add-path "$ucrt\bin" --wheel-dir dist dist/raw/your-wheel.whl
```

Keep the notices for the code and data included in a redistributed wheel.
When bundling GNU runtime DLLs, check the source-distribution terms for the
exact runtime you ship. [GNU runtime license FAQ](https://www.gnu.org/licenses/gcc-exception-3.1-faq.html)

## Build the C++ library

Use CMake 3.20 or later, Ninja, a C++20 compiler and zlib development files. On Windows, run these
commands in the MSYS2 UCRT64 shell. On macOS, use the deployment target above.
CMake uses an installed Expat 2.10 or later or fetches the pinned release
during configuration. For an offline build, set `FETCHCONTENT_SOURCE_DIR_EXPAT`
to an unpacked copy of Expat 2.10.0 when configuring CMake.

From the repository root, build and test the standalone library and install
the headers, static library and CMake package into `build/sdk`.

```sh
cmake -S . -B build/cpp -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DDIPTRACE_BUILD_PYTHON=OFF -DBUILD_TESTING=ON -DDIPTRACE_BUILD_EXAMPLES=ON
cmake --build build/cpp
ctest --test-dir build/cpp --output-on-failure
cmake --install build/cpp --prefix "$PWD/build/sdk"
```

## Link your C++ application

In a separate project folder, save the [schematic workflow](../examples/schematic/workflow.cpp)
as `main.cpp`. It creates a schematic file, edits it and saves the result as
DCHXML. Add this `CMakeLists.txt` beside it.

```cmake
cmake_minimum_required(VERSION 3.20)
project(diptrace_example LANGUAGES CXX)

find_package(diptrace CONFIG REQUIRED)
add_executable(diptrace_example main.cpp)
target_link_libraries(diptrace_example PRIVATE diptrace::core)
```

Configure from your project folder with the same toolchain used to build the
SDK. Point `CMAKE_PREFIX_PATH` at the installed prefix from the preceding step.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/path/to/diptrace/build/sdk"
cmake --build build
./build/diptrace_example example-output
```

Use `./build/diptrace_example.exe` on Windows. The example writes `example.dch`
and `edited.dchxml` into `example-output` and checks the net after reopening it.

For system-font measurement in C++, install FreeType and HarfBuzz and add
`-DDIPTRACE_SYSTEM_FONTS=ON` when configuring the SDK. In your application,
request `find_package(diptrace CONFIG REQUIRED COMPONENTS core fonts)` and link
to `diptrace::fonts`. If the font dependencies are in a separate prefix,
include that prefix in `CMAKE_PREFIX_PATH` when configuring both projects.
See the [C++ API reference](CPP_API.md) for opening and saving real designs.
