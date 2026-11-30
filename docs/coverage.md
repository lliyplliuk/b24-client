# Покрытие тестами

Цель владельца (2026-11-30) — 100 % строк `src/**`. Тесты проверяют поведение: что видит пользователь и что
уходит на портал. Портал, Chrome, шина D-Bus и keyring в тестах — только локальные заглушки.

## Как мерить

```
cmake -S . -B build-cov -DCMAKE_BUILD_TYPE=Debug -DBX_COVERAGE=ON -DCMAKE_PREFIX_PATH=<Qt>
nice -n 19 ionice -c3 cmake --build build-cov --parallel 2
find build-cov -name '*.gcda' -delete
nice -n 19 ionice -c3 ctest --test-dir build-cov -j2
scripts/coverage_report.py --build build-cov --source . --update-doc docs/coverage.md
scripts/coverage_report.py --build build-cov --source . --file cloud_calendar   # непокрытые строки файла
```

Отчёт считает только `src/**`; одна строка, собранная в несколько целей (например `main.cpp` в бинарнике и
в тесте оболочки), покрыта, если её выполнила любая из них.

## Свод

<!-- coverage:begin -->
Lines: **92.8 %** (44639 of 48100), functions: **95.0 %** (5607 of 5905), files: 547.

### Modules by uncovered lines

| Module | Lines | Covered | Uncovered |
|---|---:|---:|---:|
| src/ui | 29107 | 92.9 % | 2066 |
| src/cloud | 12172 | 92.6 % | 906 |
| src/core | 4685 | 95.5 % | 210 |
| src/app | 1134 | 82.1 % | 203 |
| src/chromesignin | 432 | 91.2 % | 38 |
| src/signin | 570 | 93.3 % | 38 |

### Files under 50 %, by uncovered lines

| File | Lines | Covered | Uncovered | Functions covered |
|---|---:|---:|---:|---:|
| src/ui/gantt_rows.cpp | 31 | 6.5 % | 29 | 1/3 |
| src/ui/universal/item_list_entry_accessible.cpp | 45 | 44.4 % | 25 | 6/11 |
| src/ui/universal/field_error_text.cpp | 21 | 42.9 % | 12 | 1/1 |
| src/ui/universal/item_list_entry_accessible.h | 8 | 25.0 % | 6 | 2/8 |
| src/ui/section_host.h | 5 | 20.0 % | 4 | 1/4 |
| src/ui/universal/card_extension.h | 5 | 20.0 % | 4 | 1/4 |
| src/core/universal/field_booking.h | 3 | 0.0 % | 3 | 0/1 |
| src/core/universal/field_file.h | 5 | 40.0 % | 3 | 2/3 |
| src/ui/main_window.h | 5 | 40.0 % | 3 | 2/5 |
| src/ui/task_description/safe_document.cpp | 2 | 0.0 % | 2 | 0/1 |
| src/ui/board_drag_list.h | 1 | 0.0 % | 1 | 0/1 |

### All files, by uncovered lines

<details><summary>Table</summary>

