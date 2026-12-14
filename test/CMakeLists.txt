cmake_minimum_required(VERSION 3.16)
project(crosspoint_reader_tests C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723 # v1.17.0
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

add_library(crosspoint_test_common INTERFACE)
find_package(OpenSSL REQUIRED)
target_link_libraries(crosspoint_test_common INTERFACE OpenSSL::Crypto)
target_include_directories(crosspoint_test_common INTERFACE
  ${REPO_ROOT}
  ${REPO_ROOT}/lib
  ${REPO_ROOT}/lib/MemoryBudget
  ${REPO_ROOT}/lib/Memory
)
target_compile_options(crosspoint_test_common INTERFACE
  -Wall
  -Wextra
  -pedantic
)

enable_testing()
include(GoogleTest)

add_subdirectory(streaming_json_parser)
add_subdirectory(release_json_parser)
add_subdirectory(differential_rounding)
add_subdirectory(switch_clock)
add_subdirectory(home_unwind)
add_subdirectory(hyphenation_eval)
add_subdirectory(utf8_compose)
add_subdirectory(unique_codepoint_set)
add_subdirectory(minibidi_arabic)
add_subdirectory(combining_marks)
add_subdirectory(preview_block_locator)
add_subdirectory(text_pool)
add_subdirectory(clip_word_store)
add_subdirectory(clipping_preview)
add_subdirectory(clipping_store)
add_subdirectory(hal_file_write_anchor)
add_subdirectory(dict_layout)
add_subdirectory(reader_progress_save_debouncer)
add_subdirectory(calibre_progress)
add_subdirectory(reader_tilt_page_turn)
add_subdirectory(epub_link_return_state)
add_subdirectory(manual_page_turn_queue)
add_subdirectory(page_count_estimator)
add_subdirectory(book_page_estimate)
add_subdirectory(section_page_index)
add_subdirectory(section_persistence)
add_subdirectory(compact_table_layout)
add_subdirectory(quick_lock)
add_subdirectory(frontlight_schedule)
add_subdirectory(pinch_font_resize)
add_subdirectory(font_catalog_index)
add_subdirectory(ui_font_errors)
add_subdirectory(sd_card_font_intervals)
add_subdirectory(reader_font_sizes)
add_subdirectory(reader_status_bar_tap_target)
add_subdirectory(reader_status_bar_config)
add_subdirectory(date_formatting)
add_subdirectory(two_finger_swipe)
add_subdirectory(edge_slide)
add_subdirectory(option_popup)
add_subdirectory(sleep_wake_policy)
add_subdirectory(sleep_image_deck)
add_subdirectory(firmware_board_tag)
add_subdirectory(ota_staging_guard)
add_subdirectory(font_cache_manager)
add_subdirectory(reader_drawer_model)
add_subdirectory(stable_page_navigation)
add_subdirectory(xtc_navigation)
add_subdirectory(touch_reader_preview)
add_subdirectory(dictionary_word_parts)
add_subdirectory(dictionary_lookup)
add_subdirectory(lookup_history)
add_subdirectory(ligature_guard)
add_subdirectory(chapter_html_slim_parser)
add_subdirectory(korean_line_breaking)
add_subdirectory(input_release_guard)
add_subdirectory(release_suppression)
add_subdirectory(bitmap_resample)
add_subdirectory(png_tone_mapper)
add_subdirectory(bmp_to_bmp)
add_subdirectory(jpeg_decoder)
add_subdirectory(pxc_v2)
add_subdirectory(memory_policy)
add_subdirectory(epub_grayscale)
add_subdirectory(ui_symbol_fallback)
add_subdirectory(absolute_grayscale)
add_subdirectory(buffered_file)
add_subdirectory(ota_boot_switch)
add_subdirectory(http_redirect_policy)
add_subdirectory(http_downloader)
add_subdirectory(hal_file_stream)
add_subdirectory(koreader_xpath_resolver)
add_subdirectory(fs_helpers)
add_subdirectory(persistable_store_atomic)
add_subdirectory(book_reading_stats_atomic)
add_subdirectory(opds_parser)
add_subdirectory(library_text)
add_subdirectory(library_format)
add_subdirectory(library_index_file)
add_subdirectory(content_opf_parser)
add_subdirectory(toc_spine_memo)
add_subdirectory(adobe_font_obfuscation)
add_subdirectory(library_builder)
add_subdirectory(library_input_buffer)
add_subdirectory(library_recent_order)
add_subdirectory(scalable_fonts)
add_subdirectory(glyph_bitmap)
add_subdirectory(daily_reading_stats)
add_subdirectory(stats_storage)
add_subdirectory(sync_files)
add_subdirectory(sync_pending)
add_subdirectory(sync_ids)
add_subdirectory(sync_parked)
add_subdirectory(opds_server_store)
add_subdirectory(support_info)
add_subdirectory(log_retention)
add_subdirectory(screen_calibration)
add_subdirectory(keyboard_tips)
add_subdirectory(interval_selection_layout)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME CrashTaskContextRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_crash_task_context.py)
add_test(NAME EpubBookMetadataBounds
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_epub_book_metadata_bounds.py)
add_test(NAME EpubMetadataBuildIo
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_epub_metadata_build_io.py)
add_subdirectory(frontlight_settings_boot)
add_subdirectory(eego_frontlight)
add_subdirectory(eego_uid)
add_test(NAME TransferReliabilityRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_transfer_reliability.py)
add_test(NAME UsbDriveStorageRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_usb_drive_storage.py)
add_test(NAME ReaderCopyRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_reader_copy_regressions.py)
add_test(NAME WebDavGetRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_webdav_get.py)
add_test(NAME ImageProbeFramebufferRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_image_probe_framebuffer.py)
add_subdirectory(asset_cache_storage)
add_subdirectory(language_cache)
add_subdirectory(hyphenation_pack)
add_test(NAME UploadFailureRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_upload_cancellation.py)
add_test(NAME StorageAndBrowsingRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_storage_and_browsing_ports.py)
add_test(NAME PiccoSleepRenderLockRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_picco_sleep_render_lock.py)
add_test(NAME RecentTxtProgressRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_recent_txt_progress.py)
add_test(NAME DecodedImageRevisionRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_decoded_image_revision.py)
add_test(NAME OptimizerCacheSeedRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_optimizer_cache_seed.py)
add_test(NAME WifiAutoConnectRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_wifi_auto_connect.py)
add_subdirectory(book_loading_feedback)
add_subdirectory(otf_fonts)
add_subdirectory(asset_catalog)
add_subdirectory(asset_download)
add_subdirectory(asset_companion_index)
add_subdirectory(asset_companion_store)
add_subdirectory(http_header)
add_subdirectory(swipe_delete)
add_subdirectory(touch_action_buttons)
add_test(NAME LanguageAssetPublicationRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_language_asset_publication.py)
add_test(NAME ReleaseDownloadPreparationRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_release_download_preparation.py)
add_test(NAME SleepChargeOverlayRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_sleep_charge_overlay.py)
add_test(NAME DisplaySdkCompatibilityRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_display_sdk_compatibility.py)

