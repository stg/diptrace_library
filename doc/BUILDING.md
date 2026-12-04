# Install and build

Use the Python package for scripts and command-line apps. For a standalone C++
application, [download an SDK](#use-a-c-sdk-archive) or
[build the library from source](#build-the-c-library), then link to it through
CMake. The C++ library works without Python.

## Install a Python wheel

Install `diptracelib` from PyPI. The same package provides the Python API and
the command-line tools. For the tools alone, use `pipx install diptracelib`.
[PyPI project](https://pypi.org/project/diptracelib/)

Wheels are available for CPython 3.12–3.14 on Windows x64, Linux x86-64
(tested with glibc 2.28), and macOS 26 or newer on Apple Silicon.

From a project directory outside the source checkout, create a virtual
environment with the interpreter that will run your scripts. Substitute
`python3` for `python` if that is your interpreter's command.

```sh
python -m venv .venv
```

On Linux or macOS, run these commands.

```sh
.venv/bin/python -m pip install diptracelib
.venv/bin/python -c "import diptracelib"
.venv/bin/diptrace-convert --help
```

On Windows, use PowerShell.

```powershell
.\.venv\Scripts\python.exe -m pip install diptracelib
.\.venv\Scripts\python.exe -c "import diptracelib"
.\.venv\Scripts\diptrace-convert.exe --help
```

For an offline install, download the `.whl` for your Python version, operating
system and architecture, and pass its path to `python -m pip install`.
[GitHub Releases](https://github.com/stg/diptrace_library/releases)

Continue with [Getting Started](GETTING_STARTED.md) or the
[command-line apps](../apps/README.md). For other platforms, see
[how to build a wheel](#build-a-python-wheel).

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

## Use a C++ SDK archive

Download the `diptrace-cpp-sdk-*.zip` for your platform and extract it.
[GitHub Releases](https://github.com/stg/diptrace_library/releases)

| SDK | Toolchain |
| --- | --- |
| Windows x64 | MSYS2 UCRT64 GNU |
| Linux x86-64 with glibc 2.28 or newer | GNU C++20 toolchain and compatible libstdc++ |
| macOS 26 on Apple Silicon | Xcode 26 and Apple Clang |

Each archive contains the public headers, the static `diptrace::core` library,
Expat and the CMake package files. Use CMake 3.20 or later, a toolchain compatible
with the one in `build-info.txt`, and its zlib development files (`zlib1g-dev`
on Ubuntu and Debian, `zlib-devel` on RHEL and Fedora).
Then [link your application](#link-your-c-application) using the extracted
folder as `CMAKE_PREFIX_PATH`. Use the source build for other toolchains or for
the optional `diptrace::fonts` system-font measurement library.

The Linux archive whose name includes `linux-x86_64-glibc2.28-gnu` is built
with GCC Toolset 12 on an AlmaLinux 8-based image. The release workflow also
links and runs a consumer using the Ubuntu 22.04 and Debian 12 toolchains. On an
older distribution you may need to install a newer GCC to build a C++20 application.
The original `v0.1.0` Linux archive is the `ubuntu24.04-x86_64-gnu` build.

## Build the C++ library

Use CMake 3.20 or later, Ninja, a C++20 compiler and zlib development files. On Windows, run these
commands in the MSYS2 UCRT64 shell. On macOS, use the deployment target above.
CMake uses an installed Expat 2.10 or later or fetches the pinned release
during configuration. For an offline build, set `FETCHCONTENT_SOURCE_DIR_EXPAT`
to an unpacked copy of Expat 2.10.0 when configuring CMake.

Download the tagged source from [GitHub Releases](https://github.com/stg/diptrace_library/releases)
or use a checkout. From the source root, build and test the standalone library
and install the headers, static library and CMake package into `build/sdk`.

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

Configure from your project folder with a compatible toolchain. Point
`CMAKE_PREFIX_PATH` at the extracted SDK folder or your `build/sdk` install.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/path/to/sdk"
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
