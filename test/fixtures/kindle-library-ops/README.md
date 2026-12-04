# Kindle Library encoder fixtures

Generate from the firmware worktree after building the host target:

```sh
cmake --build /Users/temporalis/booksync-review/build/kindle-host --target ReaderLibraryTest
python3 /Users/temporalis/booksync-review/wt/kindle-013/host/kindle/generate_fixtures.py \
  --binary /Users/temporalis/booksync-review/build/kindle-host/ReaderLibraryTest \
  --plugin-worktree /Users/temporalis/booksync-review/wt/kindle-plugin2 \
  --product 0.12.1-0.test.1
```

The generator re-reads the live plugin contract, rejects edits during generation,
and calls the production Bridge encoder through ReaderLibraryTest. The independent
fake backend uses synthetic account/book data; no live service is contacted.
The plugin worktree is read-only. Its actual test_kindle_fixtures.lua consumer
must accept every exported case before publication.

`library-ops.json` is the plugin-consumable schema-1 export. `response_hex`
contains actual body bytes, including the read count/length prefixes, without
the 72-byte IPC header. `expect` is decoded from those same bytes. Adjacent
request JSON, Lua literal and binary bodies allow inspection without regenerating.
`inventory.json` records the authoritative contract digest and all 178 inventory
rows: 65 BASIC, 90 LATER, 23 N/A-on-Kindle. BASIC includes native plugin/facade
entries, not just daemon operations. The 90 LATER rows are exercised as explicitly
unsupported. Native device behavior is not inferred from a daemon fixture.

`generated-files.json` lists files owned by generation. README.md is hand-written.
All credentials, paths, identifiers and network values in cases are synthetic.

The Kindle runtime extension adds two BASIC commands beyond the original audit;
these are recorded separately in `inventory.json` as `extensions`. Four real
Bridge/Tailnet encoder fixtures replace the plugin's hand-authored network cases:

- `network-status-unpaired`: NeedsLogin, with challenge/private fields omitted.
- `network-status-connected`: Running, with challenge/private fields omitted.
- `network-pair-unavailable`: the local service is unavailable.
- `network-pair-challenge-synthetic`: NeedsLogin with an explicitly synthetic
  allowlisted challenge URL from a fake Unix local API, never a real login link.

The request bodies, Lua literals and binary replies use these same basenames.
The generator validates all four through the actual plugin fixture consumer.
