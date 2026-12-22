# Contributing

Bug reports and patches are welcome. Before a pull request run `sh test/run.sh` and, with ESP-IDF 5.5.6 loaded,
`sh test_apps/build.sh`. Keep changes to files under `liblc3/` small and say in the description which upstream
hunks you touch. Fixes that belong to upstream liblc3 should also go to google/liblc3.

## Updating liblc3 (maintainers)

Branches: `main` mirrors upstream `main`; `master` is ours. Merge a release commit or tag, never the tip of `main`.

```
git remote add upstream https://github.com/google/liblc3.git      # once
git fetch upstream --tags
git checkout main && git merge --ff-only upstream/main && git push origin main     # or "Sync fork" on GitHub
git checkout master
git merge -X subtree=liblc3 vX.Y.Z -m "Merge liblc3 vX.Y.Z into liblc3/"
```

Resolve conflicts using the lists of changed upstream code in docs/fast-encoder.md and docs/fast-decoder.md. Then:

1. Set `UPSTREAM_BASE` in `test/run.sh` to the full commit hash of the release.
2. `sh test/run.sh` and `sh test_apps/build.sh` must both pass. Fix the `linker*.lf.in` files if upstream renamed a function.
3. Set `version` in `idf_component.yml` to `X.Y.Z~N`, add its entry to CHANGELOG.md, and update the base commit and
   the modified files in NOTICE.
4. Commit, tag and push `master` and the tag. Git refuses `~` in a tag name, so version `X.Y.Z~N` is tagged `vX.Y.Z-N`
   (for `1.1.3~1`: `v1.1.3-1`). Pushing that tag runs `.github/workflows/release.yml`, which checks that the tag and
   `idf_component.yml` agree and uploads the component to the ESP Component Registry with OIDC (the repository and the
   workflow must be a Trusted Uploader of the component on components.espressif.com).
