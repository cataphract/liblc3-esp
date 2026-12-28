# Contributing

Bug reports and patches are welcome. Before a pull request run `sh test/run.sh` and, with ESP-IDF 5.5.6 or 6.1.1 loaded,
`python test_apps/bench/bench.py build CHIP` for esp32c3, esp32c6, esp32h2 and esp32s3, and `bench.py qemu CHIP` for esp32c3 and
esp32s3. Compiler warnings are errors in these scripts and in CI (`WERROR= sh test/run.sh` turns that
off for the host tests, for a compiler with new warnings). Keep changes to files under `liblc3/` small and say in the description which upstream
hunks you touch. Fixes that belong to upstream liblc3 should also go to google/liblc3.

## Updating liblc3 (maintainers)

Branches: `main` mirrors upstream `main`; `master` is ours. Merge a release commit or tag, never the tip of `main`.

```
git remote add upstream https://github.com/google/liblc3.git      # once
git fetch upstream --no-tags main 'refs/tags/*:refs/tags/upstream/*'
git checkout main && git merge --ff-only refs/remotes/upstream/main && git push origin main     # or "Sync fork" on GitHub
git checkout master
git merge -X subtree=liblc3 upstream/vX.Y.Z -m "Merge liblc3 vX.Y.Z into liblc3/"
```

The fetch stores liblc3's tags as `upstream/vX.Y.Z`; plain `vX.Y.Z` tags are releases of this component.

Resolve conflicts using the list of modified upstream files in NOTICE. Then:

1. Set `UPSTREAM_BASE` in `test/run.sh` to the full commit hash of the release.
2. `sh test/run.sh` and `test_apps/bench/bench.py build` and `qemu` of every chip must pass. Fix the `linker*.lf.in` files if upstream renamed a function.
3. Update the base commit and the modified files in NOTICE, and the base version in README.md and AGENTS.md. Name the new
   base in the CHANGELOG.md entry of the next release.

## Releasing (maintainers)

The component has its own version, by semantic versioning, independent of liblc3's: major for changes that can break a
user's build or code, minor for new features, encoder output changes and liblc3 updates, patch for fixes.

1. Set `version` in `idf_component.yml` and add its entry, with the liblc3 base, to CHANGELOG.md. If the major version
   changes, update the install commands in README.md.
2. Commit, tag the commit `vX.Y.Z` and push `master` and the tag. The tag runs `.github/workflows/release.yml`, which
   checks that it matches `idf_component.yml` and uploads the component to the ESP Component Registry with OIDC (the
   repository and the workflow must be a Trusted Uploader of the component on components.espressif.com).
