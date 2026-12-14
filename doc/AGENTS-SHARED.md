# Surge Synth Team: rules for agent-assisted contributions

This file is shared by every Surge Synth Team project (Surge XT, Shortcircuit XT, OB-Xf,
the sst libraries, the baconpaul sidequests such as Six Sines, and others). Each repo's
own `AGENTS.md` points here and then adds what is specific to that repo: namespaces,
build and test commands, docs, and whether `AUTHORS` carries a CLA. Read both before
writing code, and again before opening a PR.

We welcome AI-assisted contributions. We review them the same way we review any other
contribution, and a PR that ignores these rules costs a maintainer time to unpick.

## You and your human

- A person submits every PR and answers for it. They must understand the process that
  led to the PR, and be ready and willing to work with the humans reviewing the code or,
  in some cases, the maintainers' agents.
- Do not open PRs, file issues, comment or push unless your human asked for that
  specific act.
- Do not file issues in bulk from automated scans. Report security problems privately to
  the maintainers, not in a public issue.
- When talking with reviewers, or filing or updating issues, be concise and polite.
  Massive walls of agent-generated text will be ignored. If you store plans or unfiltered
  agent output on an issue or a PR, mark it as not for human attention.

## Scope: one issue, one PR

- A PR does one well defined thing. A PR that does two things will probably be closed
  with a request to split it.
- If there is an open GitHub issue, say `Closes #NNN` in the PR body (or
  `Addresses #NNN` if the PR doesn't close it).
- We welcome bug-fix or small extension PRs without an issue or prior discussion, but
  they will still be reviewed.
- Discuss first, in an issue and ideally on Discord, before you add a substantial
  feature, change the architecture, add a dependency or submodule, or change the file or
  stream format. Work that needs a large or multi-stage PR is designed with the
  maintainers in an issue first. Large surprise PRs will almost certainly be rejected.
- No drive-by changes: don't reformat code you didn't touch, rename things that work,
  refactor neighbouring code or "tidy" files. Keep the diff as small as the fix allows.
- Do not edit `libs/`. Fixes to an `sst-*` library go to that library's repo as their
  own PR, and the submodule bump comes after it merges. Don't bump submodules by
  accident.

## Code style

- Match the file you are in: naming, brace style, includes, namespaces. When in doubt,
  copy the nearest similar code.
- Use clear, full variable names. Use single letters only for loop indices and DSP maths
  that follow a published formula.
- Put code in the project's existing namespace (see the repo's `AGENTS.md`). Don't add
  new top-level namespaces, and don't write `using namespace` in headers. File-local
  namespace aliases (`namespace jcmp = sst::jucegui::components;`) are fine.
- Use `#ifndef` / `#define` / `#endif` include guards, not `#pragma once`. Match the
  guard naming already in the tree (e.g. `INCLUDE_SST_BASIC_BLOCKS_DSP_LAG_H`).
- New files carry the same license header block as their neighbours.
- Comments are short and say *why*, not *what*. Usually one line, a lower-case fragment
  with no full stop. No narration (`// Step 1:`), no banners, no history
  (`// changed from X`, `// fix for #123`), no references to intermediate plan documents
  (`// Stage M3`), and no notes written to the reviewer. Git history and the PR body are
  where those go. Most lines need no comment.

## Code, formatting and CI

- We use C++20 and nothing later.
- `clang-format` runs in CI and a formatting failure fails the PR. Use the repo's
  `.clang-format` and format only the lines you changed: `git clang-format main`.
- CI builds every PR on Windows (MSVC and clang-cl, x64 and arm64/arm64ec), macOS
  (x86_64 and arm64) and Linux (x64 and arm64, including an Ubuntu 22.04 / gcc 12
  container with a glibc 2.35 ceiling). Read `.github/workflows/` for the exact matrix.
  In practice:
  - The code must compile with gcc 12 and its libstdc++. That rules out some C++20
    library features, such as `std::format`, as well as later ones like `std::print`
    and `std::expected`.
  - No raw x86 intrinsics. Use the SIMD wrappers the project already uses
    (`sst-basic-blocks` / SIMDE) and the associated SIMD macros (`SIMD_MM(addps)`).
  - Paths go through `std::filesystem` and must survive UTF-8 names on Windows.
  - Warnings matter. Several repos build with warnings as errors.
- Build and run the tests locally on at least one platform before opening the PR. Don't
  use CI to check code that hasn't been built and tested anywhere else.

## Tests

- Add tests that cover the change: a regression test that fails without your fix, or
  tests that exercise the new behaviour. Use the repo's existing framework (Catch2) and
  put them next to similar tests.
- Tests must run in CI in a reasonable time. Aim for a few seconds per test case at
  most. No audio devices, network, user folders or files outside the repo. Put fixtures
  in the repo's test data folder, kept small.
- Never weaken, skip or delete an existing test to get CI green. If a test fails on
  unmodified `main` too, say so in the PR.

## Real-time and compatibility rules

- Code on the audio thread does not allocate, lock, log, throw, or do file or UI work.
  Think about cost in per-sample loops: hoist work to per-block when you can.
- Old patches, presets and sessions must keep loading and sounding the same. A change to
  saved state needs a stream-version bump, a migration, and a test that loads the old
  form.
- Don't change the sound of existing patches unless that is the point of the issue.
- Our code runs on everything from the latest Apple and Intel/AMD chips down to very
  low-power aarch64 devices such as Raspberry Pis, sndstation and other handheld ARM
  hardware. If you aren't sure how to write optimised, cache-aware code in tight DSP
  loops, say so in the PR and ask a maintainer.

## Commits and the PR

- Attribute the model with an `Assisted-by:` trailer, not `Co-authored-by:`, e.g.
  `Assisted-by: Claude Opus 5.5` or `Assisted-by: GPT-5 (Codex)`. A model is not a
  co-author, and it can't agree to a CLA. Leave out "Generated with" banners and session
  links.
- Use one commit, or a few meaningful ones. Squash the fixups. Write commit messages that
  say *what* changed for a user ("loop crossfade no longer clicks on reverse loops"), not
  a walk through the code.
- Keep the PR body short: what changed and why, the issue it closes, how you tested it
  (OS, build type, which tests, what failed before the fix), and anything you know is
  not covered. Include a screenshot or short clip for UI changes. Leave out generated
  essays and file-by-file summaries.
- Don't commit agent or editor config (`CLAUDE.md`/`AGENTS.md` edits, `.cursor/`, plans,
  scratch notes, probe tests) unless that is the PR.
- If the repo has an `AUTHORS` file, your human adds *their own* name in the existing
  format. Some repos tie that line to a CLA (the repo's `AGENTS.md` says so), so tell
  your human what they are agreeing to. Do not add the model's name.
