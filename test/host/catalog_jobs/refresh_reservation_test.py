"""Keep bounded owners ahead of requests without overlapping C3 radio startup."""
from pathlib import Path
import sys
root = Path(__file__).resolve().parents[3]
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (root/'src/booksync/server/bookorbit/LiveSync.cpp').read_text()
run = source[source.index('SyncWorkResult LiveSync::run()'):source.index('SyncWorkResult runLiveSync(')]
connect = run.index('request_.connect()')
if 'SyncWorkResult LiveSync::prepareCatalog()' in source:
    prepare = source[source.index('SyncWorkResult LiveSync::prepareCatalog()'):source.index('SyncWorkResult LiveSync::run()')]
    assert run.index('prepareCatalog()') < connect
    assert run.index('if (prepared != SyncWorkResult::Complete) return prepared;') < connect
    late = run[connect:run.index('if (readOnlyProfile) {', connect)]
    assert '#if !FREEINK_FB_PSRAM' in late and 'prepareCatalog()' in late
    assert 'available.internalFree < owners + 32768' in prepare
    assert 'available.internalLargest < sizeof(CatalogFrame) + 16384' in prepare
    assert prepare.index('available.internalFree') < prepare.index('catalogFrame_.init(')
else:
    prepare = run[:connect]  # Historical source used by the retained benchmark.
for reserve in ('catalogFrame_.init(', 'bindings_.init('):
    assert reserve in prepare, reserve
assert run.index('reserveSyncTls()') < connect
catalog = source[source.index('bool LiveSync::catalog()'):source.index('bool LiveSync::drain(')]
assert 'makeUniqueNoThrow<CatalogFrame>' not in catalog
assert 'makeUniqueNoThrow<MatchBindings>' not in catalog
assert 'http_.release();' in source[source.index('LiveSync::~LiveSync()'):source.index('bool LiveSync::Paths::set(')]
print('Production reservation order, reuse across catalog passes and TLS teardown PASS')

bindings = (root/'src/booksync/server/bookorbit/MatchBindings.cpp').read_text()
bind = bindings[bindings.index('bool MatchBindings::bind('):bindings.index('storage::MatchStatus MatchBindings::retainedCopyClaim(')]
assert 'makeUniqueNoThrow<storage::SourceFile>' not in bind
assert 'details_->probe.fingerprint(' in bind
assert bind.index('registryHints_.knownEmpty()') < bind.index('route(row.alias.data())')
