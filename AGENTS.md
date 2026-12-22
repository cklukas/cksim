# Notes for agents

- Read [docs/design.md](docs/design.md) before adding a public name. Its rules decide what belongs here.
- Keep physics and scientific decisions in the consuming project. Put general mathematics into CKMath requests.
- Changing the order of floating-point operations in a header changes published results downstream. Say so in the commit and rerun the consumers' comparisons.
- Before a commit: release build with `-DCKSIM_WERROR=ON`, then an address and a thread sanitizer build, with all tests in each. A sanitizer build has no `installed_consumer` test. If it lists one, the option did not arrive.
- Commit sources, documents, tests and small fixtures. No run output, binaries, private paths or credentials.
- Published only to the owner's own Git server with `ckgit publish --name cksim`. No other remote.
- Update [docs/status.md](docs/status.md) with what was run, not with what should work.
- Documentation is part of a change. Code in the guide comes from regions of `examples/` that the tests run. Run `ckdocs check --root .` and, after editing `.ckgit/ci.yml`, `ckgit ci lint`. Both are described in [docs/development.md](docs/development.md).
