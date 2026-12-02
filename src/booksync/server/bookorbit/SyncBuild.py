"""Build-only sync cohort and physical compiler evidence; no runtime entry."""
Import('env', 'phase')

if phase == 'compile':
    # The private adapter's many bounded codecs share validation and storage
    # helpers. Optimize that graph together; LTO excludes native reader/SDK
    # objects, and the ELF guard still requires the complete provider.
    c3_flags = ['-msave-restore'] if env.BoardConfig().get('build.mcu') == 'esp32c3' else []
    sync_flags = ['-flto'] + c3_flags
    def adapter_lto(target, source, env, for_signature):
        path = '/' + str(source[0]).replace('\\', '/') if source else ''
        stores = ('FilePublish.cpp', 'Identity.cpp', 'SourceAuthority.cpp', 'SourceFile.cpp',
                  'PositionStore.cpp', 'LifecycleJournal.cpp', 'PageJournal.cpp')
        # F25's separately budgeted Cover entry stays outside the sync cohort.
        private = ('/src/booksync/server/bookorbit/' in path and path.endswith('.cpp')
                   and not path.endswith('/Cover.cpp'))
        storage = any(path.endswith('/src/booksync/storage/' + name) for name in stores)
        native = any(path.endswith(name) for name in (
            '/src/NativeBookmarkFile.cpp', '/src/NativeClippingFile.cpp',
            '/src/booksync/reader/IdentityClaim.cpp', '/src/booksync/reader/IdentityArchive.cpp',
            '/lib/KOReaderSync/ChapterTextAnchor.cpp'))
        if private or storage or native:
            return sync_flags
        # The restored C3 configuration entry makes native Settings and its
        # template-heavy control factories reachable. Optimize foreground activity
        # and theme/component code together with BookSync; reader, HAL/SDK and strict frame-gated
        # product objects retain their existing policies. These files have no
        # ISR/IRAM entry points.
        configuration = (('/src/activities/' in path and '/reader/' not in path) or
                         '/src/components/' in path) or any(path.endswith(name) for name in (
            '/src/activities/ActivityManager.cpp', '/src/SettingsList.cpp', '/src/CrossPointSettings.cpp'))
        if c3_flags and configuration:
            return sync_flags
        # C3 must retain the same app-slot reserve with the complete live graph.
        # Optimize BookSync's application graph together; native CrossInk reader
        # and SDK objects remain outside LTO. Preserve every pure
        # projection/reminder TU's compile-time 256/1024-byte frame gate by
        # leaving those objects outside LTO. Native providers retain their
        # separately checked final-link 512-byte gate above.
        preserved = (
            'PersonalReading.cpp', 'ReadingStats.cpp', 'BookList.cpp',
            'Connections.cpp', 'ConnectionsRuntime.cpp', 'ConnectionsScreen.cpp',
            'SeriesPlan.cpp', 'SeriesQueue.cpp', 'SeriesQueueStore.cpp',
            'SeriesFlow.cpp', 'Series.cpp', 'ChapterCapture.cpp',
            'LookupPool.cpp', 'LookupHistorySource.cpp',
            'Reminders.cpp', 'RemindersFacade.cpp', 'RemindersStore.cpp',
            'RemindersRuntime.cpp', 'ReminderPresenter.cpp', 'DueSheet.cpp',
            'RemindersFormat.cpp', 'ReminderSettingsScreen.cpp', 'Settings.cpp',
            'ReminderText.cpp', 'StatsWorker.cpp', 'Continue.cpp', 'Week.cpp',
            'Streak.cpp', 'Year.cpp', 'Monthly.cpp', 'Today.cpp', 'Pages.cpp',
            'When.cpp', 'Records.cpp', 'Goal.cpp', 'Forecast.cpp',
            'Battery.cpp', 'BatteryCapture.cpp', 'BatteryJournal.cpp',
            'BatteryRuntime.cpp', 'BatteryWorker.cpp', 'NativeYearAgo.cpp',
            'Achievements.cpp', 'AchievementsWorker.cpp',
            'DustCapture.cpp', 'DustWorker.cpp', 'DustRuntime.cpp',
            'Word.cpp', 'WordWorker.cpp', 'Buddy.cpp', 'Highlight.cpp', 'NextStop.cpp',
            'SettingsControls.cpp', 'SettingsSecurity.cpp', 'CardControls.cpp', 'FontAssets.cpp', 'ReaderTools.cpp',
            # Update workspaces retain their strict 256-byte compile-time gates.
            'UpdateFlow.cpp', 'UpdateFetch.cpp', 'UpdateProof.cpp',
            'UpdateDescriptor.cpp', 'UpdateImage.cpp', 'SavedWifi.cpp',
            'UpdateStage.cpp', 'UpdateNative.cpp', 'UpdateRuntime.cpp',
            'services/widgets/Library.cpp', 'services/widgets/Lists.cpp',
            'services/widgets/PersonalWidgets.cpp',
            'SettingsGeneration.cpp', 'SavedChanges.cpp', 'SavedChangesScan.cpp', 'SavedChangesRuntime.cpp',
            'SavedChangesScreen.cpp', 'ui/saved_changes/Controller.cpp',
            # C5's 256/1024-byte compile-time gates must see machine-code frames.
            # Keep only the owned recovery/Storage TUs outside application LTO.
            'services/Recovery.cpp', 'services/StorageStatus.cpp',
            'system/RecoveryRuntime.cpp', 'system/RecoveryScreen.cpp',
            'system/StorageScreen.cpp')
        application = '/src/booksync/' in path and path.endswith('.cpp')
        if c3_flags and application and not path.endswith('/Cover.cpp') and not any(
                path.endswith('/' + name) for name in preserved):
            return sync_flags
        # Foreground C3 functions share compiler-generated register saves. This
        # changes no reader logic and adds no LTO to these objects. None of these
        # task-only sources contains an ISR/IRAM handler; HAL, main and SDK keep
        # their original flags so interrupt/cache-disabled code never calls a
        # flash-resident save helper.
        foreground = any(part in path for part in (
            '/src/activities/', '/lib/Epub/', '/lib/GfxRenderer/',
            '/lib/EpdFont/', '/lib/Txt/', '/lib/Xtc/'))
        return c3_flags if application or foreground else []
    # A SCons flag generator composes with the existing stack-frame middleware;
    # a second Object middleware would try to compile an already-built object.
    env.Append(CCFLAGS=[adapter_lto])
elif phase == 'link':
    # LTO emits frames during the final compiler pass, not initial bytecode
    # compilation. CI measures these final frames against the existing native
    # 512-byte gate; unrelated SDK HTTP buffers retain their own frame policy.
    # Stable build-local LTO objects keep maps attributable without accepting
    # arbitrary absolute temporary paths in the size report.
    flags = ['-flto', '-fstack-usage', '-save-temps=obj']
    if env.BoardConfig().get('build.mcu') == 'esp32c3':
        flags.append('-msave-restore')
    flags.append('-Wl,--undefined=booksync_phase_http_link')
    # LTO can fold metadata probes to a single character. Retain the complete
    # immutable source identity for firmware diagnostics and artifact provenance.
    flags.append('-Wl,--undefined=_ZN8booksync7version12sourceCommitEv')
    env.Append(LINKFLAGS=flags)
else:
    raise ValueError('unknown sync build phase')
