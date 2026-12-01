# Native parity galleries

`gallery.py` runs the capture scripts **in the supplied firmware worktrees**;
it does not copy their scenario or fixture implementations. It exports static
Orbify HTML from an exact Git commit, renders the mapped elements in Chromium,
and packages lossless native framebuffers with a base/head comparison index.
All output paths are explicit and must be outside both firmware worktrees.
There is no device, serial, flashing, publishing, or merging operation.

## Setup and generation

Use Python 3.10+ and an isolated environment with `requirements.txt` installed.
Install Chromium with `python -m playwright install chromium`, or supply an
existing browser executable with `--chromium`. PlatformIO and the native
simulator dependencies must already be installed. Initialize each worktree's
pinned `freeink-sdk` submodule before building.

```sh
python tools/parity/gallery.py \
  --worktree /absolute/path/to/exact-pr-head \
  --base-worktree /absolute/path/to/exact-pr-base \
  --orbify-repo /absolute/path/to/Orbify \
  --orbify-commit c8c514c5feb7a77d5e68748cb1677024d670465d \
  --rows tools/parity/specs/pr121.json \
  --out /absolute/path/to/review/pr121 --build --reuse --jobs 4
```

`--head SHA --repo REPO --checkout NEW_DIRECTORY` can replace `--worktree`.
It creates a detached checkout or verifies that an existing checkout matches.
It never updates an existing PR branch. The base checkout must be supplied
explicitly: stacked PRs can target different service/integration branches.
`--build` builds only the native profiles named by the mapping. Without it,
the caller is responsible for having built the programs at the recorded heads.
The tool records their SHA-256 values rather than claiming a binary hash proves
its source revision. `--reuse` skips successful runners only when the exact
head, script hash, program hash, command, and recorded capture hashes match the
existing receipt. Only image files written by that runner invocation receive
its head SHA; leftover frames in a fixed report directory remain unbound.

The checked-in `specs/` map all 389 documented rows of the eight 0.12 UI PRs.
They are specific to those source revisions, rather than guessed discovery.
The input JSON names `after_runners`, `before_runners`, and `rows`:

* A runner names an existing script, profile keys (`pro`, `x3`, `classic`),
  and argument tokens (`{profile}`, `{out}`, `{root}`). Older scripts whose
  output is fixed under `reports/` use `collect` to copy their evidence out.
  Runner failures keep their logs/receipts and block affected mapped rows.
* A row has a unique `id`, an `evidence` reference to the branch's gap table
  or state documentation, `mockups` (Git-relative HTML `file` and unique CSS
  `selector` per profile), and `before`/`after` capture `path` mappings relative
  to the gallery output. Every non-equivalent or capability-alternative mapping
  carries a visible `note`. The mockup's actual element is exported; textual
  state strips are never turned into invented card designs.
  Distinct rows cannot share a source-file/selector specimen. Browser rendering
  also rejects different selectors that resolve to the same DOM element.
  Optional `article_id` pins a specimen to its expected enclosing article;
  the first two #117 rows explicitly pin `library` and `library-browse`.
* A route absent from the base uses a real base Home entry frame explicitly
  labeled as a repeated navigation baseline. It must never masquerade as that
  state's old screen. Before normally shows Pro; additional mapped base
  profiles are supported. An unavailable image stays missing, never synthesized.

`manifest.json` records one row per mockup state, image/source paths, dimensions,
SHA-256 values, profile mappings, and review basis. Each native image records
`source_head`, `source_sha256`, and its `runner_receipt`; each row exposes the
same heads in `capture_heads` keyed by phase/profile. Captions show the producing
head too. `provenance.json` records
the exact base/head commits, Orbify commit and per-file SHA-256, mapping/tool
hashes, invocation, and per-row `capture_heads`. Exported sources live under `source/`. Scenario commands,
program/script hashes, exit results, and logs remain alongside raw captures.
Generated artifacts and local environments do not belong in Git.

`--jobs` runs independent capture groups concurrently, keeping profiles within
each group serial. Do not launch two gallery processes against the same output
or worktree at once: older runners own fixed report directories. Different
exact-head worktrees can run independently.

## Human review

An initial run deliberately marks every unreviewed row **blocked**. Branch-doc
verdicts cannot silently become current visual verdicts. Make review sheets:

```sh
python tools/parity/review_sheets.py --gallery /review/pr121 --out /review/pr121/sheets
```

Inspect the exact images, opening original pixels where a sheet is insufficient.
Judge each mapped device's layout, visible copy/state, controls, truncation and
capability alternative against its approved specimen. Record fixture-value and
browser/native rasterization exceptions explicitly. Before images establish
the change; they do not replace the approved target as the comparison basis.

Supply a review JSON object keyed by row ID. Each value must contain `status`
(`matches`, `differs`, `blocked`), `method: "visual"`, a concrete `basis`, and
`images` copied from that row's manifest `image_hashes`. A changed image rejects
the old review. For example, after inspecting a reset row:

```json
{
  "reset-confirm": {
    "status": "differs",
    "method": "visual",
    "basis": "The reset action is clipped on X3; Pro and Classic retain both actions.",
    "images": {"mockup-pro": "actual sha256 from manifest", "after-pro": "..."}
  }
}
```

The example hash dictionary is abbreviated: include **every** mapped image hash.
Apply reviews without rerunning the capture scenarios or browser exports:

```sh
python tools/parity/gallery.py ... --reviews /review/pr121/reviews.json --render-only
```

Do not use `--render-only` after changing source selectors or capture mappings;
rerun generation first. The five-column gallery also links the other device
mockups so the Pro specimen never substitutes for a button-specific approval.
Both normal assembly and `--render-only` reject native images whose receipt
head differs from the requested head/base, whose bytes changed, or whose image
hash is absent from the receipt. Legacy receipts without capture hashes must
be regenerated with a normal run; `--reuse` will automatically rerun them.

Index all galleries and service-only PRs from `gh pr view` metadata:

```sh
python tools/parity/summary.py --root /review/all --heads /review/pr-heads.json \
  --service-only 116:122 --service-only 118:128 --service-only 123:124 \
  --service-only 126:128 --service-only 127:128
```

Run only the focused tool regression tests:

```sh
python -m unittest discover -s tools/parity -p 'test_*.py' -v
```

These are native review artifacts. Physical display, input, memory, network and
power behavior still require maintainer hardware validation after UI review.
