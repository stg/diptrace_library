# Releasing diptracelib

Run the Release wheels workflow on the candidate branch. Each job installs
and tests its repaired wheel before uploading it as an Actions artifact. Run
the C++ SDK archives workflow on the same commit to check that an independent
CMake project can link and run against each extracted SDK. For Linux, the
workflow builds and tests on glibc 2.28 and checks the archive again with the
Ubuntu 22.04 and Debian 12 toolchains. Promote the tested commit to `master`
for release.

The PyPI project uses GitHub Trusted Publishing for `stg/diptrace_library`,
workflow `release.yml` and environment `pypi`.
[PyPI Trusted Publishing](https://docs.pypi.org/trusted-publishers/creating-a-project-through-oidc/)

Set the release version in `pyproject.toml` and the C++ project version in
`CMakeLists.txt`. Tag the tested commit on `master` with that version, for
example `v0.1.0`, and push the tag. A tag build verifies the wheel and SDK
archives before publishing. PyPI receives the wheels. GitHub Releases receives
the same wheels and the C++ SDK archives, with source archives from the tag.

If publication needs a retry, rerun the failed publishing job in the same
workflow run so it uses the artifacts already verified for that tag. To build
SDK archives for an existing tag, run C++ SDK archives with `source_tag` set to
that tag, then attach the verified archives to its GitHub Release.
