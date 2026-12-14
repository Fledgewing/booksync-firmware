#!/usr/bin/env python3
"""Compile product contracts, UI-only include/symbol closure and offline stub boot."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CXX = os.environ.get('CXX', 'c++')
def forbidden_symbols(objects):
    # Resolve cross-file UI helpers before checking the remaining external edges.
    names = list(map(str, objects))
    defined = set()
    for line in subprocess.check_output(['nm', '-g', *names], text=True).splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[-2] not in {'U', 'u'}:
            defined.add(fields[-1])
    # Darwin Clang lowers aggregate zeroing to bzero; it is a memory primitive.
    support = {'_memcmp', 'memcmp', '_bzero', 'bzero', '_memcpy', 'memcpy', '_memset', 'memset', '_memmove', 'memmove', '___stack_chk_fail', '___stack_chk_guard', '__stack_chk_fail', '__stack_chk_guard'}
    undefined = set()
    for line in subprocess.check_output(['nm', '-u', *names], text=True).splitlines():
        if line.strip() and not line.endswith(':'):
            undefined.add(line.split()[-1])
    return sorted(undefined - defined - support)


with tempfile.TemporaryDirectory(prefix='booksync-contract-') as temp:
    temp = Path(temp)
    public = temp / 'public/booksync/interface'
    public.parent.mkdir(parents=True)
    shutil.copytree(ROOT / 'src/booksync/interface', public)
    shutil.copytree(ROOT / 'src/booksync/ui', public.parent / 'ui')
    # Compile every public header on its own to reject transitive private paths.
    for header in sorted(public.glob('*.h')):
        subprocess.run([CXX, '-std=c++20', '-fsyntax-only', '-x', 'c++', '-I' + str(temp / 'public'), '-include', str(header), '-'], input='', text=True, check=True, capture_output=True)
    obj = temp / 'ui.o'
    common = [CXX, '-std=c++20', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti']
    subprocess.run(common + ['-I' + str(temp / 'public'), '-c', str(ROOT / 'test/host/booksync_ui_contract.cpp'), '-o', str(obj)], check=True)
    for header in sorted((ROOT / 'src/booksync/ui').rglob('*.h')):
        subprocess.run(common + ['-fsyntax-only', '-x', 'c++', '-I' + str(temp / 'public'), '-include', str(header), '-'], input='', text=True, check=True, capture_output=True)
    ui_objects = [obj]
    for index, source in enumerate(sorted((ROOT / 'src/booksync/ui').rglob('*.cpp'))):
        compiled = temp / f'product-ui-{index}.o'
        subprocess.run(common + ['-I' + str(temp / 'public'), '-c', str(source), '-o', str(compiled)], check=True)
        ui_objects.append(compiled)
    symbols = forbidden_symbols(ui_objects)
    if symbols:
        raise SystemExit('UI target has forbidden undefined symbols: ' + ', '.join(symbols))
    # Prove link inspection rejects an alias to a hidden native writer, even
    # when a forward declaration makes compilation succeed without private headers.
    hidden = temp / 'hidden.cpp'
    hidden.write_text('extern void legacyNativeSync();\nvoid paint() { auto alias = legacyNativeSync; alias(); }\n')
    hidden_obj = temp / 'hidden.o'
    subprocess.run(common + ['-c', str(hidden), '-o', str(hidden_obj)], check=True)
    if not any('legacyNativeSync' in symbol for symbol in forbidden_symbols([hidden_obj])):
        raise SystemExit('Hidden writer rejection fixture did not expose a forbidden symbol')
    # The public first-acquisition operations must remain optional and callable
    # using only the neutral facade; offline defaults never start work.
    acquisition_probe = temp / 'acquisition.cpp'
    acquisition_probe.write_text('#include "booksync/interface/Library.h"\nvoid acquisitionContract(booksync::Library& library, booksync::BookKey book) {\n  booksync::DownloadChoices choices;\n  library.readDownloadChoices(book, choices);\n  library.connectForDownload(book);\n  library.download(book, 0);\n  library.bookDownloadStatus(book);\n  library.downloadStatus(1);\n  library.resumeDownload(1);\n  library.cancelDownload(1);\n  booksync::BookStatusRequest status;\n  status.book = book;\n  library.bookStatus(status);\n  library.bookStatusResult();\n  booksync::BookRemovalRequest removal;\n  removal.book = book;\n  library.bookRemoval(removal);\n  library.bookRemovalResult();\n}\n')
    subprocess.run(common + ['-I' + str(temp / 'public'), '-fsyntax-only', str(acquisition_probe)], check=True)
    app = temp / 'offline-boot'
    crc = temp / 'native-clipping-crc.o'
    subprocess.run([CXX, '-x', 'c', '-std=c11', '-I' + str(ROOT / 'lib/uzlib/src'), '-c', str(ROOT / 'lib/uzlib/src/uzlib_checksums.c'), '-o', str(crc)], check=True)
    json_include = ROOT / 'build/host/_deps/arduinojson-src/src'
    if not (json_include / 'ArduinoJson.h').is_file():
        cache = ROOT / 'build/host/CMakeCache.txt'
        if not cache.is_file():
            subprocess.run(['cmake', '-S', str(ROOT / 'test'), '-B', str(ROOT / 'build/host')], check=True, capture_output=True)
        override = re.search(r'^FETCHCONTENT_SOURCE_DIR_ARDUINOJSON:[^=]+=(.+)$', cache.read_text(), re.M)
        if override:
            json_include = Path(override[1]) / 'src'
    # Service HAL fault stub throws on simulated power cuts; UI above retains -fno-exceptions.
    # The real Library owns native cover lookup. Reuse the index harness's
    # cache-path/file-kind seams, not native EPUB parsing or board drivers.
    # These flags describe a host board; do not compile cover support out.
    # The isolated UI/public-header compilation above stays unchanged.
    subprocess.run(common + ['-fexceptions', '-DSIMULATOR', '-Wno-unused-parameter',
                   '-DCROSSINK_APP_CAP_TOUCH=0', '-DCROSSINK_APP_CAP_USB_DRIVE=0',
                   '-I' + str(ROOT / 'test/host/device_index/stubs'),
                   '-I' + str(ROOT / 'include'), '-I' + str(ROOT / 'lib/GfxRenderer'),
                   '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'test/host/file_publish/stubs'), '-I' + str(ROOT / 'lib/Memory'), '-I' + str(ROOT / 'lib/uzlib/src'), '-I' + str(json_include), str(crc), str(ROOT / 'test/host/booksync_contract.cpp'),
                   str(ROOT / 'src/booksync/services/Library.cpp'), str(ROOT / 'src/booksync/services/AccountSignIn.cpp'), str(ROOT / 'src/booksync/services/DeviceBridge.cpp'),
                   *[str(ROOT / ('src/booksync/' + source)) for source in (
                       'services/Connections.cpp','services/Reminders.cpp','services/RemindersFacade.cpp','services/Delivery.cpp','server/bookorbit/LiveAdapter.cpp','server/bookorbit/Catalog.cpp','services/Queries.cpp', 'services/QueryDirectory.cpp','storage/BrowseIndex.cpp','storage/ProjectionStore.cpp','services/Account.cpp','server/bookorbit/Auth.cpp','services/DeviceIndex.cpp','services/ReadModel.cpp','services/SdIndexSource.cpp','services/widgets/Today.cpp','services/widgets/Pages.cpp','services/widgets/Week.cpp','services/widgets/Streak.cpp','services/widgets/StatsWorker.cpp','services/ReadingStats.cpp','storage/PageJournal.cpp','services/widgets/Year.cpp','services/widgets/Monthly.cpp','services/widgets/When.cpp','services/widgets/Records.cpp','services/widgets/Goal.cpp','services/widgets/Forecast.cpp','services/NativePersonalSource.cpp','services/SavedNativePassages.cpp','services/PersonalWorker.cpp','services/PersonalReading.cpp','services/Clock.cpp','services/widgets/Clock.cpp','services/widgets/Moon.cpp','services/widgets/Continue.cpp','services/widgets/BookList.cpp','services/widgets/Library.cpp','services/widgets/Lists.cpp','services/widgets/PersonalWidgets.cpp','services/NativeHistory.cpp','services/LayoutEditor.cpp','services/LayoutGeometry.cpp','services/Layout.cpp','storage/LayoutStore.cpp','storage/Index.cpp','storage/FilePublish.cpp','storage/Identity.cpp','storage/LifecycleJournal.cpp','storage/NativeArchive.cpp','reader/Capture.cpp','reader/CaptureBinding.cpp','reader/Locator.cpp','services/DustWorker.cpp','services/DustCapture.cpp','storage/SourceFile.cpp','services/BatteryCapture.cpp','services/BatteryWorker.cpp','services/widgets/Battery.cpp','services/Battery.cpp','storage/BatteryJournal.cpp','services/NativeYearAgo.cpp','server/bookorbit/AchievementSummary.cpp','server/bookorbit/AchievementCache.cpp','services/widgets/Achievements.cpp','services/widgets/AchievementsWorker.cpp','services/widgets/Glyph.cpp','services/widgets/Word.cpp','services/WordWorker.cpp','services/LookupPool.cpp','services/LookupHistorySource.cpp','services/SavedLookupPoolSource.cpp','services/widgets/Buddy.cpp','services/widgets/Highlight.cpp','services/widgets/Sync.cpp','services/widgets/Light.cpp','services/widgets/QuickControls.cpp','services/widgets/NextStop.cpp','reader/ChapterCapture.cpp','reader/IdentityClaim.cpp','services/SavedChanges.cpp','storage/SettingsGeneration.cpp','services/Recovery.cpp','services/IncomingFinish.cpp','services/ProgressView.cpp','services/PositionPolicy.cpp','storage/LocalReading.cpp','storage/SourcePaths.cpp','storage/PositionStore.cpp','server/bookorbit/AuthRejection.cpp','services/BookRemoval.cpp','services/BookStatus.cpp','services/BookFileAccess.cpp','services/Finish.cpp','services/Acquisition.cpp',
                    )],
                   str(ROOT / 'src/booksync/server/bookorbit/Factory.cpp'), str(ROOT / 'test/host/live_adapter/OfflineHttp.cpp'), str(ROOT / 'test/host/live_adapter/OfflineAccount.cpp'), str(obj), *([] if sys.platform == 'darwin' else ['-lcrypto']), '-o', str(app)], check=True)
    for boot in range(2):
        subprocess.run([str(app)], check=True)
print('BookSync Library: UI-only compile/link and two offline stub boots PASS')
