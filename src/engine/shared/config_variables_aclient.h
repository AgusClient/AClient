#ifndef MACRO_CONFIG_INT
#error "This file should only be included through config_includes.h"
#endif

// ==========================================
// AClient Configuration Variables
// Saved to: settings_aclient.cfg (AppData\Roaming\DDNet)
// ==========================================

// Chat / Local Echo / Silent Typing
MACRO_CONFIG_INT(AcShowChatClient, ac_show_chat_client, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show chat messages from the client such as echo")
MACRO_CONFIG_INT(AcSilentTyping, ac_silent_typing, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide your own typing chat bubble (Silent Typing)")
MACRO_CONFIG_INT(AcHideChatBubbles, ac_hide_chat_bubbles, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide your own typing chat bubble (alias for ac_silent_typing)")
MACRO_CONFIG_INT(AcHideOthersChatBubbles, ac_hide_others_chat_bubbles, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide typing chat bubbles of other players on your screen")
MACRO_CONFIG_INT(AcHideStartMessages, ac_hide_start_messages, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide start line and team start warning messages in chat")
MACRO_CONFIG_INT(AcChatClickTranslate, ac_chat_click_translate, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Click on player chat messages while chat is open to translate them (ignores client echoes)")

// RaceStats (Mini Statboard)
MACRO_CONFIG_INT(AcMiniStatboard, ac_mini_statboard, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show compact team stats in HUD")
MACRO_CONFIG_INT(AcMiniStatboardColumns, ac_mini_statboard_columns, 255, 0, 255, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Visible columns bitmask: 1=Freezes, 2=Saves, 4=Lasts, 8=Eff, 16=Deaths, 32=Net, 64=Time, 128=Hook")
MACRO_CONFIG_INT(AcMiniStatboardSort, ac_mini_statboard_sort, 0, 0, 8, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Sort mini statboard by stat (0=Default, 1=Saves, 2=Deaths, 3=Freezes, 4=Efficiency, 5=Net, 6=Time, 7=Hook, 8=Lasts)")
MACRO_CONFIG_INT(AcMiniStatboardAnim, ac_mini_statboard_anim, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable smooth F1-style ladder animation when ranks change in mini statboard")
MACRO_CONFIG_INT(AcMiniStatboardAnimSpeed, ac_mini_statboard_anim_speed, 10, 3, 30, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Animation speed for F1-style rank transitions (3=slow, 10=default, 30=fast)")
MACRO_CONFIG_INT(AcMiniStatboardRankUpColor, ac_mini_statboard_rank_up_color, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show green flash color when gaining rank in mini statboard")
MACRO_CONFIG_INT(AcMiniStatboardRankDownColor, ac_mini_statboard_rank_down_color, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show red flash color when losing rank in mini statboard")
MACRO_CONFIG_INT(AcMiniStatboardShowTees, ac_mini_statboard_show_tees, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show mini Tee skins in stats overlay (default: 1)")
MACRO_CONFIG_INT(AcStatboardBackgroundCalc, ac_statboard_background_calc, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Calculate RaceStats overlay metrics in background even when overlay is hidden")
MACRO_CONFIG_INT(AcStatboardKeepOnDeath, ac_statboard_keep_on_death, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keep overlay stats on /kill (do not reset on death)")
MACRO_CONFIG_INT(AcStatboardResetOnTeamKill, ac_statboard_reset_on_team_kill, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Reset live stats on /kill or team change")
MACRO_CONFIG_INT(AcStatboardAutoSave, ac_statboard_auto_save, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto-save race stats to history before resetting on /kill or /team")
MACRO_CONFIG_INT(AcRaceStatsMaxLogs, ac_racestats_max_logs, 50, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Max saved race stats logs in history (0 = unlimited)")
MACRO_CONFIG_INT(AcRaceStatsMinDuration, ac_racestats_min_duration, 10, 0, 3600, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Minimum run duration in seconds to save race stats log")
MACRO_CONFIG_INT(AcRaceStatsSaveOnFinish, ac_racestats_save_on_finish, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto-save race stats log when completing the map")
MACRO_CONFIG_INT(AcRaceStatsSaveOnlyOnFinish, ac_racestats_save_only_on_finish, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Save race stats log ONLY when completing the map")
MACRO_CONFIG_INT(AcMiniStatboardMaxPlayers, ac_mini_statboard_max_players, 5, 0, 64, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Max visible players in statboard")
MACRO_CONFIG_INT(AcMiniStatboardScale, ac_mini_statboard_scale, 70, 20, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mini statboard scale percent")
MACRO_CONFIG_INT(AcMiniStatboardOpacity, ac_mini_statboard_opacity, 60, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mini statboard background opacity")
MACRO_CONFIG_INT(AcMiniStatboardX, ac_mini_statboard_x, 95, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mini statboard HUD X position percent")
MACRO_CONFIG_INT(AcMiniStatboardY, ac_mini_statboard_y, 50, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mini statboard HUD Y position percent")
MACRO_CONFIG_INT(AcMiniStatboardCustomFilter, ac_mini_statboard_custom_filter, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show only yourself and selected players in the Mini Statboard overlay")
MACRO_CONFIG_STR(AcMiniStatboardFilterNames, ac_mini_statboard_filter_names, 512, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Semicolon-separated player names shown when custom Mini Statboard filter is enabled")

// Fast Practice
MACRO_CONFIG_INT(AcFastPracticeGhostAlpha, ac_fast_practice_ghost_alpha, 45, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Ghost transparency percentage in Fast Practice mode")
MACRO_CONFIG_INT(AcFastPracticeShowText, ac_fast_practice_show_text, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show top practice mode text (/tc /invincible) in Fast Practice")
MACRO_CONFIG_INT(AcFastPracticeSpecOriginal, ac_fast_practice_spec_original, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Put original tee in spectator mode (/spec) when activating Fast Practice")
MACRO_CONFIG_INT(AcFastPracticeCopyWorld, ac_fast_practice_copy_world, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Copy teammates into Fast Practice world so you can hook, hammer and move them")
MACRO_CONFIG_INT(AcFastPracticeFastInputOverride, ac_fast_practice_fast_input_override, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Override Fast Input prediction amount while in Fast Practice")
MACRO_CONFIG_INT(AcFastPracticeFastInputAmount, ac_fast_practice_fast_input_amount, 20, 0, 40, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fast input prediction offset in ms while in Fast Practice")

// Auto Team Lock
MACRO_CONFIG_INT(AcAutoTeamLock, ac_auto_team_lock, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Automatically lock team (/lock 1) after joining a team")
MACRO_CONFIG_INT(AcAutoTeamLockDelay, ac_auto_team_lock_delay, 1, 0, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Delay in seconds before sending /lock 1 after joining a team")

// Background Notifications
MACRO_CONFIG_INT(AcNotifyUnfreeze, ac_notify_unfreeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Notify when unfreezing while tabbed out")
MACRO_CONFIG_INT(AcChangeTileNotification, ac_change_tile_notification, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Notify when moved or tile changes while tabbed out")
MACRO_CONFIG_INT(AcNotifySound, ac_notify_sound, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Play sound on background notification")
MACRO_CONFIG_INT(AcNotifyFlash, ac_notify_flash, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Flash taskbar on background notification")
MACRO_CONFIG_INT(AcNotifyDesktop, ac_notify_desktop, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show desktop notification banner on background notification")

// Frametime & Packet Loss HUD
MACRO_CONFIG_INT(AcShowFrametime, ac_show_frametime, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show frametime in milliseconds in top-right HUD")
MACRO_CONFIG_INT(AcShowPacketLoss, ac_show_packet_loss, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show packet loss percentage in top-right HUD")

// FPS Booster / Optimizer
MACRO_CONFIG_INT(AcOptimizer, ac_optimizer, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable AClient FPS Booster / Optimizer mode")
MACRO_CONFIG_INT(AcOptimizerDisableParticles, ac_optimizer_disable_particles, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable rendering and updating particles when optimizer is active")
MACRO_CONFIG_INT(AcOptimizerDisableQuads, ac_optimizer_disable_quads, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable map quads (clouds, lights, animated decorations) when optimizer is active")
MACRO_CONFIG_INT(AcOptimizerDisableHighDetail, ac_optimizer_disable_high_detail, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable high detail map layers while optimizer is active")
MACRO_CONFIG_INT(AcOptimizerFpsFog, ac_optimizer_fps_fog, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Limit map and entities rendering to a focused camera radius")
MACRO_CONFIG_INT(AcOptimizerFpsFogMode, ac_optimizer_fps_fog_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "FPS Fog mode (0 = fixed tile radius, 1 = zoom percentage)")
MACRO_CONFIG_INT(AcOptimizerFpsFogRadiusTiles, ac_optimizer_fps_fog_radius_tiles, 35, 10, 120, CFGFLAG_CLIENT | CFGFLAG_SAVE, "FPS Fog view radius in tiles (1 tile = 32 units)")
MACRO_CONFIG_INT(AcOptimizerFpsFogZoomPercent, ac_optimizer_fps_fog_zoom_percent, 75, 20, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "FPS Fog visible screen percentage when mode is 1 (20-100%)")
MACRO_CONFIG_INT(AcOptimizerFpsFogCullMapTiles, ac_optimizer_fps_fog_cull_map_tiles, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cull map tiles outside the FPS Fog radius")
MACRO_CONFIG_INT(AcOptimizerFpsFogRenderRect, ac_optimizer_fps_fog_render_rect, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draw outline box showing the FPS Fog area (debug)")
MACRO_CONFIG_INT(AcOptimizerHighPriority, ac_optimizer_high_priority, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Set DDNet process priority to High in Windows")
MACRO_CONFIG_INT(AcOptimizerDiscordNormalPriority, ac_optimizer_discord_normal_priority, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keep Discord process priority at Normal in Windows when optimizer is active")
MACRO_CONFIG_INT(AcTimerResolution, ac_timer_resolution, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Windows timer resolution mode (0=Default, 1=1.0ms, 2=Max 0.5ms)")

// Fast Input Prediction Modes & Amounts
MACRO_CONFIG_INT(AcConfigVersion, ac_config_version, 0, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient default configuration version")
MACRO_CONFIG_INT(AcInputs, ac_inputs, 8, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Input prediction mode (0 = off, 1 = fast, 2 = best, 3 = saiko, 4 = delta, 5 = f, 6 = cloud, 7 = aclient, 8 = ax30, 9 = axv2, 10 = axv3)")
MACRO_CONFIG_INT(AcInputsVisibleMask, ac_inputs_visible_mask, 895, 0, 2047, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Bitmask of visible input modes in settings selector")

// AClient Mode (Fallback Linear Formula)
MACRO_CONFIG_INT(AcAClientInputAmount, ac_aclient_input_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(AcAClientInputLatencyComp, ac_aclient_input_latency_comp, 0, 0, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient input latency compensation (0-50%)")
MACRO_CONFIG_INT(AcAClientInputInterpolation, ac_aclient_input_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient input interpolation mode (1 = linear, 2 = cubic, 3 = smooth)")
MACRO_CONFIG_INT(AcAClientInputOthers, ac_aclient_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply AClient input to other tees")
MACRO_CONFIG_INT(AcAClientInputOthersAmount, ac_aclient_input_others_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient input prediction amount for other tees in 0.01 ticks")

// aX30 Mode
MACRO_CONFIG_INT(AcAX30InputAmount, ac_ax30_input_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aX30 prediction offset in 0.01 ticks")
MACRO_CONFIG_INT(AcAX30AdaptiveJitter, ac_ax30_adaptive_jitter, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aX30 adaptive latency compensation")
MACRO_CONFIG_INT(AcAX30CollisionClamp, ac_ax30_collision_clamp, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aX30 boundary safety filter")
MACRO_CONFIG_INT(AcAX30Interpolation, ac_ax30_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aX30 motion profile preset (1-3)")
MACRO_CONFIG_INT(AcAX30Others, ac_ax30_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply aX30 to other players")
MACRO_CONFIG_INT(AcAX30OthersAmount, ac_ax30_others_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aX30 prediction offset for other players in 0.01 ticks")

// aXv2 Mode (aX30 v2)
MACRO_CONFIG_INT(AcAXv2InputAmount, ac_axv2_input_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv2 prediction offset in 0.01 ticks")
MACRO_CONFIG_INT(AcAXv2AdaptiveJitter, ac_axv2_adaptive_jitter, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv2 adaptive latency compensation")
MACRO_CONFIG_INT(AcAXv2CollisionClamp, ac_axv2_collision_clamp, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv2 boundary safety filter")
MACRO_CONFIG_INT(AcAXv2Interpolation, ac_axv2_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv2 motion profile preset (1-3)")
MACRO_CONFIG_INT(AcAXv2Others, ac_axv2_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply aXv2 to other players")
MACRO_CONFIG_INT(AcAXv2OthersAmount, ac_axv2_others_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv2 prediction offset for other players in 0.01 ticks")

// aXv3 Mode (aX30 v3 - O(1) PCHIP + RFC 6298 EWMA + Axis Wall-Slide)
MACRO_CONFIG_INT(AcAXv3InputAmount, ac_axv3_input_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv3 prediction offset in 0.01 ticks")
MACRO_CONFIG_INT(AcAXv3AdaptiveJitter, ac_axv3_adaptive_jitter, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv3 adaptive latency compensation")
MACRO_CONFIG_INT(AcAXv3CollisionClamp, ac_axv3_collision_clamp, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv3 axis-separated boundary safety filter")
MACRO_CONFIG_INT(AcAXv3Interpolation, ac_axv3_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv3 motion profile preset (1 = PCHIP, 2 = Linear, 3 = Cubic)")
MACRO_CONFIG_INT(AcAXv3Others, ac_axv3_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply aXv3 to other players")
MACRO_CONFIG_INT(AcAXv3OthersAmount, ac_axv3_others_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "aXv3 prediction offset for other players in 0.01 ticks")


// Fast Mode
MACRO_CONFIG_INT(AcFastInputAmount, ac_fast_input_amount, 20, 1, 40, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fast input prediction offset in ms")
MACRO_CONFIG_INT(AcFastInputOthers, ac_fast_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply fast input to other tees")
MACRO_CONFIG_INT(AcFastInputOthersAmount, ac_fast_input_others_amount, 10, 1, 40, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fast input prediction offset for other tees in ms")

// Split Hook and Move input prediction
MACRO_CONFIG_INT(AcInputSplitHookMove, ac_input_split_hook_move, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Decouple hook prediction offset from A/D movement offset")
MACRO_CONFIG_INT(AcFastInputHookAmount, ac_fast_input_hook_amount, 20, 1, 40, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fast input hook prediction offset in ms")
MACRO_CONFIG_INT(AcTickInputHookAmount, ac_tick_input_hook_amount, 100, 0, 3000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hook prediction offset for advanced tick modes in 0.01 ticks")

// Best Mode
MACRO_CONFIG_INT(AcBestInputAmount, ac_best_input_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(AcBestInputSmoothing, ac_best_input_smoothing, 0, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input smoothing amount (0-100%)")
MACRO_CONFIG_INT(AcBestInputLatencyComp, ac_best_input_latency_comp, 0, 0, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input latency compensation (0-50%)")
MACRO_CONFIG_INT(AcBestInputInterpolation, ac_best_input_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input interpolation mode (1 = linear, 2 = cubic, 3 = smooth)")
MACRO_CONFIG_INT(AcBestInputOthers, ac_best_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply best input to other tees")
MACRO_CONFIG_INT(AcBestInputOthersAmount, ac_best_input_others_amount, 100, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input prediction amount for other tees in 0.01 ticks")

// Saiko Mode
MACRO_CONFIG_INT(AcSaikoInputAmount, ac_saiko_input_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saiko input amount in 0.01 ticks")
MACRO_CONFIG_INT(AcSaikoInputOthers, ac_saiko_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Saiko input to other tees")
MACRO_CONFIG_INT(AcSaikoInputOthersAmount, ac_saiko_input_others_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saiko input amount for other tees in 0.01 ticks")

// Delta Mode
MACRO_CONFIG_INT(AcDeltaInputAmount, ac_delta_input_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Delta input amount in 0.01 ticks")
MACRO_CONFIG_INT(AcDeltaInputOthers, ac_delta_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply delta input to other tees")
MACRO_CONFIG_INT(AcDeltaInputOthersAmount, ac_delta_input_others_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Delta input amount for other tees in 0.01 ticks")

// F Mode
MACRO_CONFIG_INT(AcFInputAmount, ac_f_input_amount, 1000, 0, 5000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "F input amount in 0.001-tick units")
MACRO_CONFIG_INT(AcFInputOthers, ac_f_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply F input to other tees")
MACRO_CONFIG_INT(AcFInputOthersAmount, ac_f_input_others_amount, 1000, 0, 5000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "F input amount for other tees in 0.001-tick units")

// Cloud Mode
MACRO_CONFIG_INT(AcCloudInputAmount, ac_cloud_input_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cloud input amount in 0.01 ticks")
MACRO_CONFIG_INT(AcCloudInputOthers, ac_cloud_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply cloud input to other tees")
MACRO_CONFIG_INT(AcCloudInputOthersAmount, ac_cloud_input_others_amount, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cloud input amount for other tees in 0.01 ticks")

// Repredict Hook
MACRO_CONFIG_INT(AcFastInputRepredictHook, ac_fast_input_repredict_hook, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Repredict fast input hook when direction changes")

// Fast Input Others Filter
MACRO_CONFIG_INT(AcFastInputOthersOnlyFrozen, ac_fast_input_others_only_frozen, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only apply fast input prediction to other tees when they are frozen")

// ==========================================
// AClient Modular HUD (Beta)
// ==========================================
MACRO_CONFIG_INT(AcHudKeystrokes, ac_hud_keystrokes, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show on-screen Keystrokes overlay (Beta)")
MACRO_CONFIG_INT(AcHudKeystrokesX, ac_hud_keystrokes_x, 3, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes HUD horizontal position percent")
MACRO_CONFIG_INT(AcHudKeystrokesY, ac_hud_keystrokes_y, 72, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes HUD vertical position percent")
MACRO_CONFIG_INT(AcHudKeystrokesScale, ac_hud_keystrokes_scale, 100, 50, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes HUD scale percent")
MACRO_CONFIG_INT(AcHudKeystrokesAlpha, ac_hud_keystrokes_alpha, 85, 20, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes HUD opacity percent")
MACRO_CONFIG_INT(AcHudKeystrokesLayout, ac_hud_keystrokes_layout, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes layout: 0=WASD + LMB/RMB/Space, 1=A/D + Hook/Fire/Jump")

MACRO_CONFIG_INT(AcHudSpeedometer, ac_hud_speedometer, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show digital Speedometer / Movement Info HUD (Beta)")
MACRO_CONFIG_INT(AcHudSpeedometerX, ac_hud_speedometer_x, 50, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speedometer HUD horizontal position percent")
MACRO_CONFIG_INT(AcHudSpeedometerY, ac_hud_speedometer_y, 82, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speedometer HUD vertical position percent")
MACRO_CONFIG_INT(AcHudSpeedometerScale, ac_hud_speedometer_scale, 100, 50, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speedometer HUD scale percent")
MACRO_CONFIG_INT(AcHudSpeedometerAlpha, ac_hud_speedometer_alpha, 85, 20, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speedometer HUD opacity percent")

// Profiles (0: DDNet, 1: KoG)
MACRO_CONFIG_INT(AcProfileSource, ac_profile_source, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Profile data source (0: DDNet, 1: KoG)")
MACRO_CONFIG_INT(AcProfileViewMode, ac_profile_view_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Profile view mode (0: Individual, 1: Team)")

// Custom Gameskin Sharing & Downloads
MACRO_CONFIG_INT(AcShowRemoteGameSkins, ac_show_remote_gameskins, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show other AClient players' custom gameskins")
MACRO_CONFIG_INT(AcScoreboardGameSkinActions, ac_scoreboard_gameskin_actions, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show copy/hide gameskin and entities options in scoreboard (Tab) player popup")
MACRO_CONFIG_INT(AcZoomCooldownMs, ac_zoom_cooldown_ms, 0, 0, 250, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Minimum cooldown in ms between zoom+/zoom- steps when holding a key (0 = unlimited)")
MACRO_CONFIG_INT(ClDownloadGameskins, cl_download_gameskins, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Download gameskins on-the-fly")
MACRO_CONFIG_INT(AcGameskinDownloadInitial, ac_gameskin_download_initial, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Download remote gameskins upon joining the server")
MACRO_CONFIG_INT(AcGameskinDownloadFrozen, ac_gameskin_download_frozen, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Download remote gameskins when player is frozen")
MACRO_CONFIG_INT(AcGameskinDownloadEcho, ac_gameskin_download_echo, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show chat echo notification when downloading gameskins")
MACRO_CONFIG_STR(ClGameskinDownloadUrl, cl_gameskin_download_url, 128, "https://raw.githubusercontent.com/AgusClient/gameskins/main/", CFGFLAG_CLIENT | CFGFLAG_SAVE, "URL used to download gameskins")
MACRO_CONFIG_INT(ClDownloadEntities, cl_download_entities, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Download custom entities on-the-fly")
MACRO_CONFIG_STR(ClEntitiesDownloadUrl, cl_entities_download_url, 128, "https://raw.githubusercontent.com/AgusClient/entities/main/", CFGFLAG_CLIENT | CFGFLAG_SAVE, "URL used to download custom entities")
MACRO_CONFIG_STR(AcPresenceUrl, ac_presence_url, 128, "", CFGFLAG_CLIENT, "Presence relay server URL")
MACRO_CONFIG_INT(AcConfigAutoSyncOnStartup, ac_config_auto_sync_on_startup, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Automatically send player config to website on startup when Discord is linked")
MACRO_CONFIG_INT(AcConfigSyncDpi, ac_config_sync_dpi, 0, 0, 50000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saved mouse DPI for player config sync (0 = empty)")

// AClient Authentication & HWID
MACRO_CONFIG_INT(ClAuthRequired, cl_auth_required, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Requerir inicio de sesion con modal al iniciar (0: apagado, 1: encendido)")
MACRO_CONFIG_STR(ClAuthUser, cl_auth_user, 64, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient authentication username")
MACRO_CONFIG_STR(ClAuthPass, cl_auth_pass, 64, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient authentication password")
MACRO_CONFIG_INT(ClAuthRemember, cl_auth_remember, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Remember AClient login credentials")
MACRO_CONFIG_STR(ClAuthHwid, cl_auth_hwid, 65, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient machine hardware ID")

// Greet & Last Tag System
MACRO_CONFIG_STR(AcGreetMessage, ac_greet_message, 128, "wenas", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mensaje de saludo al presionar el bind de saludar al ultimo que te taggeo")
MACRO_CONFIG_INT(AcGreetWhisperMode, ac_greet_whisper_mode, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Responder por susurro si el ultimo tag fue un susurro recibido")

// AFK / Tabbed out Auto-Reply
MACRO_CONFIG_INT(AcAfkAutoReply, ac_afk_auto_reply, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto-responder si te taggean mientras el juego esta tabulado (AFK)")
MACRO_CONFIG_STR(AcAfkAutoReplyMsg, ac_afk_auto_reply_msg, 128, "Estoy tabulado / afk", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mensaje de auto-respuesta cuando estas tabulado y te taggean")
MACRO_CONFIG_INT(AcAfkAutoReplyCooldown, ac_afk_auto_reply_cooldown, 30, 5, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cooldown en segundos para no repetir auto-respuesta al mismo jugador")
MACRO_CONFIG_INT(AcAfkNotifyOnReturn, ac_afk_notify_on_return, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Avisar en chat local al volver al juego si alguien te taggeo mientras estabas tabulado")

// Sound Packs
MACRO_CONFIG_STR(AcSoundPack, ac_sound_pack, 128, "default", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Current sound pack / audio theme")

// Theme & UI Style
MACRO_CONFIG_INT(AcModernUi, ac_modern_ui, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable AClient modern dark-glass UI with customizable accent")
MACRO_CONFIG_INT(AcUiThemePreset, ac_ui_theme_preset, 2, 0, 7, CFGFLAG_CLIENT | CFGFLAG_SAVE, "AClient global menu theme preset (0=Classic, 1=OLED Pure, 2=Obsidian Dark, 3=Violet Glass, 4=Light, 5=High Contrast, 6=Custom Modern, 7=Midnight Cyan)")
MACRO_CONFIG_INT(AcOledUiAlpha, ac_oled_ui_alpha, 88, 60, 98, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Structured theme panel opacity percentage (60-98)")
MACRO_CONFIG_INT(AcThemeCustomEnabled, ac_theme_custom_enabled, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply custom swatch color overrides to the active structured UI theme")
MACRO_CONFIG_COL(AcThemeBgColor, ac_theme_bg_color, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom background color for structured UI theme")
MACRO_CONFIG_COL(AcThemeSurfaceColor, ac_theme_surface_color, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom surface color for structured UI theme")
MACRO_CONFIG_COL(AcThemeAccentColor, ac_theme_accent_color, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom accent color for structured UI theme")
MACRO_CONFIG_INT(AcMenuPacing, ac_menu_pacing, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Limit FPS in offline menus to monitor refresh rate (30 FPS unfocused, 0 FPS minimized)")
MACRO_CONFIG_INT(AcDdnetFiles, ac_ddnet_files, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Also read skins, assets, maps and demos from the DDNet user folder in read-only mode (from next start)")
MACRO_CONFIG_COL(AcThemeColor, ac_theme_color, 12050856, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color de acento del tema AClient (bordes, botones y marcas X)")
MACRO_CONFIG_COL(AcColorX, ac_color_x, 12050856, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color de la marca X en opciones ON/OFF")
MACRO_CONFIG_COL(AcColorBorder, ac_color_border, 12050856, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color de los bordes del bloque/tarjeta")
MACRO_CONFIG_COL(AcColorBg, ac_color_bg, 3215086858, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color del fondo del bloque/tarjeta")
MACRO_CONFIG_COL(AcColorDetails, ac_color_details, 12050856, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color de detalles y subrayado de pestañas")

// Auto-Updater & Version Manager
MACRO_CONFIG_INT(AcUpdaterShowPrereleases, ac_updater_show_prereleases, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show and allow downloading pre-release versions in AClient updater")
// Tee Skin Downloads
MACRO_CONFIG_INT(AcDownloadSkinsFrozen, ac_download_skins_frozen, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Descargar skins del tee solo cuando estoy freezeado")
MACRO_CONFIG_INT(AcShowInMenuIcon, ac_show_in_menu_icon, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mostrar logo/icono de opciones arriba del tee al presionar escape o abrir el menu")

// Custom Aspect Ratio & Black Bars
MACRO_CONFIG_INT(AcCustomAspectRatio, ac_custom_aspect_ratio, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable custom aspect ratio override")
MACRO_CONFIG_INT(AcCustomAspectRatioMode, ac_custom_aspect_ratio_mode, 0, 0, 5, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Aspect ratio preset (0=4:3, 1=16:10, 2=5:4, 3=16:9, 4=21:9, 5=Custom)")
MACRO_CONFIG_INT(AcCustomAspectRatioNum, ac_custom_aspect_ratio_num, 4, 1, 256, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom aspect ratio width numerator")
MACRO_CONFIG_INT(AcCustomAspectRatioDen, ac_custom_aspect_ratio_den, 3, 1, 256, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom aspect ratio height denominator")
MACRO_CONFIG_INT(AcCustomAspectRatioBlackBars, ac_custom_aspect_ratio_black_bars, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render solid black bars instead of stretching custom aspect ratio")
MACRO_CONFIG_INT(AcCustomAspectRatioIngameOnly, ac_custom_aspect_ratio_ingame_only, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply custom aspect ratio only while playing in-game")

// Chat History & Scroll
MACRO_CONFIG_INT(AcChatMaxLines, ac_chat_max_lines, 64, 64, 512, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Maximum number of chat lines stored in history (default 64, up to 512)")

// Hooked Tile Glow & Remote Entities
MACRO_CONFIG_INT(AcHookedTile, ac_hooked_tile, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Iluminar el bloque enganchado por tu hook")
MACRO_CONFIG_INT(AcHookedTileGlow, ac_hooked_tile_glow, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Efecto de resplandor / brillo luminoso (Glow) en el bloque enganchado")
MACRO_CONFIG_COL(AcHookedTileColor, ac_hooked_tile_color, 12425635, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color de iluminacion del bloque enganchado")
MACRO_CONFIG_INT(AcHookedTileOpacity, ac_hooked_tile_opacity, 35, 5, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Opacidad del bloque iluminado (%)")
MACRO_CONFIG_INT(AcHookedTileRgb, ac_hooked_tile_rgb, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Modo Rainbow RGB animado en el bloque enganchado")
MACRO_CONFIG_INT(AcHookedTileSpeed, ac_hooked_tile_speed, 25, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Velocidad de ciclo Rainbow RGB en el bloque enganchado")
MACRO_CONFIG_INT(AcHookedTileOthers, ac_hooked_tile_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mostrar iluminacion en bloques hookeados por otros jugadores")
MACRO_CONFIG_INT(AcShowRemoteEntitiesOnHook, ac_show_remote_entities_on_hook, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mostrar entidades remotas (Supabase) en bloques hookeados por otros jugadores")
MACRO_CONFIG_STR(ClDummyAssetEntities, cl_dummy_asset_entities, 64, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom entities pack for dummy player (used for testing hooked tile replacement)")

// Media Background
MACRO_CONFIG_INT(AcMenuMediaBackground, ac_menu_media_background, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable custom media background in offline menus")
MACRO_CONFIG_INT(AcGameMediaBackground, ac_game_media_background, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable custom media background in game background rendering")
MACRO_CONFIG_STR(AcMenuMediaBackgroundPath, ac_menu_media_background_path, IO_MAX_PATH_LENGTH, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Path to the custom menu media background file")
MACRO_CONFIG_INT(AcGameMediaBackgroundOffset, ac_game_media_background_offset, 0, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How much the custom media background is fixed to the map when rendering the in-game background")

// Text Gradient
MACRO_CONFIG_INT(AcNameplateGradient, ac_nameplate_gradient, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Gradient player nicknames")
MACRO_CONFIG_INT(AcNameplateGradientClan, ac_nameplate_gradient_clan, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Gradient player clan tags")
MACRO_CONFIG_INT(AcNameplateGradientMode, ac_nameplate_gradient_mode, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Gradient mode (0 = skin colors, 1 = custom, 2 = rainbow)")
MACRO_CONFIG_INT(AcNameplateGradientColorCount, ac_nameplate_gradient_color_count, 2, 2, 4, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Number of custom gradient colors")
MACRO_CONFIG_COL(AcNameplateGradientColor1, ac_nameplate_gradient_color1, 0xFF3366FFU, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Custom gradient color 1")
MACRO_CONFIG_COL(AcNameplateGradientColor2, ac_nameplate_gradient_color2, 0xFF66CCFFU, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Custom gradient color 2")
MACRO_CONFIG_COL(AcNameplateGradientColor3, ac_nameplate_gradient_color3, 0xFF33FF99U, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Custom gradient color 3")
MACRO_CONFIG_COL(AcNameplateGradientColor4, ac_nameplate_gradient_color4, 0xFFFFCC33U, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Custom gradient color 4")
MACRO_CONFIG_INT(AcNameplateGradientSkin, ac_nameplate_gradient_skin, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply gradient colors to player skin body and feet")
MACRO_CONFIG_INT(AcNameplateGradientEverything, ac_nameplate_gradient_everything, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply gradient to all rendered text")
MACRO_CONFIG_INT(AcNameplateGradientAnimateSpeed, ac_nameplate_gradient_animate_speed, 35, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speed of the animated gradient sweep, in percent")
MACRO_CONFIG_INT(AcNameplateGradientTarget, ac_nameplate_gradient_target, 2, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Who the gradient applies to (0 = own, 1 = others, 2 = all)")

// Motion Blur
MACRO_CONFIG_INT(AcMotionBlur, ac_motion_blur, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable motion blur via previous-frame blending")
MACRO_CONFIG_INT(AcMotionBlurStrength, ac_motion_blur_strength, 50, 0, 95, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Strength of motion blur frame blending (0-95%)")

// Keystrokes (Separated Keyboard + Mouse)
MACRO_CONFIG_INT(AcKeystrokesStyle, ac_keystrokes_style, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keystrokes style (0 = Classic, 1 = Minecraft, 2 = DDNet)")
MACRO_CONFIG_INT(AcKeystrokesKeyboard, ac_keystrokes_keyboard, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show keyboard keystrokes HUD")
MACRO_CONFIG_INT(AcKeystrokesKeyboardPreset, ac_keystrokes_keyboard_preset, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Keyboard keystrokes preset (0 = wasd-minimal, 1 = wasd-full, 2 = micro)")
MACRO_CONFIG_INT(AcKeystrokesMouse, ac_keystrokes_mouse, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show mouse keystrokes HUD")
MACRO_CONFIG_INT(AcKeystrokesMousePreset, ac_keystrokes_mouse_preset, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Mouse keystrokes preset (1 = mouse-arrow, 2 = mouse-dot-dot, 3 = mouse-nothing)")
MACRO_CONFIG_INT(AcKeystrokesMcLayout, ac_keystrokes_mc_layout, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Minecraft keystrokes layout (0 = Full, 1 = Only A/D)")
MACRO_CONFIG_INT(AcKeystrokesMcShowLmb, ac_keystrokes_mc_show_lmb, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show LMB in Minecraft keystrokes")
MACRO_CONFIG_INT(AcKeystrokesMcShowRmb, ac_keystrokes_mc_show_rmb, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show RMB in Minecraft keystrokes")
MACRO_CONFIG_INT(AcKeystrokesMcShowSpace, ac_keystrokes_mc_show_space, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show Space in Minecraft keystrokes")
MACRO_CONFIG_INT(AcKeystrokesMcPressedOpacity, ac_keystrokes_mc_pressed_opacity, 92, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Pressed key opacity in Minecraft keystrokes")

// Team Voice Chat (UDP Relay + Opus)
MACRO_CONFIG_INT(AcVoiceEnabled, ac_voice_enabled, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable AClient Team Voice Chat")
MACRO_CONFIG_STR(AcVoiceRelayAddr, ac_voice_relay_addr, 128, "137.131.163.81:9987", CFGFLAG_CLIENT | CFGFLAG_SAVE, "UDP Voice Relay address (IP:Port)")
MACRO_CONFIG_INT(AcVoiceMode, ac_voice_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice activation mode (0 = Push-to-Talk, 1 = Voice Activity / VAD)")
MACRO_CONFIG_INT(AcVoiceVadThreshold, ac_voice_vad_threshold, 15, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice Activity Detection threshold percent (1-100)")
MACRO_CONFIG_INT(AcVoiceOnlyTeam, ac_voice_only_team, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only connect voice chat when in a team > 0 (ignore team 0)")
MACRO_CONFIG_INT(AcVoiceVolume, ac_voice_volume, 100, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Incoming voice chat volume percent (0-200%)")
MACRO_CONFIG_INT(AcVoiceMicGain, ac_voice_mic_gain, 100, 20, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Microphone input gain percent (20-300%)")
MACRO_CONFIG_INT(AcVoiceHud, ac_voice_hud, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show speaking teammates indicator on HUD")
MACRO_CONFIG_INT(AcVoiceLoopback, ac_voice_loopback, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Local microphone loopback test mode")
MACRO_CONFIG_STR(AcVoiceMicDevice, ac_voice_mic_device, 128, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Microphone capture device name (empty = system default)")
MACRO_CONFIG_STR(AcVoiceOutputDevice, ac_voice_output_device, 128, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice chat playback output device name (empty = system default)")
MACRO_CONFIG_STR(AcVoiceSavedVolumes, ac_voice_saved_volumes, 2048, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saved per-player voice chat volumes and mutes (name=vol:mute;...)")
MACRO_CONFIG_STR(AcVoiceModKey, ac_voice_mod_key, 128, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saved Voice Chat moderator key")
MACRO_CONFIG_INT(AcVoiceModMuteMinutes, ac_voice_mod_mute_minutes, 0, 0, 525600, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice Chat global moderator mute duration in minutes (0 = permanent)")

// Voice-to-Text Chat Dictation (Groq Whisper via Cloudflare Worker)
MACRO_CONFIG_INT(AcVoiceTextEnabled, ac_voice_text_enabled, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable push-to-talk voice-to-text chat dictation")
MACRO_CONFIG_INT(AcVoiceTextChannel, ac_voice_text_channel, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice-to-text chat channel (0 = Team only, 1 = General / All chat)")
MACRO_CONFIG_STR(AcVoiceTextLang, ac_voice_text_lang, 16, "es", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Voice-to-text language code (es, en, pt, auto)")
MACRO_CONFIG_INT(AcVoiceTextConfirmTimeout, ac_voice_text_confirm_timeout, 8, 3, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Seconds to confirm transcribed message before auto-cancel")
MACRO_CONFIG_STR(AcVoiceTextUrl, ac_voice_text_url, 256, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom Cloudflare Worker URL for voice-to-text (empty = default AClient worker)")
MACRO_CONFIG_STR(AcVoiceTextApiKey, ac_voice_text_api_key, 128, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Optional personal Groq API key (sends directly to Groq if set)")

// Download Speed Limiter (Skins, GameSkins, Entities, DB/HTTP)
MACRO_CONFIG_INT(AcDownloadSpeedLimitKbps, ac_download_speed_limit_kbps, 256, 0, 4096, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Max download speed in KB/s for skins, gameskins, entities and DB/HTTP queries (0 = unlimited)")

// Music Player (Top-center Dynamic Island HUD + ESC controls)
MACRO_CONFIG_INT(BcMusicPlayer, bc_music_player, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show the top-center music player HUD")
MACRO_CONFIG_INT(BcMusicPlayerVisualizerMode, bc_music_player_visualizer_mode, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player visualizer mode (0 = bottom, 1 = center, 2 = up)")
MACRO_CONFIG_INT(BcMusicPlayerVisualizerRounding, bc_music_player_visualizer_rounding, 100, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player visualizer rounding (0 = cube, >=100 = soft)")
MACRO_CONFIG_INT(BcMusicPlayerVisualizerColumns, bc_music_player_visualizer_columns, 5, 5, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player visualizer columns")
MACRO_CONFIG_INT(BcMusicPlayerColorMode, bc_music_player_color_mode, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player accent color mode (0 = static, 1 = dynamic cover)")
MACRO_CONFIG_COL(BcMusicPlayerStaticColor, bc_music_player_static_color, 6864819, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player static accent color")
MACRO_CONFIG_INT(BcMusicPlayerTextScale, bc_music_player_text_scale, 90, 70, 150, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player text scale percent")
MACRO_CONFIG_INT(BcMusicPlayerShowLyrics, bc_music_player_show_lyrics, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show synchronized lyrics in music player")
MACRO_CONFIG_INT(BcMusicPlayerShowCurrentTime, bc_music_player_show_current_time, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show game timer / current time tab below lyrics music player")
MACRO_CONFIG_INT(AcMusicShareVolume, ac_music_share_volume, 60, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Shared music playback volume percent (0-200%)")
MACRO_CONFIG_INT(BcHudMusicPlayerX, bc_hud_music_player_x, 198, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Legacy Music player HUD X")
MACRO_CONFIG_INT(BcHudMusicPlayerY, bc_hud_music_player_y, 0, 0, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Legacy Music player HUD Y")
MACRO_CONFIG_INT(BcHudMusicPlayerScale, bc_hud_music_player_scale, 100, 25, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Legacy Music player HUD scale")
MACRO_CONFIG_INT(BcHudMusicPlayerLayoutMigrated, bc_hud_music_player_layout_migrated, 5, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player HUD layout migration state")

// Focus Mode (Distraction-free HUD / Chat / Overlays toggle)
MACRO_CONFIG_INT(ClFocusMode, cl_focus_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable focus mode to hide HUD, chat, and visual distractions")
MACRO_CONFIG_INT(ClFocusModeHideHud, cl_focus_mode_hide_hud, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide HUD in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideChat, cl_focus_mode_hide_chat, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide chat in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideSongPlayer, cl_focus_mode_hide_song_player, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide music player in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideUI, cl_focus_mode_hide_ui, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide secondary UI and overlays in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideNames, cl_focus_mode_hide_names, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide player nameplates in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideEffects, cl_focus_mode_hide_effects, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide particles and trails in focus mode")
MACRO_CONFIG_INT(ClFocusModeHideScoreboard, cl_focus_mode_hide_scoreboard, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide scoreboard in focus mode")
MACRO_CONFIG_INT(ClFocusModeAutoReply, cl_focus_mode_auto_reply, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto reply to mentions/whispers when focus mode hides chat")
MACRO_CONFIG_STR(ClFocusModeAutoReplyMessage, cl_focus_mode_auto_reply_message, 128, "my chat is hidden", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto-reply message when focus mode hides chat")

// Real Hitbox Center Dot (BestClient)
MACRO_CONFIG_INT(BcShowRealHitbox, bc_show_real_hitbox, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show a dot at the center of your real hitbox")
MACRO_CONFIG_COL(BcShowRealHitboxColor, bc_show_real_hitbox_color, 0xFFFFFFFFU, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of the real hitbox center dot")

// Snap Tap (BestClient)
MACRO_CONFIG_INT(BcSnapTap, bc_snap_tap, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable Snap Tap for opposite left/right inputs")
MACRO_CONFIG_INT(BcSnapTapDelay, bc_snap_tap_delay, 0, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Snap Tap direction switch delay in milliseconds (0 = off)")

// Gores Mode (BestClient)
MACRO_CONFIG_INT(BcGoresMode, bc_gores_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Entity-like gores mode (fire hammer with +fire and return to gun)")
MACRO_CONFIG_INT(BcGoresModeDisableIfWeapons, bc_gores_mode_disable_weapons, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable gores mode when holding shotgun, grenade or laser")

// Tee Color Finish Styles (AClient)
MACRO_CONFIG_INT(AcTeeFinishMode, ac_tee_finish_mode, 0, 0, 5, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee visual color finish (0=Off, 1=Pastel, 2=Glossy, 3=Metallic, 4=Neon, 5=Matte)")
MACRO_CONFIG_INT(AcTeeFinishStrength, ac_tee_finish_strength, 75, 10, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee visual finish intensity percent (10-100)")
MACRO_CONFIG_INT(AcTeeFinishTarget, ac_tee_finish_target, 2, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Who the tee finish applies to (0=Own, 1=Others, 2=All)")
MACRO_CONFIG_INT(AcTeeFinishAnim, ac_tee_finish_anim, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Animate metallic/glossy specular sheen on tees")