add_subdirectory(reading_session_journal)
add_subdirectory(reading_session_checkpoint)
add_subdirectory(protected_paths)
add_subdirectory(plugin_manifest_classification)
add_subdirectory(plugin_catalog_paging)
add_subdirectory(plugin_http_policy)
add_subdirectory(plugin_bundle)
add_test(NAME PluginDownloadLifecycleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_download_lifecycle.py)
add_subdirectory(plugin_picker_layout)
add_subdirectory(plugin_details)
add_subdirectory(reader_session)
add_subdirectory(reader_plugin_events)
add_subdirectory(plugin_event_outbox)
add_subdirectory(ipc_task_stack)
add_subdirectory(hal_power_manager)
add_subdirectory(hal_frontlight)
add_subdirectory(picco_slide_switch)
add_subdirectory(input_wake)
add_subdirectory(button_navigation)
add_subdirectory(button_capture)
add_test(NAME ReaderRestartStatsRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_reader_restart_stats.py)
add_test(NAME ReaderStatsLatencyRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_reader_stats_latency.py)
add_test(NAME BookmarkListMemoryRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_bookmark_list_memory.py)
add_subdirectory(bookmark_store)
add_test(NAME UpstreamPortRegressions
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_upstream_ports.py)
add_test(NAME ListTimingBudget
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/tools/test/test_emu012_list_timing.py)
add_test(NAME ListRouteTimingBudget
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/tools/test/test_emu012_routes_timing.py)
add_test(NAME ScalableAssetCompression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_scalable_asset_compression.py)
add_test(NAME SharedBuiltinFontTables
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_shared_builtin_font_tables.py)
add_subdirectory(gif_support)
add_subdirectory(clipping_sync)
add_subdirectory(progress_slots)
add_test(NAME PiccoDisplayIdleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_picco_display_idle.py)
add_test(NAME PluginNetworkBootRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_network_boot.py)
FetchContent_GetProperties(arduinojson)
add_test(NAME PluginJobHeapRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_job_heap.py
    --json-include ${arduinojson_SOURCE_DIR}/src)
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
  add_test(NAME TransferWebSocketRegression
    COMMAND ${NODE_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_transfer_websocket.cjs)
endif()
add_subdirectory(progress_sync)
add_test(NAME WebDavCredentialsRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_webdav_credentials.py)
add_test(NAME TlsFragmentConfigRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_tls_fragment_config.py)
add_test(NAME IdleTtfLookaheadGuardsTest
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_idle_ttf_lookahead.py)
add_subdirectory(xtc_parser)

add_test(NAME EegoPanelIdleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_eego_panel_idle.py)

# BookSync synthetic legacy corpus and retained production reader baseline.
add_subdirectory(host/reader_baseline)

add_subdirectory(host/file_publish)
add_subdirectory(host/segment_slots)
add_test(NAME NativeWritersRetired
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/host/test_native_writers_retired.py)
add_test(NAME BookSyncClockAfterWifi
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/host/test_clock_after_wifi.py)

add_subdirectory(host/lifecycle_journal)
add_subdirectory(host/tailnet)
add_subdirectory(host/identity)
add_subdirectory(host/locator)
# F04 production Library/Home policy and retired-symbol rejection.
add_test(NAME BookSyncHomeContract COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/tools/test/test-library-contract.py)
add_test(NAME BookSyncHomeMapGuard COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/tools/test/test-home-map.py --self-test)

add_subdirectory(host/reader_capture)
add_subdirectory(host/native_evidence)
add_subdirectory(host/native_application)
add_subdirectory(host/native_annotations)
add_subdirectory(host/delivery)
add_subdirectory(host/device_index)
add_subdirectory(host/admission)

add_subdirectory(host/sync_owner)
add_subdirectory(host/layout)
add_subdirectory(host/account)
add_subdirectory(host/update_verify)
add_subdirectory(host/catalog)
add_subdirectory(host/catalog_jobs)

add_subdirectory(host/lifecycle_match)
add_subdirectory(host/widget_host)
add_subdirectory(host/import_identity)
add_subdirectory(host/credentials)
add_subdirectory(host/version)
add_subdirectory(host/lifecycle_stats)

add_subdirectory(host/layout_editor)
add_subdirectory(host/lifecycle_state)
add_subdirectory(host/activation)

add_subdirectory(host/download_jobs)
add_subdirectory(host/lifecycle_annotations)
add_subdirectory(host/queries)
add_subdirectory(host/personal_reading)

add_subdirectory(host/account_surface)
add_subdirectory(host/lifecycle_progress)
add_subdirectory(host/copy_jobs)


add_subdirectory(host/update_install)
add_subdirectory(host/cover_jobs)
add_subdirectory(host/clock_provenance)
add_subdirectory(host/position_policy)
add_subdirectory(host/finish)
add_subdirectory(host/live_adapter)
add_subdirectory(host/transport_trust)
add_subdirectory(host/reminders)
add_subdirectory(host/clock_values)

add_subdirectory(host/sleep)
add_subdirectory(host/series_plan)

add_subdirectory(host/series_queue)

add_subdirectory(host/series_ui)
add_subdirectory(host/stats_widgets)
add_subdirectory(host/catalog_surface)
add_subdirectory(host/reminder_presenter)
add_subdirectory(host/native_personal)
add_subdirectory(host/device_bridge)
add_subdirectory(host/reminder_settings)
add_subdirectory(host/chapter_capture)
add_subdirectory(host/time_widgets)
add_subdirectory(host/lookup_capture)

add_subdirectory(host/lookup_pool)
add_subdirectory(host/continue_widget)

add_subdirectory(host/home_viewport)
add_subdirectory(host/battery_source)

add_subdirectory(host/booklist_widget)
add_subdirectory(host/booklist_renderer)
add_subdirectory(host/battery_widget)
add_subdirectory(host/native_yearago)

add_subdirectory(host/year_ago)
add_subdirectory(host/achievement_source)
add_subdirectory(host/achievements_widget)
add_subdirectory(host/dust_capture)

add_subdirectory(host/dust_widget)
add_subdirectory(host/glyph_widget)
add_subdirectory(host/word_widget)
add_subdirectory(host/buddy_widget)
add_subdirectory(host/highlight_widget)
add_subdirectory(host/sync_widget)
add_subdirectory(host/light_controls)
add_subdirectory(host/next_stop)


add_subdirectory(host/collection_widgets)

add_subdirectory(host/collection_renderers)


add_subdirectory(host/personal_renderer)
add_subdirectory(host/personal_widgets)
add_subdirectory(host/widget_profile)

add_subdirectory(host/phase_http)

add_subdirectory(host/sync_runtime)

add_subdirectory(host/sync_scopes)

add_subdirectory(host/native_archive)

add_subdirectory(host/service_choice)

add_subdirectory(host/sync_check)

add_subdirectory(host/recovery)
add_subdirectory(host/connections)
add_subdirectory(host/saved_changes)
add_subdirectory(host/settings_controls)

add_subdirectory(host/settings_security)

add_subdirectory(host/card_controls)

add_subdirectory(host/font_assets)

add_subdirectory(host/reader_tools)
include(host/WidgetHostSuite.cmake)
add_subdirectory(credential_decode)

add_subdirectory(host/about)
add_subdirectory(retired_native)

add_subdirectory(host/progress_view)
add_subdirectory(host/read_only_sweep)
add_subdirectory(host/acquisition)
add_subdirectory(host/book_status)
add_subdirectory(host/book_removal)
add_subdirectory(host/book_detail)

add_test(NAME BookSyncDetailElementAudit
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_detail_elements.py)

add_test(NAME SleepArtCaptions
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_sleep_art.py)

# Scan after every member target exists, including Library producers/Details.
include(ProgressSupport.cmake)

add_subdirectory(host/device_gestures)

add_subdirectory(host/gzip)

add_test(NAME SimulatorRendererFallback
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_simulator_renderer.py)

add_test(NAME ReaderRefreshStorageRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_reader_refresh_storage.py ${REPO_ROOT})
