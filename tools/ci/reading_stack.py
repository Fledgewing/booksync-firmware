"""Compile F39's fixed workspaces without large compiler-generated stack frames."""
Import("env")  # noqa: F821 (PlatformIO/SCons)


def bounded_reading_frame(node_env, node):
    # Fixed arrays belong to caller-owned workspaces. In particular an aggregate
    # reset must never silently materialize a 6 KiB temporary on a 4 KiB task.
    return node_env.Object(node, CCFLAGS=node_env["CCFLAGS"] + [
        "-fstack-usage", "-Wstack-usage=256", "-Werror=stack-usage=256",
    ])


env.AddBuildMiddleware(bounded_reading_frame, "*/PersonalReading.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/ReadingStats.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Continue.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/BookList.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Library.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Lists.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/PersonalWidgets.cpp")

# F20 keeps payloads in borrowed worker storage; retain exact hardware frame
# measurements separately from F39's stricter pure-projection gate.
def finish_frames(node_env, node):
    return node_env.Object(node, CCFLAGS=node_env["CCFLAGS"] + ["-fstack-usage"])

env.AddBuildMiddleware(finish_frames, "*/Finish.cpp")
env.AddBuildMiddleware(finish_frames, "*/SyncOwner.cpp")

def bounded_reminder_frame(node_env, node):
    # R1 permits one rollback/codec record, never a list/schedule temporary.
    return node_env.Object(node, CCFLAGS=node_env["CCFLAGS"] + [
        "-fstack-usage", "-Wstack-usage=1024", "-Werror=stack-usage=1024",
    ])


env.AddBuildMiddleware(bounded_reminder_frame, "*/Reminders.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/RemindersFacade.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/RemindersStore.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/RemindersRuntime.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/SeriesPlan.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/SeriesQueue.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/SeriesQueueStore.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/SeriesFlow.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/Series.cpp")
# F40w projections share the same small-frame requirement as their F39 source.
env.AddBuildMiddleware(bounded_reading_frame, "*/widgets/StatsWorker.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Week.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Streak.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Year.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Monthly.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Today.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Pages.cpp")


def bounded_native_application_frame(node_env, node):
    # Borrowed metadata and one small codec header/publication control block;
    # raw captures/reviews and digest buffers remain in reusable worker storage.
    return node_env.Object(node, CCFLAGS=node_env["CCFLAGS"] + [
        "-fstack-usage", "-Wstack-usage=512", "-Werror=stack-usage=512",
    ])


for source in ("SourceFile.cpp", "ProgressCapture.cpp", "NativeCaptureGate.cpp",
               "NativeProgress.cpp", "NativeStateStore.cpp", "NativeState.cpp",
               "AnnotationRecord.cpp", "AnnotationSpool.cpp", "AnnotationApplication.cpp", "AnnotationWorkspaceSD.cpp",
               "AnnotationReplica.cpp", "NativeAnnotationLedger.cpp", "IdentityClaim.cpp", "IdentityArchive.cpp",
               "NativeBookmarkFile.cpp", "NativeClippingFile.cpp", "AnnotationIndex.cpp", "AnnotationNativeSD.cpp",
               "AnnotationLocator.cpp", "ChapterTextAnchor.cpp", "NativeTrust.cpp", "PhaseJson.cpp", "PhasePayload.cpp", "PhaseHttp.cpp", "LifecycleFinish.cpp", "LiveCopies.cpp", "LiveSync.cpp", "LiveSyncPhases.cpp", "NativeDelivery.cpp", "MatchBindings.cpp", "SyncScopes.cpp", "PreparedCapture.cpp", "NativeArchive.cpp", "ServiceChoice.cpp", "SyncCheck.cpp", "LibrarySync.cpp", "SyncRuntime.cpp", "Account.cpp", "AccountSignIn.cpp", "LibraryAccount.cpp", "AccountPassword.cpp", "AccountHttp.cpp"):
    env.AddBuildMiddleware(bounded_native_application_frame, "*/" + source)
env.AddBuildMiddleware(bounded_reminder_frame, "*/ReminderPresenter.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/DueSheet.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/RemindersFormat.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/When.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Records.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Goal.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Forecast.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/ReminderSettingsScreen.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/ui/reminders/Settings.cpp")

env.AddBuildMiddleware(bounded_reminder_frame, "*/ReminderText.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/ChapterCapture.cpp")

