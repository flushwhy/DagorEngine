---
title: Reliability and CI
description: Build checks, static analysis, release versioning, and code style.
---

# Reliability and CI

Fleeb Engine uses automated checks to catch build and maintenance problems
before they reach the main branch.

## Static analysis

GitHub Actions runs CodeQL for C++ and Python.

The CodeQL workflow scopes analysis to relevant paths. Documentation-only
changes should not trigger unnecessary native-code analysis.

## Cross-platform builds

Xmake is the build entry point for the Windows x86_64 and macOS ARM64
workflows. The project also documents the Linux x86_64 configure path.

The Studio self-test provides a focused check for editor and plugin behavior.

## Release versioning

Release Please manages version updates and release pull requests. Version
changes are reviewed before a release is published.

## Formatting and review

Use the repository's formatting rules. Keep functions focused, names clear,
and comments short.

For Fleeb Studio C++ changes, follow the
[STYLE_GUIDE.md](https://github.com/flushwhy/DagorEngine/blob/main/prog/tools/dagorStudio/STYLE_GUIDE.md).