| File | Lines | Covered | Uncovered | Functions covered |
|---|---:|---:|---:|---:|
| src/app/main.cpp | 624 | 78.7 % | 133 | 57/73 |
| src/ui/public_link_preview.cpp | 350 | 68.0 % | 112 | 22/28 |
| src/cloud/worktime/cloud_worktime.cpp | 608 | 86.7 % | 81 | 41/41 |
| src/ui/chat_panel_actions.cpp | 450 | 84.4 % | 70 | 34/47 |
| src/cloud/cloud_chat_badges.cpp | 507 | 89.7 % | 52 | 33/35 |
| src/ui/message_files.cpp | 371 | 86.3 % | 51 | 38/43 |
| src/ui/universal/record_card.cpp | 614 | 91.7 % | 51 | 38/42 |
| src/cloud/projects_service.cpp | 615 | 91.9 % | 50 | 53/54 |
| src/ui/calendar/event_card.cpp | 438 | 89.7 % | 45 | 39/42 |
| src/cloud/cloud_backend.cpp | 579 | 92.9 % | 41 | 55/57 |
| src/cloud/calendar/cloud_calendar.cpp | 1111 | 96.4 % | 40 | 120/126 |
| src/cloud/chats_service.cpp | 562 | 92.9 % | 40 | 30/34 |
| src/ui/chat_video_previews.cpp | 181 | 77.9 % | 40 | 19/22 |
| src/ui/projects_panel_directory.cpp | 252 | 84.1 % | 40 | 23/23 |
| src/cloud/notification_popups.cpp | 496 | 92.1 % | 39 | 39/42 |
| src/ui/chat_panel_events.cpp | 338 | 88.5 % | 39 | 35/35 |
| src/chromesignin/chrome_signin.cpp | 432 | 91.2 % | 38 | 40/41 |
| src/core/calendar/demo_calendar.cpp | 546 | 93.4 % | 36 | 84/86 |
| src/cloud/chats_service_search.cpp | 341 | 89.7 % | 35 | 24/24 |
| src/ui/universal/record_card_editing.cpp | 388 | 91.0 % | 35 | 28/30 |
| src/ui/universal/record_list_model.cpp | 326 | 89.3 % | 35 | 35/35 |
| src/app/client_update.cpp | 115 | 70.4 % | 34 | 10/14 |
| src/ui/task_card_dialog.cpp | 597 | 94.3 % | 34 | 74/80 |
| src/ui/universal/agenda_list.cpp | 184 | 81.5 % | 34 | 16/20 |
| src/ui/chat_composer.cpp | 516 | 93.6 % | 33 | 69/73 |
| src/cloud/notifications_service.cpp | 490 | 93.5 % | 32 | 49/50 |
| src/cloud/projects_service_board.cpp | 501 | 93.6 % | 32 | 45/45 |
| src/core/message_markup.cpp | 558 | 94.3 % | 32 | 36/36 |
| src/ui/notifications_panel_actions.cpp | 157 | 79.6 % | 32 | 15/18 |
| src/ui/task_card_controller_errors.cpp | 158 | 79.7 % | 32 | 1/1 |
| src/ui/worktime_panel.cpp | 532 | 94.0 % | 32 | 46/46 |
| src/cloud/chats_service_actions.cpp | 255 | 87.8 % | 31 | 20/20 |
| src/ui/calendar/calendar_panel.cpp | 563 | 94.5 % | 31 | 60/61 |
| src/ui/projects_panel_errors.cpp | 89 | 65.2 % | 31 | 1/1 |
| src/ui/board_drag_list.cpp | 73 | 58.9 % | 30 | 4/8 |
| src/cloud/chats_service_history.cpp | 341 | 91.5 % | 29 | 25/26 |
| src/cloud/portal_http.cpp | 582 | 95.0 % | 29 | 57/60 |
| src/cloud/tasks_service_edit.cpp | 258 | 88.8 % | 29 | 17/17 |
| src/ui/gantt_rows.cpp | 31 | 6.5 % | 29 | 1/3 |
| src/ui/project_tools.h | 177 | 83.6 % | 29 | 13/17 |
| src/cloud/cloud_message_downloads.cpp | 304 | 90.8 % | 28 | 20/22 |
| src/ui/calendar/calendar_sidebar.cpp | 436 | 93.8 % | 27 | 50/55 |
| src/ui/calendar/mini_calendar.cpp | 112 | 75.9 % | 27 | 9/11 |
| src/ui/task_card_controller.cpp | 403 | 93.3 % | 27 | 51/57 |
| src/ui/task_description/input.cpp | 197 | 86.3 % | 27 | 16/18 |
| src/ui/universal/time_grid_canvas.cpp | 236 | 88.6 % | 27 | 24/25 |
| src/ui/history_list_interaction.cpp | 329 | 92.1 % | 26 | 26/29 |
| src/ui/calendar/event_form.cpp | 847 | 97.0 % | 25 | 69/73 |
| src/ui/universal/item_list_entry_accessible.cpp | 45 | 44.4 % | 25 | 6/11 |
| src/ui/board_column.cpp | 92 | 73.9 % | 24 | 9/12 |
| src/ui/calendar/event_text.cpp | 182 | 86.8 % | 24 | 20/20 |
| src/ui/history_list.cpp | 560 | 95.7 % | 24 | 55/55 |
| src/ui/task_detail_editor.cpp | 625 | 96.2 % | 24 | 66/66 |
| src/ui/universal/record_filter_bar.cpp | 192 | 87.5 % | 24 | 26/31 |
| src/ui/projects_panel_board.cpp | 175 | 86.9 % | 23 | 22/24 |
| src/ui/reaction_people_card.cpp | 157 | 85.4 % | 23 | 6/8 |
| src/cloud/pull_channel.cpp | 286 | 92.3 % | 22 | 19/24 |
| src/cloud/cloud_message_uploads.cpp | 178 | 88.2 % | 21 | 17/18 |
| src/cloud/projects_service_chats.cpp | 312 | 93.3 % | 21 | 20/20 |
| src/core/notification_targets.cpp | 445 | 95.3 % | 21 | 37/38 |
| src/cloud/cloud_avatars.cpp | 286 | 93.0 % | 20 | 26/27 |
| src/cloud/tasks_service_checklist.cpp | 107 | 81.3 % | 20 | 11/11 |
| src/ui/universal/time_grid.cpp | 234 | 91.5 % | 20 | 37/40 |
| src/cloud/cloud_message_decoder.cpp | 324 | 94.1 % | 19 | 17/17 |
| src/cloud/cloud_chat_assets.cpp | 176 | 89.8 % | 18 | 9/9 |
| src/ui/board_paging.cpp | 152 | 88.2 % | 18 | 17/18 |
| src/ui/chat_panel_search.cpp | 135 | 86.7 % | 18 | 12/13 |
| src/ui/main_window.cpp | 473 | 96.2 % | 18 | 59/60 |
| src/ui/row_text_selection.cpp | 155 | 88.4 % | 18 | 16/16 |
| src/ui/chat_panel_directory.cpp | 470 | 96.4 % | 17 | 40/43 |
| src/ui/notifications_panel_history.cpp | 256 | 93.4 % | 17 | 29/29 |
| src/ui/people_suggestions.cpp | 231 | 92.6 % | 17 | 27/27 |
| src/ui/universal/agenda_row_painter.cpp | 60 | 71.7 % | 17 | 3/3 |
| src/cloud/cloud_rows_rich.cpp | 147 | 89.1 % | 16 | 7/8 |
| src/ui/universal/link_field_editor.cpp | 190 | 91.6 % | 16 | 13/16 |
| src/cloud/cloud_portal_status.cpp | 117 | 87.2 % | 15 | 15/15 |
| src/signin/session_restore.cpp | 135 | 88.9 % | 15 | 10/11 |
| src/ui/row_interaction.cpp | 223 | 93.3 % | 15 | 24/25 |
| src/ui/task_card_controller_events.cpp | 142 | 89.4 % | 15 | 16/18 |
| src/ui/task_card_requisites.cpp | 413 | 96.4 % | 15 | 49/52 |
| src/ui/universal/multifield_field_editor.cpp | 106 | 85.8 % | 15 | 10/11 |
| src/cloud/chat_timeline.cpp | 120 | 88.3 % | 14 | 28/29 |
| src/cloud/cloud_channels.cpp | 138 | 89.9 % | 14 | 12/12 |
| src/ui/projects_panel.cpp | 378 | 96.3 % | 14 | 30/34 |
| src/ui/workspace_message_previews.cpp | 376 | 96.3 % | 14 | 34/34 |
| src/cloud/tasks_service.cpp | 134 | 90.3 % | 13 | 10/10 |
| src/ui/board_columns.cpp | 123 | 89.4 % | 13 | 7/7 |
| src/ui/chat_photo_canvas.cpp | 96 | 86.5 % | 13 | 15/17 |
| src/ui/projects_panel_tasks.cpp | 169 | 92.3 % | 13 | 16/16 |
| src/ui/universal/item_list_accessible.cpp | 45 | 71.1 % | 13 | 8/10 |
| src/ui/universal/month_grid.cpp | 420 | 96.9 % | 13 | 49/49 |
| src/ui/universal/time_grid_layout.cpp | 172 | 92.4 % | 13 | 14/16 |
| src/app/incoming_call_presenter.cpp | 85 | 85.9 % | 12 | 10/12 |
| src/ui/board_widget.cpp | 156 | 92.3 % | 12 | 15/16 |
| src/ui/employees/employees_section.cpp | 119 | 89.9 % | 12 | 20/21 |
| src/ui/task_edit_form.cpp | 321 | 96.3 % | 12 | 33/35 |
| src/ui/universal/field_error_text.cpp | 21 | 42.9 % | 12 | 1/1 |
| src/ui/universal/time_grid_header.cpp | 95 | 87.4 % | 12 | 11/13 |
| src/ui/workspace_message_viewers.cpp | 140 | 91.4 % | 12 | 6/7 |
| src/app/desktop_notification.cpp | 77 | 85.7 % | 11 | 8/9 |
| src/core/calendar/calendar_busy.cpp | 95 | 88.4 % | 11 | 12/16 |
| src/signin/session_capture.cpp | 180 | 93.9 % | 11 | 24/24 |
| src/signin/session_store.cpp | 186 | 94.1 % | 11 | 33/33 |
| src/ui/colleague_workday_watch.cpp | 130 | 91.5 % | 11 | 23/24 |
| src/ui/link_preview_painter.cpp | 187 | 94.1 % | 11 | 13/13 |
| src/ui/message_menu_window.cpp | 98 | 88.8 % | 11 | 8/9 |
| src/core/worktime/demo_worktime.cpp | 28 | 64.3 % | 10 | 4/7 |
| src/ui/special_message_painter.cpp | 165 | 93.9 % | 10 | 23/23 |
| src/ui/task_card_controller_files.cpp | 124 | 91.9 % | 10 | 7/7 |
| src/ui/universal/file_field_editor.cpp | 89 | 88.8 % | 10 | 7/9 |
| src/app/incoming_call_sound.cpp | 65 | 86.2 % | 9 | 7/9 |
| src/cloud/tasks_service_attachments.cpp | 85 | 89.4 % | 9 | 5/5 |
| src/cloud/tasks_service_relations.cpp | 69 | 87.0 % | 9 | 4/4 |
| src/core/calendar/calendar_api.cpp | 29 | 69.0 % | 9 | 10/14 |
| src/core/demo_backend.cpp | 693 | 98.7 % | 9 | 95/96 |
| src/core/universal/field_value.cpp | 299 | 97.0 % | 9 | 111/113 |
| src/ui/emoji_panel.cpp | 108 | 91.7 % | 9 | 8/10 |
| src/ui/message_files_voice.cpp | 56 | 83.9 % | 9 | 3/3 |
| src/ui/portal_dnd_control.cpp | 87 | 89.7 % | 9 | 8/9 |
| src/ui/universal/record_list_view.cpp | 449 | 98.0 % | 9 | 45/48 |
| src/core/universal/filter_condition.cpp | 233 | 96.6 % | 8 | 20/20 |
| src/ui/calendar/calendar_section.cpp | 172 | 95.3 % | 8 | 31/34 |
| src/ui/calendar/recurrence_editor.cpp | 249 | 96.8 % | 8 | 18/18 |
| src/ui/chat_text_edit.cpp | 169 | 95.3 % | 8 | 18/19 |
| src/ui/directory_row_painter.cpp | 85 | 90.6 % | 8 | 1/2 |
| src/ui/task_description/decoder.cpp | 77 | 89.6 % | 8 | 7/7 |
| src/ui/universal/month_grid_layout.cpp | 126 | 93.7 % | 8 | 7/7 |
| src/cloud/chats_service_polls.cpp | 60 | 88.3 % | 7 | 5/6 |
| src/cloud/chats_service_pull.cpp | 177 | 96.0 % | 7 | 12/12 |
| src/cloud/cloud_backend_facade.cpp | 267 | 97.4 % | 7 | 80/81 |
| src/cloud/cloud_people.cpp | 180 | 96.1 % | 7 | 15/15 |
| src/cloud/task_card_fields.cpp | 116 | 94.0 % | 7 | 9/9 |
| src/core/operations.cpp | 28 | 75.0 % | 7 | 6/6 |
| src/ui/employees/employee_filter_bar.cpp | 62 | 88.7 % | 7 | 5/6 |
| src/ui/main_window_sections.cpp | 144 | 95.1 % | 7 | 48/52 |
| src/ui/message_files_polls.cpp | 42 | 83.3 % | 7 | 5/6 |
| src/ui/universal/filter_condition_editor.cpp | 164 | 95.7 % | 7 | 12/12 |
| src/cloud/cloud_rows.cpp | 220 | 97.3 % | 6 | 26/26 |
| src/cloud/tasks_service_create.cpp | 63 | 90.5 % | 6 | 5/5 |
| src/cloud/watch_handle.cpp | 21 | 71.4 % | 6 | 5/6 |
| src/core/universal/memory_record_source.cpp | 139 | 95.7 % | 6 | 24/24 |
| src/ui/board_column_grip.cpp | 66 | 90.9 % | 6 | 10/10 |
| src/ui/chat_panel_history.cpp | 291 | 97.9 % | 6 | 18/18 |
| src/ui/composer_send_controller.cpp | 64 | 90.6 % | 6 | 6/6 |
| src/ui/dialog_chrome.cpp | 189 | 96.8 % | 6 | 18/18 |
| src/ui/file_row_layout.cpp | 122 | 95.1 % | 6 | 26/26 |
| src/ui/stage_manager_dialog.cpp | 153 | 96.1 % | 6 | 19/21 |
| src/ui/task_fields.cpp | 86 | 93.0 % | 6 | 6/6 |
| src/ui/task_selection_field.cpp | 197 | 97.0 % | 6 | 14/15 |
| src/ui/universal/field_editor_factory.cpp | 64 | 90.6 % | 6 | 8/8 |
| src/ui/universal/item_list_entry_accessible.h | 8 | 25.0 % | 6 | 2/8 |
| src/ui/universal/time_grid_item_text.cpp | 35 | 82.9 % | 6 | 3/3 |
| src/cloud/cloud_chat_metadata.cpp | 80 | 93.8 % | 5 | 14/15 |
| src/cloud/employees/cloud_employee_source.cpp | 202 | 97.5 % | 5 | 39/39 |
| src/core/models.h | 27 | 81.5 % | 5 | 20/25 |
| src/core/universal/field_composite.cpp | 21 | 76.2 % | 5 | 6/8 |
| src/ui/calendar/calendar_grid_items.cpp | 46 | 89.1 % | 5 | 2/2 |
| src/ui/calendar/calendar_period.cpp | 80 | 93.8 % | 5 | 16/16 |
| src/ui/chat_image_previews.cpp | 60 | 91.7 % | 5 | 6/6 |
| src/ui/notifications_panel_rows.cpp | 172 | 97.1 % | 5 | 13/13 |
| src/ui/task_card_actions.cpp | 118 | 95.8 % | 5 | 9/11 |
| src/ui/task_card_controller_history.cpp | 119 | 95.8 % | 5 | 28/29 |
| src/ui/task_gantt_view.cpp | 89 | 94.4 % | 5 | 6/7 |
| src/ui/universal/filter_condition_text.cpp | 43 | 88.4 % | 5 | 3/3 |
| src/ui/workspace_presentation.cpp | 317 | 98.4 % | 5 | 19/19 |
| src/cloud/employees/employee_decoder.cpp | 139 | 97.1 % | 4 | 12/12 |
| src/cloud/tasks_service_history.cpp | 53 | 92.5 % | 4 | 3/3 |
| src/cloud/tasks_service_observers.cpp | 46 | 91.3 % | 4 | 3/3 |
| src/ui/photo_viewer_input.cpp | 56 | 92.9 % | 4 | 5/6 |
| src/ui/section_host.h | 5 | 20.0 % | 4 | 1/4 |
| src/ui/universal/card_extension.h | 5 | 20.0 % | 4 | 1/4 |
| src/ui/universal/field_cell_painter.cpp | 82 | 95.1 % | 4 | 5/5 |
| src/ui/universal/field_cell_renderer.cpp | 197 | 98.0 % | 4 | 31/31 |
| src/ui/universal/money_field_editor.cpp | 52 | 92.3 % | 4 | 9/9 |
| src/ui/universal/people_field_editor.cpp | 46 | 91.3 % | 4 | 7/7 |
| src/cloud/cloud_link_previews.cpp | 103 | 97.1 % | 3 | 9/9 |
| src/cloud/pull_watches.cpp | 62 | 95.2 % | 3 | 12/12 |
| src/core/calendar/calendar_models.cpp | 124 | 97.6 % | 3 | 22/23 |
| src/core/employees/employee_filter.cpp | 23 | 87.0 % | 3 | 2/2 |
| src/core/origin_guard.cpp | 42 | 92.9 % | 3 | 6/6 |
| src/core/universal/field_booking.h | 3 | 0.0 % | 3 | 0/1 |
| src/core/universal/field_file.h | 5 | 40.0 % | 3 | 2/3 |
| src/core/universal/field_money.cpp | 64 | 95.3 % | 3 | 8/8 |
| src/core/universal/record_patch.cpp | 84 | 96.4 % | 3 | 8/8 |
| src/ui/chat_photo_dialog.cpp | 158 | 98.1 % | 3 | 17/18 |
| src/ui/emoji_tile.cpp | 21 | 85.7 % | 3 | 2/2 |
| src/ui/main_window.h | 5 | 40.0 % | 3 | 2/5 |
| src/ui/main_window_avatars.cpp | 120 | 97.5 % | 3 | 11/11 |
| src/ui/main_window_files.cpp | 60 | 95.0 % | 3 | 7/7 |
| src/ui/mention_suggestion_delegate.cpp | 32 | 90.6 % | 3 | 2/2 |
| src/ui/preview_animation.cpp | 45 | 93.3 % | 3 | 8/8 |
| src/ui/reaction_palette.cpp | 69 | 95.7 % | 3 | 7/8 |
| src/ui/row_painter.cpp | 160 | 98.1 % | 3 | 31/31 |
| src/ui/task_picker_choice_delegate.cpp | 41 | 92.7 % | 3 | 2/2 |
| src/ui/task_requisite_row.cpp | 102 | 97.1 % | 3 | 10/11 |
| src/ui/universal/composite_field_editor.cpp | 58 | 94.8 % | 3 | 8/8 |
| src/ui/widget_role.cpp | 29 | 89.7 % | 3 | 5/5 |
| src/app/autostart.cpp | 53 | 96.2 % | 2 | 5/5 |
| src/app/unread_attention.cpp | 85 | 97.6 % | 2 | 12/12 |
| src/cloud/cloud_backend.h | 45 | 95.6 % | 2 | 38/40 |
| src/cloud/reaction_code.h | 8 | 75.0 % | 2 | 1/1 |
| src/core/calendar/calendar_models.h | 7 | 71.4 % | 2 | 5/6 |
| src/core/demo_backend_media.cpp | 75 | 97.3 % | 2 | 9/9 |
| src/core/keyboard_buttons.cpp | 63 | 96.8 % | 2 | 5/5 |
| src/core/notification_targets.h | 44 | 95.5 % | 2 | 5/5 |
| src/core/operation_catalog.cpp | 58 | 96.6 % | 2 | 9/9 |
| src/core/portal_culture.cpp | 100 | 98.0 % | 2 | 9/9 |
| src/core/universal/field_filter.cpp | 58 | 96.6 % | 2 | 7/7 |
| src/ui/calendar/busy_planner.cpp | 127 | 98.4 % | 2 | 16/16 |
| src/ui/card_row_painter.cpp | 18 | 88.9 % | 2 | 2/2 |
| src/ui/chat_panel.cpp | 175 | 98.9 % | 2 | 17/17 |
| src/ui/entity_picker.cpp | 142 | 98.6 % | 2 | 31/31 |
| src/ui/message_row_layout.cpp | 163 | 98.8 % | 2 | 24/24 |
| src/ui/notifications_panel.cpp | 135 | 98.5 % | 2 | 18/19 |
| src/ui/notifications_section.cpp | 58 | 96.6 % | 2 | 16/16 |
| src/ui/pinned_message_bar.cpp | 80 | 97.5 % | 2 | 11/11 |
| src/ui/section_rail_painter.cpp | 62 | 96.8 % | 2 | 6/6 |
| src/ui/task_description/safe_document.cpp | 2 | 0.0 % | 2 | 0/1 |
| src/ui/universal/card_value_view.cpp | 163 | 98.8 % | 2 | 18/18 |
| src/ui/universal/choice_field_editor.cpp | 69 | 97.1 % | 2 | 8/8 |
| src/ui/universal/multiple_field_editor.cpp | 149 | 98.7 % | 2 | 13/13 |
| src/ui/universal/number_field_editor.cpp | 57 | 96.5 % | 2 | 9/9 |
| src/ui/workspace_row_style.cpp | 19 | 89.5 % | 2 | 4/4 |
| src/ui/workspace_theme.cpp | 36 | 94.4 % | 2 | 2/2 |
| src/cloud/cloud_portal_culture.cpp | 52 | 98.1 % | 1 | 10/10 |
| src/cloud/employees/employee_request.cpp | 53 | 98.1 % | 1 | 6/6 |
| src/core/calendar/calendar_api.h | 2 | 50.0 % | 1 | 1/2 |
| src/core/stage_color.h | 11 | 90.9 % | 1 | 1/1 |
| src/core/universal/card_layout.cpp | 49 | 98.0 % | 1 | 4/4 |
| src/core/universal/demo_records.cpp | 149 | 99.3 % | 1 | 8/8 |
| src/core/universal/filter_period.cpp | 24 | 95.8 % | 1 | 4/4 |
| src/core/universal/saved_filter_store.cpp | 87 | 98.9 % | 1 | 9/9 |
| src/core/worktime/worktime_api.cpp | 3 | 66.7 % | 1 | 2/3 |
| src/signin/session_capture_test.cpp | 69 | 98.6 % | 1 | 7/7 |
| src/ui/attachment_icons.h | 46 | 97.8 % | 1 | 2/2 |
| src/ui/board_card_painter.cpp | 144 | 99.3 % | 1 | 8/8 |
| src/ui/board_drag_list.h | 1 | 0.0 % | 1 | 0/1 |
| src/ui/calendar/calendar_culture.cpp | 11 | 90.9 % | 1 | 2/2 |
| src/ui/chat_section.cpp | 51 | 98.0 % | 1 | 13/14 |
| src/ui/chat_view_bar.cpp | 128 | 99.2 % | 1 | 13/13 |
| src/ui/file_preview_painter.cpp | 112 | 99.1 % | 1 | 5/5 |
| src/ui/glyph_button.cpp | 59 | 98.3 % | 1 | 10/10 |
| src/ui/history_surface.cpp | 41 | 97.6 % | 1 | 8/8 |
| src/ui/loading_indicator.cpp | 93 | 98.9 % | 1 | 11/11 |
| src/ui/main_window_ui.cpp | 98 | 99.0 % | 1 | 2/2 |
| src/ui/message_row_painter.cpp | 100 | 99.0 % | 1 | 2/2 |
| src/ui/new_chat_dialog.cpp | 42 | 97.6 % | 1 | 7/7 |
| src/ui/notifications_panel_read.cpp | 41 | 97.6 % | 1 | 4/4 |
| src/ui/row_paint_primitives.cpp | 70 | 98.6 % | 1 | 8/8 |
| src/ui/section_registry.cpp | 21 | 95.2 % | 1 | 4/4 |
| src/ui/task_relations_panel.cpp | 225 | 99.6 % | 1 | 21/21 |
| src/ui/universal/card_extension_registry.cpp | 20 | 95.0 % | 1 | 4/4 |
| src/ui/universal/field_cell_culture.h | 6 | 83.3 % | 1 | 1/1 |
| src/ui/universal/field_editor.cpp | 34 | 97.1 % | 1 | 7/7 |
| src/ui/universal/filter_condition_dialog.h | 3 | 66.7 % | 1 | 2/3 |
| src/ui/universal/item_list_accessible.h | 2 | 50.0 % | 1 | 1/2 |
| src/ui/universal/read_only_field_editor.h | 5 | 80.0 % | 1 | 4/5 |
| src/ui/workspace_message_search.h | 13 | 92.3 % | 1 | 5/5 |
| src/ui/worktime_section.cpp | 84 | 98.8 % | 1 | 16/16 |
| src/app/client_update.h | 0 | 100.0 % | 0 | 0/0 |
| src/app/desktop_notification.h | 4 | 100.0 % | 0 | 2/2 |
| src/app/incoming_call_presenter.h | 0 | 100.0 % | 0 | 0/0 |
| src/app/incoming_call_sound.h | 1 | 100.0 % | 0 | 1/1 |
| src/app/sections.cpp | 8 | 100.0 % | 0 | 1/1 |
| src/app/silent_session_restore.h | 16 | 100.0 % | 0 | 4/4 |
| src/app/unread_attention.h | 1 | 100.0 % | 0 | 1/1 |
| src/chromesignin/chrome_signin_internal.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/calendar/cloud_calendar.h | 3 | 100.0 % | 0 | 3/3 |
| src/cloud/chat_timeline.h | 17 | 100.0 % | 0 | 17/17 |
| src/cloud/chats_module.cpp | 12 | 100.0 % | 0 | 4/4 |
| src/cloud/chats_module.h | 3 | 100.0 % | 0 | 3/3 |
| src/cloud/chats_service.h | 4 | 100.0 % | 0 | 4/4 |
| src/cloud/cloud_avatars.h | 2 | 100.0 % | 0 | 1/1 |
| src/cloud/cloud_badge_data.h | 4 | 100.0 % | 0 | 1/1 |
| src/cloud/cloud_chat_fields.cpp | 5 | 100.0 % | 0 | 2/2 |
| src/cloud/cloud_module.h | 9 | 100.0 % | 0 | 7/7 |
| src/cloud/cloud_module_host.h | 1 | 100.0 % | 0 | 1/1 |
| src/cloud/cloud_portal_culture.h | 1 | 100.0 % | 0 | 1/1 |
| src/cloud/cloud_service_context.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/employees/cloud_employees.cpp | 10 | 100.0 % | 0 | 5/5 |
| src/cloud/employees/cloud_employees.h | 2 | 100.0 % | 0 | 2/2 |
| src/cloud/employees/employee_decoder.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/employees/employee_request.h | 1 | 100.0 % | 0 | 1/1 |
| src/cloud/notifications_module.cpp | 13 | 100.0 % | 0 | 4/4 |
| src/cloud/notifications_module.h | 3 | 100.0 % | 0 | 3/3 |
| src/cloud/notifications_service.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/operation_dispatcher.cpp | 11 | 100.0 % | 0 | 3/3 |
| src/cloud/operation_dispatcher.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/portal_http.h | 23 | 100.0 % | 0 | 127/128 |
| src/cloud/projects_module.cpp | 9 | 100.0 % | 0 | 3/3 |
| src/cloud/projects_module.h | 3 | 100.0 % | 0 | 3/3 |
| src/cloud/projects_service.h | 7 | 100.0 % | 0 | 7/7 |
| src/cloud/pull_channel.h | 1 | 100.0 % | 0 | 1/1 |
| src/cloud/pull_event.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/pull_router.cpp | 28 | 100.0 % | 0 | 4/4 |
| src/cloud/pull_router.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/pull_watches.h | 1 | 100.0 % | 0 | 1/1 |
| src/cloud/request_generation.cpp | 10 | 100.0 % | 0 | 3/3 |
| src/cloud/request_generation.h | 0 | 100.0 % | 0 | 0/0 |
| src/cloud/tasks_module.cpp | 6 | 100.0 % | 0 | 2/2 |
| src/cloud/tasks_module.h | 3 | 100.0 % | 0 | 3/3 |
| src/cloud/tasks_service.h | 2 | 100.0 % | 0 | 2/2 |
| src/cloud/worktime/cloud_worktime.h | 2 | 100.0 % | 0 | 2/2 |
| src/core/backend.h | 134 | 100.0 % | 0 | 74/74 |
| src/core/calendar/calendar_busy.h | 2 | 100.0 % | 0 | 2/2 |
| src/core/calendar/calendar_refusal.cpp | 23 | 100.0 % | 0 | 2/2 |
| src/core/calendar/demo_calendar.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/demo_backend.h | 4 | 100.0 % | 0 | 4/4 |
| src/core/domain_api.cpp | 2 | 100.0 % | 0 | 2/2 |
| src/core/domain_registry.cpp | 10 | 100.0 % | 0 | 3/3 |
| src/core/domain_registry.h | 1 | 100.0 % | 0 | 6/6 |
| src/core/download_target.h | 4 | 100.0 % | 0 | 1/1 |
| src/core/employees/demo_employees.cpp | 49 | 100.0 % | 0 | 6/6 |
| src/core/employees/demo_employees.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/employees/employee_filter.h | 3 | 100.0 % | 0 | 2/2 |
| src/core/employees/employee_schema.cpp | 37 | 100.0 % | 0 | 3/3 |
| src/core/employees/employee_schema.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/employees/employees_api.cpp | 2 | 100.0 % | 0 | 2/2 |
| src/core/employees/employees_api.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/function_link_resolver.h | 3 | 100.0 % | 0 | 2/2 |
| src/core/json_text.h | 4 | 100.0 % | 0 | 1/1 |
| src/core/keyboard_buttons.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/link_resolver.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/link_resolvers.cpp | 9 | 100.0 % | 0 | 2/2 |
| src/core/link_resolvers.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/message_markup.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/nav_target.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/operation_catalog.h | 2 | 100.0 % | 0 | 2/2 |
| src/core/operations.h | 9 | 100.0 % | 0 | 3/3 |
| src/core/origin_guard.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/portal_culture.h | 3 | 100.0 % | 0 | 3/3 |
| src/core/session.h | 2 | 100.0 % | 0 | 1/1 |
| src/core/universal/card_layout.h | 4 | 100.0 % | 0 | 4/4 |
| src/core/universal/card_section.h | 2 | 100.0 % | 0 | 1/1 |
| src/core/universal/entity_key.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/entity_schema.h | 11 | 100.0 % | 0 | 3/3 |
| src/core/universal/entity_search.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/entity_search_hit.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/field_composite.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_descriptor.h | 17 | 100.0 % | 0 | 7/7 |
| src/core/universal/field_error.h | 2 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_filter.h | 2 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_format.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/field_link.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_money.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_multifield_item.h | 2 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_option.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/field_reference.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/field_requirement_rule.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/field_value.h | 13 | 100.0 % | 0 | 12/12 |
| src/core/universal/filter_condition.h | 6 | 100.0 % | 0 | 3/3 |
| src/core/universal/filter_period.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/memory_record_source.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/record.cpp | 5 | 100.0 % | 0 | 1/1 |
| src/core/universal/record.h | 5 | 100.0 % | 0 | 5/5 |
| src/core/universal/record_patch.h | 12 | 100.0 % | 0 | 12/12 |
| src/core/universal/record_query.h | 4 | 100.0 % | 0 | 2/2 |
| src/core/universal/record_rights.h | 3 | 100.0 % | 0 | 2/2 |
| src/core/universal/record_source.cpp | 14 | 100.0 % | 0 | 6/6 |
| src/core/universal/record_source_error.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/saved_filter.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/universal/saved_filter_store.h | 1 | 100.0 % | 0 | 1/1 |
| src/core/universal/static_schema.cpp | 4 | 100.0 % | 0 | 2/2 |
| src/core/universal/static_schema.h | 3 | 100.0 % | 0 | 3/3 |
| src/core/universal/unavailable_entity_search.cpp | 5 | 100.0 % | 0 | 2/2 |
| src/core/universal/unavailable_entity_search.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/worktime.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/worktime/colleague_workday.cpp | 38 | 100.0 % | 0 | 5/5 |
| src/core/worktime/demo_worktime.h | 0 | 100.0 % | 0 | 0/0 |
| src/core/worktime/worktime_api.h | 1 | 100.0 % | 0 | 1/1 |
| src/signin/session_capture.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/avatar_badge.cpp | 37 | 100.0 % | 0 | 6/6 |
| src/ui/avatar_badge.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/avatar_painter.cpp | 158 | 100.0 % | 0 | 5/5 |
| src/ui/board_card_painter.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/board_column.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/board_column_grip.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/board_widget.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/calendar/busy_planner.h | 4 | 100.0 % | 0 | 4/4 |
| src/ui/calendar/calendar_culture.h | 3 | 100.0 % | 0 | 1/1 |
| src/ui/calendar/calendar_panel.h | 10 | 100.0 % | 0 | 10/10 |
| src/ui/calendar/calendar_period.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/calendar/calendar_section.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/calendar/calendar_sidebar.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/calendar/event_card.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/calendar/event_form.h | 8 | 100.0 % | 0 | 8/8 |
| src/ui/calendar/event_text.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/calendar/mini_calendar.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/calendar/recurrence_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/calendar/recurrence_scope_choice.cpp | 62 | 100.0 % | 0 | 9/9 |
| src/ui/calendar/recurrence_scope_choice.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/chat_composer.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/chat_image_previews.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/chat_panel.h | 5 | 100.0 % | 0 | 5/5 |
| src/ui/chat_panel_composer.cpp | 72 | 100.0 % | 0 | 18/20 |
| src/ui/chat_photo_canvas.h | 5 | 100.0 % | 0 | 5/5 |
| src/ui/chat_photo_dialog.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/chat_reply.h | 5 | 100.0 % | 0 | 3/3 |
| src/ui/chat_section.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/chat_text_edit.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/chat_video_previews.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/chat_view_bar.h | 8 | 100.0 % | 0 | 8/8 |
| src/ui/colleague_workday_badge.cpp | 9 | 100.0 % | 0 | 1/1 |
| src/ui/colleague_workday_watch.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/composer_send_controller.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/connection_dialog.cpp | 202 | 100.0 % | 0 | 16/16 |
| src/ui/connection_dialog.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/conversation_canvas.cpp | 18 | 100.0 % | 0 | 2/2 |
| src/ui/conversation_canvas.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/emoji_panel.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/emoji_tile.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/employees/employee_filter_bar.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/employees/employees_section.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/entity_picker.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/gantt_rows.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/glyph_button.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/glyphs.h | 241 | 100.0 % | 0 | 1/1 |
| src/ui/history_list.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/history_surface.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/incoming_call_banner.cpp | 87 | 100.0 % | 0 | 8/8 |
| src/ui/incoming_call_banner.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/legacy_section_host.h | 2 | 100.0 % | 0 | 1/1 |
| src/ui/loading_clock.cpp | 24 | 100.0 % | 0 | 5/5 |
| src/ui/loading_clock.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/loading_indicator.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/mention_suggestion_delegate.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/message_emoji.h | 32 | 100.0 % | 0 | 5/5 |
| src/ui/message_files.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/message_markup.h | 2 | 100.0 % | 0 | 1/1 |
| src/ui/name_dialog.cpp | 47 | 100.0 % | 0 | 7/7 |
| src/ui/name_dialog.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/navigator.cpp | 16 | 100.0 % | 0 | 4/4 |
| src/ui/navigator.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/new_chat_dialog.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/notice_row_painter.cpp | 142 | 100.0 % | 0 | 11/11 |
| src/ui/notifications_panel.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/notifications_panel_settings.cpp | 106 | 100.0 % | 0 | 11/13 |
| src/ui/notifications_section.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/nullable_date_time_input.cpp | 25 | 100.0 % | 0 | 4/4 |
| src/ui/nullable_date_time_input.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/people_suggestions.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/photo_viewer_input.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/pinned_message_bar.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/projects_panel.h | 7 | 100.0 % | 0 | 7/7 |
| src/ui/projects_section.cpp | 40 | 100.0 % | 0 | 12/12 |
| src/ui/projects_section.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/prompt_dialogs.cpp | 55 | 100.0 % | 0 | 7/7 |
| src/ui/prompt_dialogs.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/public_link_preview.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/public_link_preview_p.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/reaction_catalog.h | 4 | 100.0 % | 0 | 2/2 |
| src/ui/reaction_palette.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/reaction_people_card.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/requisite_avatar.cpp | 15 | 100.0 % | 0 | 2/2 |
| src/ui/row_painter.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/saved_file_offer.h | 23 | 100.0 % | 0 | 2/2 |
| src/ui/section.h | 10 | 100.0 % | 0 | 9/9 |
| src/ui/section_descriptor.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/section_rail_painter.h | 2 | 100.0 % | 0 | 1/1 |
| src/ui/section_registry.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/stage_manager_dialog.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/task_card_actions.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_card_controller.h | 7 | 100.0 % | 0 | 6/6 |
| src/ui/task_card_dialog.h | 9 | 100.0 % | 0 | 9/9 |
| src/ui/task_card_requisites.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/task_content_list.cpp | 34 | 100.0 % | 0 | 7/8 |
| src/ui/task_content_list.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_dates.cpp | 6 | 100.0 % | 0 | 1/1 |
| src/ui/task_description/bb_code.cpp | 14 | 100.0 % | 0 | 4/4 |
| src/ui/task_description/bb_code.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_description/decoder.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_description/input.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_description/mark.cpp | 32 | 100.0 % | 0 | 1/1 |
| src/ui/task_description/mark.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_description/safe_document.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_description_editor.cpp | 216 | 100.0 % | 0 | 30/30 |
| src/ui/task_description_editor.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_detail_editor.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/task_dialog_controls.cpp | 23 | 100.0 % | 0 | 5/5 |
| src/ui/task_edit_form.h | 4 | 100.0 % | 0 | 4/4 |
| src/ui/task_fields.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/task_gantt_view.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_picker_choice_delegate.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_picker_choices.cpp | 12 | 100.0 % | 0 | 1/1 |
| src/ui/task_picker_summary.cpp | 44 | 100.0 % | 0 | 6/6 |
| src/ui/task_picker_summary.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_picker_value_label.cpp | 34 | 100.0 % | 0 | 6/6 |
| src/ui/task_picker_value_label.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_relations_panel.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/task_requisite_row.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/task_selection_field.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/theme.cpp | 40 | 100.0 % | 0 | 6/6 |
| src/ui/theme.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/typography.h | 7 | 100.0 % | 0 | 2/2 |
| src/ui/universal/accessible_items.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/agenda_list.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/agenda_row_painter.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/boolean_field_editor.cpp | 18 | 100.0 % | 0 | 4/4 |
| src/ui/universal/boolean_field_editor.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/card_extension_registry.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/choice_field_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/composite_field_editor.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/date_field_editor.cpp | 47 | 100.0 % | 0 | 6/6 |
| src/ui/universal/date_field_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/field_cell.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/field_cell_painter.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/field_editor.h | 7 | 100.0 % | 0 | 7/7 |
| src/ui/universal/field_editor_context.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/field_editor_factory.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/file_field_editor.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/filter_chip.cpp | 30 | 100.0 % | 0 | 3/3 |
| src/ui/universal/filter_chip.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/filter_condition_dialog.cpp | 40 | 100.0 % | 0 | 3/4 |
| src/ui/universal/filter_condition_editor.h | 4 | 100.0 % | 0 | 4/4 |
| src/ui/universal/link_field_editor.h | 4 | 100.0 % | 0 | 4/4 |
| src/ui/universal/money_field_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/month_grid.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/universal/month_grid_layout.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/multifield_field_editor.h | 3 | 100.0 % | 0 | 3/3 |
| src/ui/universal/multiple_field_editor.h | 4 | 100.0 % | 0 | 4/4 |
| src/ui/universal/number_field_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/people_field_editor.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/read_only_field_editor.cpp | 21 | 100.0 % | 0 | 2/2 |
| src/ui/universal/record_card.h | 30 | 100.0 % | 0 | 30/30 |
| src/ui/universal/record_filter_bar.h | 7 | 100.0 % | 0 | 7/7 |
| src/ui/universal/record_list_model.h | 12 | 100.0 % | 0 | 12/12 |
| src/ui/universal/record_list_view.h | 8 | 100.0 % | 0 | 8/8 |
| src/ui/universal/rich_text_field_editor.cpp | 17 | 100.0 % | 0 | 5/5 |
| src/ui/universal/rich_text_field_editor.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/text_line_field_editor.cpp | 15 | 100.0 % | 0 | 4/4 |
| src/ui/universal/text_line_field_editor.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/time_grid.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/universal/time_grid_block_painter.cpp | 75 | 100.0 % | 0 | 2/2 |
| src/ui/universal/time_grid_canvas.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/universal/time_grid_header.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/time_grid_item.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/time_grid_layout.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/universal/time_grid_state.h | 3 | 100.0 % | 0 | 2/2 |
| src/ui/workspace_directory.cpp | 62 | 100.0 % | 0 | 9/9 |
| src/ui/workspace_directory.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/workspace_message_previews.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/workspace_message_viewers.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/workspace_presentation.h | 0 | 100.0 % | 0 | 0/0 |
| src/ui/workspace_row_style.h | 1 | 100.0 % | 0 | 1/1 |
| src/ui/workspace_rows.cpp | 60 | 100.0 % | 0 | 6/6 |
| src/ui/worktime_panel.h | 2 | 100.0 % | 0 | 2/2 |
| src/ui/worktime_section.h | 3 | 100.0 % | 0 | 3/3 |