# Native stores retain historical frame budgets; collect the changed methods
# without imposing the new-provider gate on unrelated legacy migrations.
env.AddBuildMiddleware(finish_frames, "*/BookmarkStore.cpp")
env.AddBuildMiddleware(finish_frames, "*/ClippingStore.cpp")
# Lookup words remain in caller-owned workspaces, including aggregate resets.
env.AddBuildMiddleware(bounded_reading_frame, "*/LookupPool.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/LookupHistorySource.cpp")
# Native battery analysis/capture also runs on the constrained main-task stack.
for battery_source in ("*/services/Battery.cpp", "*/BatteryCapture.cpp", "*/BatteryJournal.cpp", "*/BatteryRuntime.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, battery_source)

for battery_widget_source in ("*/BatteryWorker.cpp", "*/services/widgets/Battery.cpp", "*/ui/widgets/Battery.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, battery_widget_source)

env.AddBuildMiddleware(bounded_reading_frame, "*/NativeYearAgo.cpp")
# The retained writer already uses a measured 288-byte frame. Collect its
# evidence while the new dated worker keeps the strict 256-byte gate.
env.AddBuildMiddleware(finish_frames, "*/PageJournal.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/AchievementSummary.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/AchievementCache.cpp")


env.AddBuildMiddleware(bounded_reading_frame, "*/services/widgets/Achievements.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/AchievementsWorker.cpp")

# F40w local eligibility keeps all decode and ranking scratch off task frames.
for source in ("DustCapture.cpp", "DustWorker.cpp", "DustRuntime.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, "*/" + source)

env.AddBuildMiddleware(bounded_reading_frame, "*/Word.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/WordWorker.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/Buddy.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/Highlight.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/NextStop.cpp")

# C3 update selection is member storage, never a Release-sized stack temporary.
env.AddBuildMiddleware(bounded_reading_frame, "*/UpdateFlow.cpp")
env.AddBuildMiddleware(finish_frames, "*/system/Update.cpp")
# C1 keeps network/pairing payloads in fixed service/runtime mailboxes. Cold
# credential-store calls may materialize bounded std::string arguments; screen
# rendering has the same measured 1 KiB ceiling as the shared presentation kit.
env.AddBuildMiddleware(bounded_reading_frame, "*/services/Connections.cpp")
env.AddBuildMiddleware(bounded_native_application_frame, "*/ConnectionsRuntime.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/ConnectionsScreen.cpp")

# Update image/slot workspaces remain members; SDK bounce buffers are <=128B.
for source in ("UpdateDescriptor.cpp", "UpdateImage.cpp", "UpdateNative.cpp", "UpdateProof.cpp", "HalUpdateIo.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, "*/" + source)

for source in ("UpdateFetch.cpp", "UpdateStage.cpp", "SavedWifi.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, "*/" + source)
# SDK HTTP callback/control objects follow the existing network 512-byte budget.
env.AddBuildMiddleware(bounded_native_application_frame, "*/UpdateNetwork.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/UpdateRuntime.cpp")
# C2 keeps journal payloads in storage and one small cached UI controller.
# The journal stays in its existing LTO cohort; measure its new usage() frame
# from final-link records rather than changing historical journal optimization.
env.AddBuildMiddleware(bounded_reading_frame, "*/services/SavedChanges.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/ui/saved_changes/Controller.cpp")
env.AddBuildMiddleware(bounded_native_application_frame, "*/SavedChangesScan.cpp")
env.AddBuildMiddleware(bounded_native_application_frame, "*/SavedChangesRuntime.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/SavedChangesScreen.cpp")

env.AddBuildMiddleware(bounded_reading_frame, "*/SettingsGeneration.cpp")
# C5 keeps ledger/control data bounded and reuses a 96-byte store codec. The
# export validator compares two 96-byte lines (expected/current) under 512 B;
# presentation shares the existing 1 KiB foreground UI frame gate.
env.AddBuildMiddleware(bounded_reading_frame, "*/services/Recovery.cpp")
env.AddBuildMiddleware(bounded_native_application_frame, "*/RecoveryStore.cpp")
env.AddBuildMiddleware(bounded_reading_frame, "*/RecoveryRuntime.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/RecoveryScreen.cpp")

# Coordinator-approved read-only Storage shares C5's foreground frame bounds.
env.AddBuildMiddleware(bounded_reading_frame, "*/services/StorageStatus.cpp")
env.AddBuildMiddleware(bounded_reminder_frame, "*/StorageScreen.cpp")
# C4's pure transactions keep all search/catalog workspaces in their owners.
for source in ("SettingsControls.cpp", "SettingsSecurity.cpp", "CardControls.cpp", "FontAssets.cpp", "ReaderTools.cpp"):
    env.AddBuildMiddleware(bounded_reading_frame, "*/services/" + source)
# Collect native adapter frames separately; keypad/render and retained font APIs
# have cold call-site needs that are not pure transaction workspaces.
for source in ("SettingsControlRuntime.cpp", "SettingsControlScreen.cpp", "SettingsSecurityRuntime.cpp",
               "SettingsSecurityScreen.cpp", "CardControlScreen.cpp", "FontAssetsScreen.cpp", "ReaderToolsScreen.cpp"):
    env.AddBuildMiddleware(finish_frames, "*/" + source)

# The shared SDK HTTP reader uses one fixed 2048-byte body chunk on the existing
# 6144-byte network worker. Keep that cost visible and bounded separately from
# application workspaces; do not relax UpdateRuntime/UpdateNetwork frame gates.
def bounded_http_sdk_frame(node_env, node):
    return node_env.Object(node, CCFLAGS=node_env["CCFLAGS"] + [
        "-fstack-usage", "-Wstack-usage=2304", "-Werror=stack-usage=2304",
    ])
env.AddBuildMiddleware(bounded_http_sdk_frame, "*/HalHttp.cpp")

# Emit and enforce the owned update activity's presentation/control frames.
env.AddBuildMiddleware(bounded_native_application_frame, "*/UpdateScreen.cpp")
