cmake_minimum_required(VERSION 3.16)
project(bitrix24_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network WebSockets)
find_package(Qt6 QUIET COMPONENTS Test)

# Line coverage (gcc/clang): configure a separate build directory, e.g. build-cov,
# with -DBX_COVERAGE=ON, run ctest there, then build the `coverage` target.
option(BX_COVERAGE "Instrument the build for line coverage (gcc --coverage)" OFF)
if(BX_COVERAGE)
    if(MSVC)
        message(FATAL_ERROR "BX_COVERAGE needs gcc or clang")
    endif()
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_custom_target(coverage
        COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/scripts/coverage_report.py
                --build ${CMAKE_BINARY_DIR} --source ${CMAKE_SOURCE_DIR}
                --output ${CMAKE_BINARY_DIR}/coverage.md
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Collecting line coverage of src/** into coverage.md"
        VERBATIM)
endif()

# --- core library: models, backends, transport, push/pull -------------------
add_library(bxcore STATIC
    src/app/autostart.cpp
    src/app/single_instance.cpp
    src/core/operations.h
    src/core/operations.cpp
    src/core/operation_catalog.h
    src/core/operation_catalog.cpp
    src/core/models.h
    src/core/chat_categories.h
    src/core/keyboard_buttons.h
    src/core/keyboard_buttons.cpp
    src/core/message_markup.cpp
    src/core/worktime.h
    src/core/portal_culture.h
    src/core/portal_culture.cpp
    src/core/domain_api.h
    src/core/domain_api.cpp
    src/core/domain_registry.h
    src/core/domain_registry.cpp
    src/core/worktime/worktime_api.h
    src/core/worktime/worktime_api.cpp
    src/core/worktime/colleague_workday.h
    src/core/worktime/colleague_workday.cpp
    src/core/worktime/demo_worktime.h
    src/core/worktime/demo_worktime.cpp
    src/core/calendar/calendar_models.h
    src/core/calendar/calendar_models.cpp
    src/core/calendar/calendar_api.h
    src/core/calendar/calendar_api.cpp
    src/core/calendar/demo_calendar.h
    src/core/calendar/demo_calendar.cpp
    src/core/calendar/calendar_refusal.h
    src/core/calendar/calendar_refusal.cpp
    src/core/calendar/calendar_busy.h
    src/core/calendar/calendar_busy.cpp
    src/core/employees/employee_schema.h
    src/core/employees/employee_schema.cpp
    src/core/employees/employee_filter.h
    src/core/employees/employee_filter.cpp
    src/core/employees/employees_api.h
    src/core/employees/employees_api.cpp
    src/core/employees/demo_employees.h
    src/core/employees/demo_employees.cpp
    src/core/backend.h
    src/core/chat_preferences.h
    src/core/chat_preferences.cpp
    src/core/session.h
    src/signin/session_capture.h
    src/signin/session_capture.cpp
    src/signin/session_restore.h
    src/signin/session_restore.cpp
    src/core/tunables.h
    src/core/origin_guard.h
    src/core/origin_guard.cpp
    src/core/link_resolvers.h
    src/core/link_resolvers.cpp
    src/core/link_resolver.h
    src/core/function_link_resolver.h
    src/core/nav_target.h
    src/core/demo_backend.h
    src/core/demo_backend.cpp
    src/core/demo_backend_media.cpp
    src/core/notification_targets.h
    src/core/notification_targets.cpp
    src/core/json_text.h
    src/core/visible_areas.h
    src/core/universal/entity_key.h
    src/core/universal/entity_schema.h
    src/core/universal/field_booking.h
    src/core/universal/field_composite.cpp
    src/core/universal/field_composite.h
    src/core/universal/field_descriptor.h
    src/core/universal/field_error.h
    src/core/universal/field_file.h
    src/core/universal/field_filter.h
    src/core/universal/field_filter.cpp
    src/core/universal/filter_period.h
    src/core/universal/filter_period.cpp
    src/core/universal/filter_condition.h
    src/core/universal/filter_condition.cpp
    src/core/universal/saved_filter.h
    src/core/universal/saved_filter_store.h
    src/core/universal/saved_filter_store.cpp
    src/core/universal/field_format.h
    src/core/universal/field_link.h
    src/core/universal/field_money.cpp
    src/core/universal/field_money.h
    src/core/universal/field_multifield_item.h
    src/core/universal/field_option.h
    src/core/universal/field_reference.h
    src/core/universal/field_requirement_rule.h
    src/core/universal/field_type.h
    src/core/universal/field_value.cpp
    src/core/universal/field_value.h
    src/core/universal/memory_record_source.cpp
    src/core/universal/memory_record_source.h
    src/core/universal/record.cpp
    src/core/universal/record.h
    src/core/universal/record_patch.cpp
    src/core/universal/record_patch.h
    src/core/universal/entity_search_hit.h
    src/core/universal/entity_search.h
    src/core/universal/unavailable_entity_search.h
    src/core/universal/unavailable_entity_search.cpp
    src/core/universal/record_query.h
    src/core/universal/record_rights.h
    src/core/universal/record_source.cpp
    src/core/universal/record_source.h
    src/core/universal/record_source_error.h
    src/core/universal/static_schema.cpp
    src/core/universal/static_schema.h
    src/core/universal/demo_records.h
    src/core/universal/demo_records.cpp
    src/core/universal/card_section.h
    src/core/universal/card_layout.h
    src/core/universal/card_layout.cpp
)
qt_add_resources(bxcore "demo_media" PREFIX "/demo" BASE assets
    FILES assets/demo/voice.ogg assets/demo/clip.mp4 assets/icons/128.png)
target_include_directories(bxcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(bxcore PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets)
if(WIN32)
    target_compile_definitions(bxcore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# --- cloud library: portal transport, services, pull; the ui never links it --
add_library(bxcloud STATIC
    src/cloud/cloud_backend.h
    src/cloud/portal_http.h
    src/cloud/portal_http.cpp
    src/cloud/operation_dispatcher.h
    src/cloud/operation_dispatcher.cpp
    src/cloud/request_generation.h
    src/cloud/request_generation.cpp
    src/cloud/cloud_rows.cpp
    src/cloud/cloud_rows_rich.cpp
    src/cloud/task_card_fields.cpp
    src/cloud/tasks_service.cpp
    src/cloud/tasks_service_create.cpp
    src/cloud/tasks_service_edit.cpp
    src/cloud/tasks_service_observers.cpp
    src/cloud/tasks_service_checklist.cpp
    src/cloud/tasks_service_relations.cpp
    src/cloud/tasks_service_history.cpp
    src/cloud/tasks_service_attachments.cpp
    src/cloud/projects_service.cpp
    src/cloud/projects_service_board.cpp
    src/cloud/projects_service_chats.cpp
    src/cloud/cloud_backend.cpp
    src/cloud/cloud_backend_facade.cpp
    src/cloud/cloud_link_previews.cpp
    src/cloud/cloud_channels.cpp
    src/cloud/cloud_chat_fields.cpp
    src/cloud/cloud_chat_metadata.cpp
    src/cloud/chat_timeline.cpp
    src/cloud/cloud_chat_assets.cpp
    src/cloud/cloud_message_uploads.cpp
    src/cloud/cloud_message_downloads.cpp
    src/cloud/cloud_message_decoder.cpp
    src/cloud/cloud_avatars.cpp
    src/cloud/notifications_service.h
    src/cloud/notifications_service.cpp
    src/cloud/notification_popups.cpp
    src/cloud/pull_channel.h
    src/cloud/pull_channel.cpp
    src/cloud/pull_event.h
    src/cloud/pull_router.h
    src/cloud/pull_router.cpp
    src/cloud/pull_watches.h
    src/cloud/pull_watches.cpp
    src/cloud/watch_handle.h
    src/cloud/watch_handle.cpp
    src/cloud/cloud_people.cpp
    src/cloud/cloud_chat_badges.cpp
    src/cloud/chats_service.cpp
    src/cloud/chats_service_pull.cpp
    src/cloud/chats_service_history.cpp
    src/cloud/chats_service_search.cpp
    src/cloud/chats_service_actions.cpp
    src/cloud/chats_service_polls.cpp
    src/cloud/cloud_portal_status.cpp
    src/cloud/worktime/cloud_worktime.h
    src/cloud/worktime/cloud_worktime.cpp
    src/cloud/calendar/cloud_calendar.h
    src/cloud/calendar/cloud_calendar.cpp
    src/cloud/employees/employee_decoder.h
    src/cloud/employees/employee_decoder.cpp
    src/cloud/employees/employee_request.h
    src/cloud/employees/employee_request.cpp
    src/cloud/employees/cloud_employee_source.h
    src/cloud/employees/cloud_employee_source.cpp
    src/cloud/employees/cloud_employees.h
    src/cloud/employees/cloud_employees.cpp
    src/cloud/cloud_module.h
    src/cloud/cloud_module_host.h
    src/cloud/cloud_portal_culture.h
    src/cloud/cloud_portal_culture.cpp
    src/cloud/chats_module.h
    src/cloud/chats_module.cpp
    src/cloud/tasks_module.h
    src/cloud/tasks_module.cpp
    src/cloud/projects_module.h
    src/cloud/projects_module.cpp
    src/cloud/notifications_module.h
    src/cloud/notifications_module.cpp
)
target_link_libraries(bxcloud PUBLIC bxcore)

# --- application ----------------------------------------------------------
add_library(bxwidgets STATIC
    src/ui/main_window.h
    src/ui/incoming_call_banner.cpp
    src/ui/notifications_panel.h
    src/ui/notifications_panel.cpp
    src/ui/notifications_panel_actions.cpp
    src/ui/notifications_panel_history.cpp
    src/ui/notifications_panel_read.cpp
    src/ui/notifications_panel_rows.cpp
    src/ui/notifications_panel_settings.cpp
    src/ui/projects_panel.cpp
    src/ui/projects_panel_directory.cpp
    src/ui/projects_panel_board.cpp
    src/ui/projects_panel_tasks.cpp
    src/ui/projects_panel_errors.cpp
    src/ui/projects_panel.h
    src/ui/workspace_presentation.cpp
    src/ui/task_card_controller.h
    src/ui/task_card_controller.cpp
    src/ui/task_card_controller_events.cpp
    src/ui/task_card_controller_errors.cpp
    src/ui/task_card_controller_history.cpp
    src/ui/task_card_controller_files.cpp
    src/ui/main_window.cpp
    src/ui/main_window_ui.cpp
    src/ui/main_window_avatars.cpp
    src/ui/main_window_files.cpp
    src/ui/main_window_sections.cpp
    src/ui/avatar_painter.cpp
    src/ui/chat_mute_action.cpp
    src/ui/colleague_workday_badge.h
    src/ui/colleague_workday_badge.cpp
    src/ui/colleague_workday_watch.h
    src/ui/colleague_workday_watch.cpp
    src/ui/card_row_painter.cpp
    src/ui/directory_row_painter.cpp
    src/ui/file_preview_painter.cpp
    src/ui/special_message_painter.cpp
    src/ui/file_row_layout.cpp
    src/ui/link_preview_painter.cpp
    src/ui/message_row_layout.cpp
    src/ui/message_row_painter.cpp
    src/ui/notice_row_painter.cpp
    src/ui/preview_animation.cpp
    src/ui/row_interaction.cpp
    src/ui/row_paint_primitives.cpp
    src/ui/row_painter.cpp
    src/ui/row_text_selection.cpp
    src/ui/workspace_directory.cpp
    src/ui/workspace_row_style.cpp
    src/ui/workspace_rows.cpp
    src/ui/workspace_theme.cpp
    src/ui/workspace_viewed_by_line.cpp
    src/ui/theme.cpp
    src/ui/widget_role.cpp
    src/ui/avatar_badge.cpp
    src/ui/chat_composer.cpp
    src/ui/chat_image_previews.cpp
    src/ui/preview_disk_cache.h
    src/ui/preview_disk_cache.cpp
    src/ui/chat_photo_canvas.cpp
    src/ui/chat_photo_dialog.cpp
    src/ui/chat_text_edit.cpp
    src/ui/conversation_canvas.cpp
    src/ui/emoji_panel.cpp
    src/ui/emoji_tile.cpp
    src/ui/gantt_rows.cpp
    src/ui/glyph_button.cpp
    src/ui/history_list.cpp
    src/ui/history_list_interaction.cpp
    src/ui/loading_clock.cpp
    src/ui/loading_indicator.cpp
    src/ui/mention_suggestion_delegate.cpp
    src/ui/name_dialog.cpp
    src/ui/people_suggestions.cpp
    src/ui/forward_dialog.h
    src/ui/forward_dialog.cpp
    src/ui/forward_row_delegate.h
    src/ui/forward_row_delegate.cpp
    src/ui/choice_chips.h
    src/ui/choice_chips.cpp
    src/ui/photo_viewer_input.cpp
    src/ui/pinned_message_bar.cpp
    src/ui/portal_dnd_control.cpp
    src/ui/reaction_palette.cpp
    src/ui/requisite_avatar.cpp
    src/ui/section_rail_painter.cpp
    src/ui/section.h
    src/ui/section_descriptor.h
    src/ui/section_host.h
    src/ui/section_registry.cpp
    src/ui/navigator.h
    src/ui/navigator.cpp
    src/ui/legacy_section_host.h
    src/ui/chat_section.cpp
    src/ui/projects_section.cpp
    src/ui/notifications_section.cpp
    src/ui/worktime_section.cpp
    src/ui/universal/time_grid_item.h
    src/ui/universal/time_grid_layout.h
    src/ui/universal/time_grid_layout.cpp
    src/ui/universal/time_grid_item_text.h
    src/ui/universal/time_grid_item_text.cpp
    src/ui/universal/month_grid_layout.h
    src/ui/universal/month_grid_layout.cpp
    src/ui/calendar/calendar_culture.h
    src/ui/calendar/calendar_culture.cpp
    src/ui/calendar/calendar_period.h
    src/ui/calendar/calendar_period.cpp
    src/ui/calendar/calendar_grid_items.h
    src/ui/calendar/calendar_grid_items.cpp
    src/ui/calendar/calendar_panel.h
    src/ui/calendar/calendar_panel.cpp
    src/ui/calendar/calendar_sidebar.h
    src/ui/calendar/calendar_sidebar.cpp
    src/ui/calendar/mini_calendar.h
    src/ui/calendar/mini_calendar.cpp
    src/ui/calendar/calendar_section.h
    src/ui/calendar/calendar_section.cpp
    src/ui/employees/employee_filter_bar.h
    src/ui/employees/employee_filter_bar.cpp
    src/ui/employees/employees_section.h
    src/ui/employees/employees_section.cpp
    src/ui/universal/time_grid_state.h
    src/ui/universal/time_grid_block_painter.h
    src/ui/universal/time_grid_block_painter.cpp
    src/ui/universal/time_grid_canvas.h
    src/ui/universal/time_grid_canvas.cpp
    src/ui/universal/time_grid_header.h
    src/ui/universal/time_grid_header.cpp
    src/ui/universal/time_grid.h
    src/ui/universal/accessible_items.h
    src/ui/universal/item_list_accessible.h
    src/ui/universal/item_list_accessible.cpp
    src/ui/universal/item_list_entry_accessible.h
    src/ui/universal/item_list_entry_accessible.cpp
    src/ui/universal/time_grid.cpp
    src/ui/universal/month_grid.h
    src/ui/universal/month_grid.cpp
    src/ui/universal/agenda_row_painter.h
    src/ui/universal/agenda_row_painter.cpp
    src/ui/universal/agenda_list.h
    src/ui/universal/agenda_list.cpp
    src/ui/universal/field_cell.h
    src/ui/universal/field_cell_culture.h
    src/ui/universal/field_cell_renderer.h
    src/ui/universal/field_cell_renderer.cpp
    src/ui/universal/field_cell_painter.h
    src/ui/universal/field_cell_painter.cpp
    src/ui/universal/record_list_model.h
    src/ui/universal/record_list_model.cpp
    src/ui/universal/record_list_view.h
    src/ui/universal/record_list_view.cpp
    src/ui/universal/filter_chip.h
    src/ui/universal/filter_chip.cpp
    src/ui/universal/filter_condition_text.h
    src/ui/universal/filter_condition_text.cpp
    src/ui/universal/filter_condition_editor.h
    src/ui/universal/filter_condition_editor.cpp
    src/ui/universal/filter_condition_dialog.h
    src/ui/universal/filter_condition_dialog.cpp
    src/ui/universal/record_filter_bar.h
    src/ui/universal/record_filter_bar.cpp
    src/ui/universal/card_extension.h
    src/ui/universal/card_extension_registry.h
    src/ui/universal/card_extension_registry.cpp
    src/ui/universal/card_value_view.h
    src/ui/universal/card_value_view.cpp
    src/ui/universal/record_card.h
    src/ui/universal/record_card.cpp
    src/ui/universal/record_card_editing.cpp
    src/ui/universal/field_editor_context.h
    src/ui/universal/field_editor.h
    src/ui/universal/field_editor.cpp
    src/ui/universal/field_editor_factory.h
    src/ui/universal/field_editor_factory.cpp
    src/ui/universal/read_only_field_editor.h
    src/ui/universal/read_only_field_editor.cpp
    src/ui/universal/text_line_field_editor.h
    src/ui/universal/text_line_field_editor.cpp
    src/ui/universal/rich_text_field_editor.h
    src/ui/universal/rich_text_field_editor.cpp
    src/ui/universal/number_field_editor.h
    src/ui/universal/number_field_editor.cpp
    src/ui/universal/money_field_editor.h
    src/ui/universal/money_field_editor.cpp
    src/ui/universal/date_field_editor.h
    src/ui/universal/date_field_editor.cpp
    src/ui/universal/boolean_field_editor.h
    src/ui/universal/boolean_field_editor.cpp
    src/ui/universal/choice_field_editor.h
    src/ui/universal/choice_field_editor.cpp
    src/ui/universal/people_field_editor.h
    src/ui/universal/people_field_editor.cpp
    src/ui/universal/link_field_editor.h
    src/ui/universal/link_field_editor.cpp
    src/ui/universal/multifield_field_editor.h
    src/ui/universal/multifield_field_editor.cpp
    src/ui/universal/file_field_editor.h
    src/ui/universal/file_field_editor.cpp
    src/ui/universal/composite_field_editor.h
    src/ui/universal/composite_field_editor.cpp
    src/ui/universal/multiple_field_editor.h
    src/ui/universal/multiple_field_editor.cpp
    src/ui/universal/field_error_text.h
    src/ui/universal/field_error_text.cpp
    src/ui/nullable_date_time_input.h
    src/ui/nullable_date_time_input.cpp
    src/ui/stage_manager_dialog.cpp
    src/ui/status_line.cpp
    src/ui/status_line.h
    src/ui/task_card_actions.cpp
    src/ui/task_card_dialog.cpp
    src/ui/task_card_requisites.cpp
    src/ui/task_content_list.cpp
    src/ui/task_dates.cpp
    src/ui/task_dates.h
    src/ui/task_description/bb_code.cpp
    src/ui/task_description/decoder.cpp
    src/ui/task_description/input.cpp
    src/ui/task_description/mark.cpp
    src/ui/task_description/safe_document.cpp
    src/ui/task_description_editor.cpp
    src/ui/task_description_view.cpp
    src/ui/task_detail_editor.cpp
    src/ui/task_dialog_controls.cpp
    src/ui/task_edit_form.cpp
    src/ui/task_fields.cpp
    src/ui/task_gantt_view.cpp
    src/ui/entity_picker.cpp
    src/ui/task_picker_choice_delegate.cpp
    src/ui/task_picker_choices.cpp
    src/ui/task_picker_summary.cpp
    src/ui/task_picker_value_label.cpp
    src/ui/task_relations_panel.cpp
    src/ui/task_requisite_row.cpp
    src/ui/task_selection_field.cpp
    src/ui/composer_send_controller.cpp
    src/ui/chat_panel.h
    src/ui/chat_panel.cpp
    src/ui/new_chat_dialog.cpp
    src/ui/chat_panel_directory.cpp
    src/ui/chat_view_bar.cpp
    src/ui/chat_panel_history.cpp
    src/ui/chat_panel_search.cpp
    src/ui/chat_panel_composer.cpp
    src/ui/chat_panel_events.cpp
    src/ui/chat_panel_actions.cpp
    src/ui/history_surface.h
    src/ui/history_surface.cpp
    src/ui/message_files.cpp
    src/ui/message_files_voice.cpp
    src/ui/message_files_polls.cpp
    src/ui/workspace_message_viewers.cpp
    src/ui/reaction_people_card.cpp
    src/ui/workspace_message_previews.cpp
    src/ui/chat_video_previews.cpp
    src/ui/message_menu_window.cpp
    src/ui/public_link_preview.cpp
    src/ui/board_widget.h
    src/ui/board_widget.cpp
    src/ui/board_card_painter.cpp
    src/ui/board_column.cpp
    src/ui/board_column_grip.cpp
    src/ui/board_columns.cpp
    src/ui/board_drag_list.cpp
    src/ui/board_paging.cpp
    src/ui/connection_dialog.h
    src/ui/connection_dialog.cpp
    src/ui/dialog_chrome.cpp
    src/ui/prompt_dialogs.h
    src/ui/prompt_dialogs.cpp
    src/ui/worktime_panel.cpp
    src/ui/calendar/event_text.h
    src/ui/calendar/event_text.cpp
    src/ui/calendar/recurrence_scope_choice.h
    src/ui/calendar/recurrence_scope_choice.cpp
    src/ui/calendar/recurrence_editor.h
    src/ui/calendar/recurrence_editor.cpp
    src/ui/calendar/event_card.h
    src/ui/calendar/event_card.cpp
    src/ui/calendar/busy_planner.h
    src/ui/calendar/busy_planner.cpp
    src/ui/calendar/event_form.h
    src/ui/calendar/event_form.cpp
)
target_link_libraries(bxwidgets PUBLIC bxcore Qt6::Widgets)

# --- composition root: the list of workspace sections ---------------------
add_library(bxsections STATIC src/app/sections.h src/app/sections.cpp)
target_link_libraries(bxsections PUBLIC bxwidgets)

add_library(bxchromesignin STATIC
    src/chromesignin/chrome_signin.h
    src/chromesignin/chrome_signin_internal.h
    src/chromesignin/chrome_signin.cpp
    src/signin/session_store.h
    src/signin/session_store.cpp
)
target_link_libraries(bxchromesignin PUBLIC bxcore)

add_executable(bitrix24-client src/app/main.cpp src/app/desktop_notification.cpp src/app/unread_attention.cpp
    src/app/incoming_call_presenter.cpp src/app/incoming_call_sound.cpp assets/application.qrc)
set_target_properties(bitrix24-client PROPERTIES AUTORCC ON)
target_link_libraries(bitrix24-client PRIVATE bxsections bxcloud bxchromesignin)
if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(bitrix24-client PRIVATE src/app/client_update.cpp)
endif()
if(WIN32)
    # ITaskbarList3 for the unread overlay on the taskbar button.
    target_link_libraries(bitrix24-client PRIVATE ole32 uuid)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(bitrix24-client PRIVATE Qt6::DBus)
endif()

if(MSVC)
    target_compile_options(bxcore PUBLIC /utf-8)
endif()

foreach(target bxcore bxcloud bxchromesignin)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

# --- tests ----------------------------------------------------------------
if(Qt6Test_FOUND)
    enable_testing()
    # TESTS and their properties are directory-scoped in CMake 3.16.
    function(bx_isolate_ctest_directory)
        get_property(test_names DIRECTORY PROPERTY TESTS)
        foreach(name IN LISTS test_names)
            set(home "${CMAKE_BINARY_DIR}/test-home/${name}")
            file(MAKE_DIRECTORY "${home}/config" "${home}/data" "${home}/cache" "${home}/state")
            set_property(TEST "${name}" APPEND PROPERTY ENVIRONMENT
                "HOME=${home}" "XDG_CONFIG_HOME=${home}/config" "XDG_DATA_HOME=${home}/data"
                "XDG_CACHE_HOME=${home}/cache" "XDG_STATE_HOME=${home}/state")
        endforeach()
    endfunction()

    if(WIN32)
        # Directly include the initializer in each Qt Test consumer, including app-less tests.
        target_sources(Qt6::Test INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_test_settings.cpp")
        target_link_libraries(Qt6::Test INTERFACE advapi32)
    endif()
    add_subdirectory(tests)
    add_executable(tst_autostart tests/tst_autostart.cpp)
    target_link_libraries(tst_autostart PRIVATE bxsections Qt6::Test)
    add_test(NAME tst_autostart COMMAND tst_autostart registration initialVisibility profileSetting desktopEntryOverrides)
    set_tests_properties(tst_autostart PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(X11 QUIET)
        find_program(XVFB_RUN xvfb-run)
        if(X11_FOUND AND XVFB_RUN)
            target_compile_definitions(tst_autostart PRIVATE TEST_X11_TRAY)
            target_link_libraries(tst_autostart PRIVATE X11::X11)
            add_dependencies(tst_autostart bitrix24-client)
            add_test(NAME tst_autostart_visibility
                     COMMAND ${XVFB_RUN} -a $<TARGET_FILE:tst_autostart> launchMinimized)
            set_tests_properties(tst_autostart_visibility PROPERTIES ENVIRONMENT "BX_AUTOSTART_XVFB=1;QT_QPA_PLATFORM=xcb")
        endif()
    endif()
    add_executable(tst_history_surface tests/tst_history_surface.cpp)
    target_link_libraries(tst_history_surface PRIVATE bxwidgets Qt6::Test)
    add_test(NAME tst_history_surface COMMAND tst_history_surface)
    set_tests_properties(tst_history_surface PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_ui_workspace_presentation tests/tst_ui_workspace_presentation.cpp)
    target_link_libraries(tst_ui_workspace_presentation PRIVATE bxwidgets Qt6::Test)
    add_test(NAME tst_ui_workspace_presentation COMMAND tst_ui_workspace_presentation)
    set_tests_properties(tst_ui_workspace_presentation PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_ui_widget_access tests/tst_ui_widget_access.cpp)
    target_link_libraries(tst_ui_widget_access PRIVATE bxwidgets Qt6::Test)
    add_test(NAME tst_ui_widget_access COMMAND tst_ui_widget_access)
    set_tests_properties(tst_ui_widget_access PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    target_sources(tst_public_link_preview PRIVATE src/ui/chat_image_previews.cpp src/ui/preview_disk_cache.cpp)
    add_executable(tst_preview_disk_cache tests/tst_preview_disk_cache.cpp)
    target_include_directories(tst_preview_disk_cache PRIVATE src)
    target_link_libraries(tst_preview_disk_cache PRIVATE bxwidgets Qt6::Test)
    add_test(NAME tst_preview_disk_cache COMMAND tst_preview_disk_cache)
    set_tests_properties(tst_preview_disk_cache PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    target_link_libraries(tst_message_markup PRIVATE bxwidgets)
    add_executable(tst_signin_session src/signin/session_capture_test.cpp)
    target_link_libraries(tst_signin_session PRIVATE bxchromesignin Qt6::Test)
    add_test(NAME tst_signin_session COMMAND tst_signin_session)

    add_executable(tst_session_restore tests/tst_session_restore.cpp)
    target_link_libraries(tst_session_restore PRIVATE bxchromesignin Qt6::Test)
    add_test(NAME tst_session_restore COMMAND tst_session_restore)

    add_executable(tst_chrome_signin tests/tst_chrome_signin.cpp)
    target_link_libraries(tst_chrome_signin PRIVATE bxchromesignin Qt6::Test)
    add_test(NAME tst_chrome_signin COMMAND tst_chrome_signin)

    add_executable(tst_connection_dialog tests/tst_connection_dialog.cpp)
    target_link_libraries(tst_connection_dialog PRIVATE bxwidgets Qt6::Test)
    add_test(NAME tst_connection_dialog COMMAND tst_connection_dialog)
    set_tests_properties(tst_connection_dialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(tst_client_update tests/tst_client_update.cpp src/app/client_update.cpp)
    target_include_directories(tst_client_update PRIVATE src)
    target_link_libraries(tst_client_update PRIVATE Qt6::Network Qt6::Test)
    add_test(NAME tst_client_update COMMAND tst_client_update)
    bx_isolate_ctest_directory()
else()
    message(WARNING "Qt6 Test not found - tests are skipped")
endif()

install(TARGETS bitrix24-client RUNTIME DESTINATION bin)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    install(FILES assets/bitrix24-client.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    foreach(size 16 22 24 32 48 64 128 256)
        install(FILES "assets/icons/${size}.png"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
            RENAME bitrix24-client.png)
    endforeach()
endif()