</details>

### Never-run functions in chats, history, notifications and pull

- `src/app/desktop_notification.cpp`: `bx::desktop::showNotification`:165
- `src/cloud/chat_timeline.cpp`: `bx::ChatTimeline::hasReplyPreview`:148
- `src/cloud/chats_service.cpp`: `bx::ChatsService::acceptsRecentRead`:675, `bx::ChatsService::applyRecentPull`:579, `bx::ChatsService::hydrateRecentUserStatuses`:395, `bx::ChatsService::loadRecentChats`:347
- `src/cloud/chats_service_history.cpp`: `auto bx::ChatsService::loadMessages`:22
- `src/cloud/chats_service_polls.cpp`: `bx::ChatsService::fetchPoll`:77
- `src/cloud/cloud_chat_badges.cpp`: `bx::CloudBackend::applyReadHistory`:494, `bx::CloudBackend::applyReadHistory`:495
- `src/cloud/cloud_chat_metadata.cpp`: `bx::mutedListContains`:78
- `src/cloud/cloud_message_downloads.cpp`: `bx::CloudBackend::cancelMessageVideo`:139, `bx::CloudBackend::streamMessageFile`:239
- `src/cloud/cloud_message_uploads.cpp`: `bx::`:47
- `src/cloud/notification_popups.cpp`: `bx::NotificationsService::handleIncomingNoticePull`:78, `bx::NotificationsService::noticeHistoryRead`:589, `bx::NotificationsService::resetReconnectSettings`:570
- `src/cloud/notifications_service.cpp`: `bx::NotificationsService::historyRequestKey`:93
- `src/cloud/pull_channel.cpp`: `bx::PullChannel::PullChannel`:56, `bx::PullChannel::PullChannel`:57, `bx::PullChannel::PullChannel`:63, `bx::PullChannel::PullChannel`:67, `bx::PullChannel::PullChannel`:80
- `src/core/notification_targets.cpp`: `auto bx::decodeNotificationContent`:541
- `src/ui/chat_composer.cpp`: `bx::ui::ChatComposer::ChatComposer`:43, `bx::ui::ChatComposer::clearTypingIndicator`:376, `bx::ui::ChatComposer::forgetDraftImages`:207, `bx::ui::ChatComposer::stageImage`:649
- `src/ui/chat_panel_actions.cpp`: `bx::ChatPanel::actOnMessageReaction`:144, `bx::ChatPanel::addMessageActions`:342, `bx::ChatPanel::addMessageActions`:345, `bx::ChatPanel::addMessageActions`:347, `bx::ChatPanel::addMessageActions`:195, `bx::ChatPanel::addMessageActions`:222, `bx::ChatPanel::addMessageActions`:265, `bx::ChatPanel::addMessageActions`:340, `bx::ChatPanel::addMessageActions`:231, `bx::ChatPanel::showChatAssets`:445, `bx::ChatPanel::showChatAssets`:455, `bx::ChatPanel::showChatAssets`:501, `bx::ChatPanel::showChatAssets`:517
- `src/ui/chat_panel_composer.cpp`: `bx::ChatPanel::createComposer`:18, `bx::ChatPanel::createComposer`:41
- `src/ui/chat_panel_directory.cpp`: `bx::ChatPanel::showChatPinMenu`:517, `bx::ChatPanel::showChatPinMenu`:523, `bx::ChatPanel::showChatPinMenu`:530
- `src/ui/chat_panel_search.cpp`: `bx::ChatPanel::chatSearchFailed`:173
- `src/ui/chat_photo_canvas.cpp`: `bx::ui::ChatPhotoCanvas::mouseMoveEvent`:87, `bx::ui::ChatPhotoCanvas::zoomOut`:36
- `src/ui/chat_photo_dialog.cpp`: `bx::ui::ChatPhotoDialog::ChatPhotoDialog`:103
- `src/ui/chat_section.cpp`: `bx::ui::ChatSection::ChatSection`:21
- `src/ui/chat_text_edit.cpp`: `bx::ui::ChatTextEdit::canInsertFromMimeData`:43
- `src/ui/chat_video_previews.cpp`: `bx::ui::ChatVideoPreviews::ChatVideoPreviews`:75, `bx::ui::ChatVideoPreviews::startPoster`:191, `bx::ui::ChatVideoPreviews::startPoster`:183
- `src/ui/history_list_interaction.cpp`: `bx::ui::HistoryList::keyboardSearch`:17, `bx::ui::HistoryList::showMessageMenu`:153, `bx::ui::HistoryList::showMessageMenu`:175
- `src/ui/message_files.cpp`: `auto bx::ui::MessageFiles::bindMessageFiles`:258, `bx::ui::MessageFiles::bindMessageFiles`:253, `bx::ui::MessageFiles::bindMessageFiles`:268, `bx::ui::MessageFiles::bindMessageFiles`:257, `bx::ui::MessageFiles::bindMessageFiles`:245
- `src/ui/message_files_polls.cpp`: `bx::ui::MessageFiles::bindPolls`:13
- `src/ui/message_menu_window.cpp`: `bx::ui::`:27
- `src/ui/notifications_panel.cpp`: `bx::NotificationsPanel::NotificationsPanel`:105
- `src/ui/notifications_panel_actions.cpp`: `auto bx::NotificationsPanel::showNoticeMenu`:154, `bx::NotificationsPanel::showNoticeMenu`:161, `bx::NotificationsPanel::showNoticeMenu`:169
- `src/ui/notifications_panel_settings.cpp`: `bx::NotificationsPanel::showSettings`:56, `bx::NotificationsPanel::showSettings`:57
- `src/ui/task_card_controller_history.cpp`: `bx::TaskCardController::bindHistory`:33
- `src/ui/workspace_message_viewers.cpp`: `bx::workspace::openMessageViewers`:74

