---
title: Development
description: The builds and tests before a commit, what CI runs, how this site is written and how CKSim is published.
---
# Development

## Before a commit

Run all tests in three builds:

| Build | Options | Tests |
|---|---|---:|
| Release | `-DCMAKE_BUILD_TYPE=Release -DCKSIM_WERROR=ON` | 8 |
| Address and undefined behavior | the same and `-DCKSIM_SANITIZE=ON` | 7 |
| Threads | the same and `-DCKSIM_SANITIZE_THREAD=ON` | 7 |

A sanitizer build has no `installed_consumer` test. If it lists one, the option did not arrive.

| Test | Checks |
|---|---|
| `grid`, `parallel`, `step`, `stagger`, `checkpoint`, `sites` | the public parts, see [Design](design.md#public-parts) |
| `guide` | the code shown in the guide |
| `installed_consumer` | an installed and moved CKSim in a separate project |

> [!IMPORTANT]
> Changing the order of floating-point operations in a header changes results of the programs that use it. Say so in the commit and rerun their comparisons.

## Continuous integration

`.ckgit/ci.yml` runs on every push to `main`:

| Job | Runner | Decides the result |
|---|---|---|
| `build-test` | Linux on ARM | yes |
| `build-test-x64` | Linux on x64 | no, skipped without a free runner |
| `address-sanitizer`, `thread-sanitizer` | the Git server | yes |
| `docs` | the Git server | yes |

```sh
ckgit ci lint      # check the file before a push
ckgit ci watch     # follow the run after it
```

## Documentation

The pages are Markdown in `docs/`, built by `ckdocs`. New pages also go into `ckdocs.yml`.

```sh
ckdocs serve --root .    # preview, updates while you write
ckdocs check --root .    # fails on a broken link or a missing code region
```

Code in the guide is not typed into the pages. It comes from marked regions of `examples/`, which the tests compile and run. To show something new, add a region there and a check of its result.

CI publishes the site after all required jobs have passed.

## Publishing

CKSim is published only to the owner's own Git server.

```sh
ckgit publish --name cksim --branch main --no-tags --dry-run --verbose .
ckgit publish --name cksim --branch main --no-tags --yes .
```
