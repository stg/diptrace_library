# Releasing diptracelib

Run the Release wheels workflow on `master` to build candidates. Each job
installs and tests its repaired wheel before uploading it as an Actions artifact.

For the first PyPI release, add a pending GitHub Trusted Publisher for
`diptracelib`, with owner `stg`, repository `diptrace_library`, workflow
`release.yml` and environment `pypi`.
[PyPI Trusted Publishing](https://docs.pypi.org/trusted-publishers/creating-a-project-through-oidc/)

Set the release version in `pyproject.toml` and the C++ project version in
`CMakeLists.txt`. Tag the tested commit on `master` with that version, for
example `v0.1.0`, and push the tag. A tag build tests the wheel matrix again,
then publishes its artifacts to PyPI and attaches the same wheels to the
GitHub Release. GitHub provides source archives for the C++ build.

If publication needs a retry, rerun the failed publishing job in the same
workflow run so it uses the wheels already verified for that tag.