<!-- coverage:end -->

## Недостижимое в тестах

| Где | Что | Почему |
|---|---|---|
| `src/signin/session_store.cpp` — успешные `lookup`/`store`/`clear`+`search` libsecret, библиотека не найдена | ответ настоящего Secret Service | нужен настоящий keyring; в тестах шина — несуществующий или молчащий сокет (живой keyring владельца трогать нельзя). Ручная проверка: `B24_TEST_PRIVATE_KEYRING` в одноразовой сессии (`tst_session_restore`). |
| `src/cloud/employees/cloud_employee_source.cpp` — повторная проверка `live()` после `enrich` | аварийная защита | `enrich` сам вызывает продолжение только для живого запроса, повторная проверка не может сработать |
| `src/cloud/calendar/cloud_calendar.cpp` — `entryFields`: конец события на весь день раньше начала | аварийная защита | `submitEntry` отказывает в таком событии раньше («Укажите корректные дату и время события») |
| `src/ui/public_link_preview.cpp` — `PublicLinkPreviewFetcher`: DNS, загрузка страницы и картинки | сеть наружу | загрузчик берёт только публичный адрес и отказывается от адресов этой машины, поэтому локальная заглушка недостижима по замыслу; разбор HTML, адресов и картинок покрыт в `tst_public_link_preview` |
| `src/app/client_update.cpp` — `ClientUpdateChecker::fetchLatest` | сеть наружу | запрос идёт на фиксированный адрес GitHub Releases; разбор ответа и сравнение версий покрыты в `tst_client_update` |
| `src/ui/board_drag_list.cpp`, `src/ui/board_column.cpp` — перенос карточки мышью: подсветка колонки, сброс, запрос переноса, «отставка» списка во время перетаскивания | нужен настоящий дисплей | на платформе offscreen `QDrag::exec` возвращается сразу (это покрыто в `tst_ui_board_drag`); сам перенос проверяет `tst_ui_projects kanbanNativeDragMovesOnlyBetweenRealColumns` под X11 с `xdotool`, которого на машине нет |
| `src/core/universal/filter_condition.cpp` — возвраты после полного `switch` и полного списка имён | аварийная защита | каждый `switch` перечисляет все значения перечисления, таблицы имён полны |

## Тестовая инфраструктура

- `tests/tls_portal.h` — локальный HTTPS-портал: `QSslServer` с тестовым сертификатом для 127.0.0.1/localhost
  перед `CloudFixture`; сертификат доверен только внутри тестового процесса (`trustTestCertificate`).
- `tests/fake_chrome.cpp` — фальшивый Chrome: протокол DevTools по `--remote-debugging-pipe`, режимы
  отказов через `FAKE_CHROME_MODE`; в тестах лежит в `PATH` как `google-chrome-stable`.
- `tests/tst_app_main.cpp` — оболочка `src/app/main.cpp` в процессе теста (`main` переименован в
  `bx_client_main`), одна запись ctest на сценарий; домашний каталог, настройки и данные — временные, шина
  D-Bus — несуществующий сокет.

## Порог CI

Предложение: храповик «не ниже прежнего» — цель `coverage` сравнивает итог строк с числом в
репозитории и падает, если оно ниже; число поднимается вместе с тестами. Само число ставит владелец.
