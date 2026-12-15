# Feature support

This directory generates `docs/docs/feature-support.md`, the public matrix of which Valdi features work on iOS,
Android and web. Statuses for features with test cases are derived from integration suite results, not typed by hand.
The point is to find parity gaps early and to keep the page true as the code changes.

```bash
# regenerate the page
python3 apps/integration_test/feature_support/support_report.py --config apps/integration_test/feature_support/config.json
# fail if the committed page is stale or the manifest is inconsistent (what CI should run)
python3 apps/integration_test/feature_support/support_report.py --config apps/integration_test/feature_support/config.json --check
# tool tests
python3 apps/integration_test/feature_support/support_report_test.py
```

## How it fits together

- `features.json`: one entry per user-facing feature, with the suite `cases` that prove it.
- `results/<platform>.json`: trimmed output of `integration_test_cli run` (`id`, `status`, `expectedFailure`,
  `skipped`). A feature's status per platform comes from its cases: all pass is supported, a mix is partial, all
  expected-failed is unsupported, an unexpected failure is shown as a regression.
- Features with no case carry a hand-set status with `evidence` and `as_of`. iOS and Android are `assumed` (shown as
  `✅*`) until their results are added.
- `config.json` says where everything is, and `source_links` links each case id to its `id: '...'` line.
- Another config can `extends` this one and add features, annotate, or override a status with a reason. This layer
  never references anything outside `open_source`.

## When to add or change a test

Add a feature entry and a suite case when any of these is true:

- You add a native element, an attribute, or a native module, or you make web implement one that was missing.
- You change shared runtime behavior a user can see: layout, rendering, input, assets, localization, providers,
  slots, animation, lifecycle hooks.
- You fix a platform parity bug. Write the case first and watch it fail on the broken platform.
- You find a gap. Add the case now and mark it as an expected failure with a reason, so the gap is visible and
  cannot regress silently.

You do not need one for refactors with no observable change, internal helpers, or docs.

Why a case and not just a manual check: a manual status goes stale and nobody notices. A case runs on every platform
from one definition, so a regression or a new gap shows up as a changed cell.

## How to add one

1. **Decide where it lives.**
   - Behavior of the platform or runtime (state, slots, providers, hooks, animation, strings, assets, logging): add
     the case to `PlatformFeatureCases.tsx`, with the id prefix `platform-`.
   - An element or attribute that renders: add it to `IntegrationTestCases.tsx`, with the element name as the prefix
     (`label-`, `view-`, `image-`, ...).
2. **Write the case.** Cases are objects in an exported array. The `id` must be a unique string literal on its own
   line (`    id: 'platform-thing-aspect',`) because the report tool scans for it. Do not build ids dynamically.
   Keep ids stable; results and the page key by id.
3. **Assert behavior, not completion.** `render` draws the UI. Fixture components write observations into a probe
   object, and `interact` waits for them and throws if they are wrong. Rules:
   - Assert something a broken implementation would get wrong. "It did not throw" and "a snapshot was taken" are not
     assertions; a case that cannot fail is worse than no case.
   - Prefer exact values and ordering (counts, sequence, final state, elapsed time) over "greater than zero".
   - Make it deterministic: no real network, no wall-clock thresholds tighter than a fraction of the duration, no
     dependence on the device locale (inject inputs instead).
   - Call `ctx.record(...)` for the values that explain a failure. They land in the result JSON.
   - A case may be a smoke test, but then say so in its `name` and `description`, and the feature note must say what
     is not asserted.
4. **Declare known gaps.** If a platform is known to fail, set `expectedFailureOnPlatforms` and
   `expectedFailureReason` on the case. The runner only honors it when `interact` returns normally, so on that
   platform record the failure with `ctx.record(...)` and return instead of throwing (see
   `platform-list-limit-to-viewport`). Use `skipSnapshotOnPlatforms` only when a snapshot itself hangs a platform.
   Split a case in two when only part of it is a gap, so the feature shows as partial and not unsupported.
5. **Map it to a feature.** In `features.json` add the case id to an existing feature's `cases`, or add a feature
   with `id`, `group`, `name`, `cases` and a `note`. The tool fails on a case that no feature references, and on a
   feature that references a missing case.
6. **Run it and refresh the results.**
   ```bash
   cd client/src/open_source   # in the mobile monorepo
   bzl build //apps/integration_test/src/valdi/integration_test_app:integration_test_app //apps/integration_test:integration_test_cli
   # integration_test_cli shells out to `bazel`; put a `bazel` symlink to `bzl` on PATH if you only have bzl
   bazel-bin/apps/integration_test/integration_test_cli run --platform web --output /tmp/web.json
   ```
   Then trim it into `results/web.json`, keeping only `id`, `status`, `expectedFailure` and `skipped` per case (the
   full file embeds snapshots and is megabytes). Add `--platform ios` or `android` results the same way as they
   become available and list them under `results` in `config.json`.
7. **Regenerate and check.** Run the report command, then the tests, then lint
   (`./tools/ci/lint_modules.sh --changed $(git merge-base origin/master HEAD)`). Commit `feature-support.md`, the
   results and the manifest together.

## Gaps, tickets and statuses

- Every `unsupported` or `partial` feature should have a `ticket`. The tool warns when one is missing.
- Use `wont-support` (⛔) for an intentional gap so it is not rediscovered as an unknown one.
- Hand-set statuses need `evidence` and `as_of`; the tool warns when they are older than 90 days.
- This layer is public. It must not contain issue-tracker keys or links to non-public hosts; the tool rejects any
  key like `ABC-123` and any URL whose host is not in `rules.public_hosts` (default `github.com`). Put
  those in an extending internal config under `annotate`.

## Checklist for a change (developers and LLM agents)

- [ ] Case id is a unique literal and follows the prefix convention.
- [ ] The case fails if the feature is broken; I checked by breaking it or by reading the assertion.
- [ ] Known gaps are `expectedFailureOnPlatforms` with a reason, and the case records instead of throwing there.
- [ ] The case is mapped in `features.json`.
- [ ] `results/web.json` refreshed; the report, the tool tests and lint pass.
- [ ] No internal references in `features.json`.
