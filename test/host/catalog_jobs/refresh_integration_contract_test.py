"""Connect functional recovery/progress tests to the shipping runtime.
Accept --root for the exact pre-port worktree; these assertions fail there
without transplanting a fake implementation or relying on a missing header.
"""
from pathlib import Path
import argparse
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[3])
p.add_argument('--item',choices=('preparation','progress','quarantine'),required=True)
a=p.parse_args();root=a.root
main=(root/'src/main.cpp').read_text()
worker=(root/'src/booksync/server/bookorbit/LiveSync.cpp').read_text()
runtime=(root/'src/booksync/system/LibrarySync.cpp').read_text()
if a.item=='preparation':
 poll=runtime[runtime.index('SyncCompletion poll('):runtime.index('SyncRuntime runtime')]
 assert 'preparation()' in poll and 'RefreshPreparation::Action::Wait' in poll, 'Memory must pass through painted Preparing before settling'
 assert 'result==SyncWorkResult::Complete||canceled.load())storage::RefreshControl::cancel()' in ''.join(poll.split()), 'Joined cancellation must clear persisted restart intent'
 assert 'RefreshControl::prepareRestart()' in runtime, 'Warm restart must use the physical persisted spent latch'
 assert 'RefreshControl::boot(panic)' in runtime, 'Warm boot must consume the persisted restart request'
elif a.item=='progress':
 catalog=worker[worker.index('bool LiveSync::catalog()'):worker.index('bool LiveSync::drain(')]
 assert 'frame->rejected(source->error())' in ''.join(catalog.split()), 'Inventory rejection must quarantine before canceling the source'
 assert 'source->checkpoint()' in catalog and 'frame->update(frame->checkpoint)' in catalog, 'Counters must come from committed pages including resumed pages'
 assert 'progress->finishRefresh(catalogFrame_->store.index().count(),' in ''.join(worker.split()), 'Complete must preserve actual counters'
 screen=(root/'src/booksync/system/RefreshScreen.cpp')
 assert screen.exists(), 'Refresh must have a production device screen'
 text=screen.read_text();assert 'isCurrentActivityNamed' not in text, 'Use the shipping ActivityManager API, not a simulator-only hook'
 assert 'STR_REFRESH_STEP_COUNT_FORMAT' in text and 'STR_REFRESH_OVERALL_FORMAT' in text and 'STR_REFRESH_ETA_FORMAT' not in text
 assert 'f.touch?nullptr:' in ''.join(text.split()), 'Touch footer must omit button hints'
else:
 assert 'prepareLibraryRefreshBoot(rebootedFromPanic)' in main, 'Physical bypass must be applied before catalog consumers boot'
 assert main.index('prepareLibraryRefreshBoot(rebootedFromPanic)')<main.index('initializeUpgrade();')
 store=(root/'src/booksync/storage/ProjectionStore.cpp').read_text()
 recover=store[store.index('bool ProjectionStore::recover()'):store.index('bool ProjectionStore::begin()')]
 assert 'RefreshControl::load(flags)' in recover and 'RefreshControl::Active' in recover, 'Actual physical catalog recovery must honor durable bypass'
 assert recover.index('RefreshControl::Active')<recover.index('index_.recover()'), 'Never decode first and quarantine afterward'
print(a.item,'production integration contract PASS')
