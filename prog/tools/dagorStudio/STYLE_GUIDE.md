# Dagor Studio C++ Style

This guide applies only to files under `prog/tools/dagorStudio/`.

## Names

- Use plain names that explain what a value or function does.
- Avoid cryptic abbreviations.
- Avoid names that look alike, such as `l`, `1`, and `I`, or `O` and `0`.
- Keep one naming style consistent within a file.

## Functions and flow

- Keep functions short and focused on one job.
- Return early when a condition makes more work unnecessary.
- Prefer clear `if` blocks over deep nesting.
- Avoid nested ternaries and dense one-line code.
- Leave visual space between separate functions and logical sections.

## Graphics and math

- Add a brief comment explaining *why* when graphics or math logic is not obvious.
- Name coordinate spaces, units, and directions when that prevents confusion.
- Keep calculations split into readable steps when each step has meaning.

## Formatting

- Follow the local `.clang-format` file.
- Aim for lines no longer than 100 columns.
- Keep braces and control flow on separate, easy-to-scan lines.
- Do not reformat existing files in bulk as part of unrelated changes.

Formatting checks are advisory while the existing code is brought into line in a separate review.
