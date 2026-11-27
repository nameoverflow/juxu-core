#include "juxu_core.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Geisha runtime & exported entry points */
extern void __geisha_init(void);
extern void gc_set_mem_limit(size_t soft_limit_bytes);

extern int64_t gs_juxu_engine_new(void *fv);
extern void gs_juxu_engine_free(int64_t h, void *fv);

extern int32_t gs_juxu_engine_load_dict_mmap(int64_t h, int32_t schema_id, const char *path, void *fv);
extern int32_t gs_juxu_engine_load_pinyin_dict_mmap(int64_t h, const char *path, void *fv);
extern int32_t gs_juxu_engine_load_english_dict_mmap(int64_t h, const char *path, void *fv);
extern int32_t gs_juxu_engine_load_emoji_table_mmap(int64_t h, const char *path, void *fv);
extern int32_t gs_juxu_engine_load_aux_mmap(int64_t h, const char *path, void *fv);
extern void gs_juxu_engine_retain_only_schema_dict(int64_t h, int32_t schema_id, void *fv);
extern int32_t gs_juxu_engine_has_active_dict(int64_t h, void *fv);

extern int32_t gs_juxu_engine_load_config(int64_t h, const char *path, void *fv);
extern int32_t gs_juxu_engine_save_config(int64_t h, const char *path, void *fv);
extern void gs_juxu_engine_set_config_toml(int64_t h, const char *toml_str, void *fv);
extern const char *gs_juxu_engine_get_config_toml(int64_t h, void *fv);
extern void gs_juxu_engine_set_config_json(int64_t h, const char *json_str, void *fv);
extern const char *gs_juxu_engine_get_config_json(int64_t h, void *fv);
extern const char *gs_juxu_config_toml_to_json(const char *toml_str, void *fv);
extern const char *gs_juxu_config_json_to_toml(const char *json_str, void *fv);

extern int32_t gs_juxu_engine_load_user_data(int64_t h, const char *path, void *fv);
extern int32_t gs_juxu_engine_import_user_data_tsv(int64_t h, const char *tsv_str, void *fv);
extern int64_t gs_juxu_engine_user_data_seq(int64_t h, void *fv);
extern const char *gs_juxu_engine_export_user_data_tsv(int64_t h, void *fv);
extern int32_t gs_juxu_engine_is_user_dirty(int64_t h, void *fv);

extern int32_t gs_juxu_engine_get_schema(int64_t h, void *fv);
extern const char *gs_juxu_engine_toggle_ascii_json(int64_t h, void *fv);

extern void gs_juxu_engine_set_key_layout(
    int64_t h, const void *centers_xy_52, double origin_x, double origin_y, double pitch_x, double pitch_y, void *fv);
extern void gs_juxu_engine_set_t9_layout(
    int64_t h, const void *centers_xy_16, double origin_x, double origin_y, double pitch_x, double pitch_y, void *fv);
extern void gs_juxu_engine_reset_touch_profile(int64_t h, void *fv);
extern void gs_juxu_engine_set_touch_profile(int64_t h, const void *offsets_xy_52, const void *counts_26, void *fv);

extern const char *gs_juxu_engine_add_user_phrase(int64_t h, const char *phrase, void *fv);
extern int32_t gs_juxu_engine_remove_user_phrase(int64_t h, const char *phrase, void *fv);
extern const char *gs_juxu_engine_list_user_phrases_json(int64_t h, void *fv);

extern void gs_juxu_engine_clear(int64_t h, void *fv);
extern void gs_juxu_engine_trim_memory(int64_t h, void *fv);
extern void gs_juxu_engine_abandon(int64_t h, int64_t timestamp_ms, void *fv);
extern void gs_juxu_engine_notify_post_commit_backspace(int64_t h, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_commit_pending_json(int64_t h, int64_t timestamp_ms, void *fv);
extern void gs_juxu_engine_reset_quote_state(int64_t h, void *fv);

extern const char *gs_juxu_engine_handle_key_json(
    int64_t h, int32_t keycode, int32_t unicode_scalar, int32_t has_cmd_or_ctrl, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_push_touch_json(
    int64_t h, int32_t reported_ascii, double x, double y, int32_t is_normalized, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_push_t9_touch_json(
    int64_t h, int32_t reported_digit, double x, double y, int32_t is_normalized, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_lock_t9_syllable_json(int64_t h, const char *syllable_utf8, void *fv);
extern const char *gs_juxu_engine_select_candidate_json(int64_t h, int32_t page_rel_index, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_select_abs_candidate_json(int64_t h, int32_t abs_index, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_all_candidates_json(int64_t h, int32_t max_count, void *fv);
extern const char *gs_juxu_engine_touch_profile_json(int64_t h, void *fv);
extern const char *gs_juxu_engine_page_turn_json(int64_t h, int32_t delta, void *fv);
extern const char *gs_juxu_engine_state_json(int64_t h, void *fv);

extern void gs_juxu_engine_set_context(int64_t h, const char *context_utf8, void *fv);
extern void gs_juxu_engine_accept_prediction(int64_t h, const char *text_utf8, int64_t timestamp_ms, void *fv);
extern const char *gs_juxu_engine_predict_next_json(int64_t h, int32_t max_count, void *fv);
extern const char *gs_juxu_engine_drain_eval_log_jsonl(int64_t h, void *fv);

static pthread_once_t g_juxu_init_once = PTHREAD_ONCE_INIT;

static void juxu_do_init(void)
{
    __geisha_init();
    /* Soft memory limit suited for iOS keyboard extension Jetsam budgets (48 MB) */
    gc_set_mem_limit(24u * 1024u * 1024u);
}

static inline void ensure_init(void)
{
    pthread_once(&g_juxu_init_once, juxu_do_init);
}

static inline int64_t to_handle(const JuxuEngineHandle *h)
{
    return (int64_t)(uintptr_t)h;
}

static inline char *dup_cstr(const char *s)
{
    if (!s) return strdup("");
    return strdup(s);
}

static inline const char *safe_cstr(const char *s)
{
    return s ? s : "";
}

JuxuEngineHandle *juxu_engine_new(void)
{
    ensure_init();
    int64_t h = gs_juxu_engine_new(NULL);
    return (JuxuEngineHandle *)(uintptr_t)h;
}

void juxu_engine_free(JuxuEngineHandle *handle)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_free(to_handle(handle), NULL);
}

void juxu_string_free(char *ptr)
{
    free(ptr);
}

bool juxu_engine_load_dict_mmap(JuxuEngineHandle *handle, uint32_t schema_id, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_dict_mmap(to_handle(handle), (int32_t)schema_id, path, NULL) != 0;
}

bool juxu_engine_load_pinyin_dict_mmap(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_pinyin_dict_mmap(to_handle(handle), path, NULL) != 0;
}

bool juxu_engine_load_english_dict_mmap(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_english_dict_mmap(to_handle(handle), path, NULL) != 0;
}

bool juxu_engine_load_emoji_table_mmap(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_emoji_table_mmap(to_handle(handle), path, NULL) != 0;
}

bool juxu_engine_load_aux_mmap(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_aux_mmap(to_handle(handle), path, NULL) != 0;
}

void juxu_engine_retain_only_schema_dict(JuxuEngineHandle *handle, uint32_t schema_id)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_retain_only_schema_dict(to_handle(handle), (int32_t)schema_id, NULL);
}

bool juxu_engine_has_active_dict(const JuxuEngineHandle *handle)
{
    if (!handle) return false;
    ensure_init();
    return gs_juxu_engine_has_active_dict(to_handle(handle), NULL) != 0;
}

bool juxu_engine_load_config(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_config(to_handle(handle), path, NULL) != 0;
}

bool juxu_engine_save_config(const JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_save_config(to_handle(handle), path, NULL) != 0;
}

void juxu_engine_set_config_toml(JuxuEngineHandle *handle, const char *toml_str)
{
    if (!handle || !toml_str) return;
    ensure_init();
    gs_juxu_engine_set_config_toml(to_handle(handle), toml_str, NULL);
}

char *juxu_engine_get_config_toml(const JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("");
    ensure_init();
    return dup_cstr(gs_juxu_engine_get_config_toml(to_handle(handle), NULL));
}

void juxu_engine_set_config_json(JuxuEngineHandle *handle, const char *json_str)
{
    if (!handle || !json_str) return;
    ensure_init();
    gs_juxu_engine_set_config_json(to_handle(handle), json_str, NULL);
}

char *juxu_engine_get_config_json(const JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_get_config_json(to_handle(handle), NULL));
}

char *juxu_config_toml_to_json(const char *toml_str)
{
    ensure_init();
    return dup_cstr(gs_juxu_config_toml_to_json(safe_cstr(toml_str), NULL));
}

char *juxu_config_json_to_toml(const char *json_str)
{
    ensure_init();
    return dup_cstr(gs_juxu_config_json_to_toml(safe_cstr(json_str), NULL));
}

bool juxu_engine_load_user_data(JuxuEngineHandle *handle, const char *path)
{
    if (!handle || !path) return false;
    ensure_init();
    return gs_juxu_engine_load_user_data(to_handle(handle), path, NULL) != 0;
}

bool juxu_engine_import_user_data_tsv(JuxuEngineHandle *handle, const char *tsv_str)
{
    if (!handle || !tsv_str) return false;
    ensure_init();
    return gs_juxu_engine_import_user_data_tsv(to_handle(handle), tsv_str, NULL) != 0;
}

uint64_t juxu_engine_user_data_seq(const JuxuEngineHandle *handle)
{
    if (!handle) return 0;
    ensure_init();
    return (uint64_t)gs_juxu_engine_user_data_seq(to_handle(handle), NULL);
}

char *juxu_engine_export_user_data_tsv(JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("");
    ensure_init();
    return dup_cstr(gs_juxu_engine_export_user_data_tsv(to_handle(handle), NULL));
}

bool juxu_engine_is_user_dirty(const JuxuEngineHandle *handle)
{
    if (!handle) return false;
    ensure_init();
    return gs_juxu_engine_is_user_dirty(to_handle(handle), NULL) != 0;
}

uint32_t juxu_engine_get_schema(const JuxuEngineHandle *handle)
{
    if (!handle) return 0;
    ensure_init();
    return (uint32_t)gs_juxu_engine_get_schema(to_handle(handle), NULL);
}

char *juxu_engine_toggle_ascii_json(JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_toggle_ascii_json(to_handle(handle), NULL));
}

void juxu_engine_set_key_layout(
    JuxuEngineHandle *handle,
    const float *centers_xy_52,
    float origin_x,
    float origin_y,
    float pitch_x,
    float pitch_y)
{
    if (!handle || !centers_xy_52) return;
    ensure_init();
    gs_juxu_engine_set_key_layout(
        to_handle(handle), centers_xy_52,
        (double)origin_x, (double)origin_y, (double)pitch_x, (double)pitch_y, NULL);
}

void juxu_engine_set_t9_layout(
    JuxuEngineHandle *handle,
    const float *centers_xy_16,
    float origin_x,
    float origin_y,
    float pitch_x,
    float pitch_y)
{
    if (!handle || !centers_xy_16) return;
    ensure_init();
    gs_juxu_engine_set_t9_layout(
        to_handle(handle), centers_xy_16,
        (double)origin_x, (double)origin_y, (double)pitch_x, (double)pitch_y, NULL);
}

void juxu_engine_reset_touch_profile(JuxuEngineHandle *handle)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_reset_touch_profile(to_handle(handle), NULL);
}

void juxu_engine_set_touch_profile(
    JuxuEngineHandle *handle,
    const float *offsets_xy_52,
    const uint32_t *counts_26)
{
    if (!handle || !offsets_xy_52 || !counts_26) return;
    ensure_init();
    gs_juxu_engine_set_touch_profile(to_handle(handle), offsets_xy_52, counts_26, NULL);
}

char *juxu_engine_add_user_phrase(JuxuEngineHandle *handle, const char *phrase)
{
    if (!handle || !phrase) return dup_cstr("");
    ensure_init();
    return dup_cstr(gs_juxu_engine_add_user_phrase(to_handle(handle), phrase, NULL));
}

bool juxu_engine_remove_user_phrase(JuxuEngineHandle *handle, const char *phrase)
{
    if (!handle || !phrase) return false;
    ensure_init();
    return gs_juxu_engine_remove_user_phrase(to_handle(handle), phrase, NULL) != 0;
}

char *juxu_engine_list_user_phrases_json(const JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("[]");
    ensure_init();
    return dup_cstr(gs_juxu_engine_list_user_phrases_json(to_handle(handle), NULL));
}

void juxu_engine_clear(JuxuEngineHandle *handle)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_clear(to_handle(handle), NULL);
}

void juxu_engine_trim_memory(JuxuEngineHandle *handle)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_trim_memory(to_handle(handle), NULL);
}

void juxu_engine_abandon(JuxuEngineHandle *handle, uint64_t timestamp_ms)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_abandon(to_handle(handle), (int64_t)timestamp_ms, NULL);
}

void juxu_engine_notify_post_commit_backspace(JuxuEngineHandle *handle, uint64_t timestamp_ms)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_notify_post_commit_backspace(to_handle(handle), (int64_t)timestamp_ms, NULL);
}

char *juxu_engine_commit_pending_json(JuxuEngineHandle *handle, uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_commit_pending_json(to_handle(handle), (int64_t)timestamp_ms, NULL));
}

void juxu_engine_reset_quote_state(JuxuEngineHandle *handle)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_reset_quote_state(to_handle(handle), NULL);
}

char *juxu_engine_handle_key_json(
    JuxuEngineHandle *handle,
    uint16_t keycode,
    uint32_t unicode_scalar,
    bool has_cmd_or_ctrl,
    uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_handle_key_json(
        to_handle(handle), (int32_t)keycode, (int32_t)unicode_scalar,
        has_cmd_or_ctrl ? 1 : 0, (int64_t)timestamp_ms, NULL));
}

char *juxu_engine_push_touch_json(
    JuxuEngineHandle *handle,
    uint8_t reported_ascii,
    float x,
    float y,
    bool is_normalized,
    uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_push_touch_json(
        to_handle(handle), (int32_t)reported_ascii,
        (double)x, (double)y, is_normalized ? 1 : 0, (int64_t)timestamp_ms, NULL));
}

char *juxu_engine_push_t9_touch_json(
    JuxuEngineHandle *handle,
    uint8_t reported_digit,
    float x,
    float y,
    bool is_normalized,
    uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_push_t9_touch_json(
        to_handle(handle), (int32_t)reported_digit,
        (double)x, (double)y, is_normalized ? 1 : 0, (int64_t)timestamp_ms, NULL));
}

char *juxu_engine_lock_t9_syllable_json(JuxuEngineHandle *handle, const char *syllable_utf8)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_lock_t9_syllable_json(to_handle(handle), safe_cstr(syllable_utf8), NULL));
}

char *juxu_engine_select_candidate_json(JuxuEngineHandle *handle, uint32_t page_rel_index, uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_select_candidate_json(
        to_handle(handle), (int32_t)page_rel_index, (int64_t)timestamp_ms, NULL));
}

char *juxu_engine_select_abs_candidate_json(JuxuEngineHandle *handle, uint32_t abs_index, uint64_t timestamp_ms)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_select_abs_candidate_json(
        to_handle(handle), (int32_t)abs_index, (int64_t)timestamp_ms, NULL));
}

char *juxu_engine_all_candidates_json(const JuxuEngineHandle *handle, uint32_t max_count)
{
    if (!handle) return dup_cstr("[]");
    ensure_init();
    return dup_cstr(gs_juxu_engine_all_candidates_json(to_handle(handle), (int32_t)max_count, NULL));
}

char *juxu_engine_touch_profile_json(const JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("{\"keys\":[]}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_touch_profile_json(to_handle(handle), NULL));
}

char *juxu_engine_page_turn_json(JuxuEngineHandle *handle, int32_t delta)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_page_turn_json(to_handle(handle), delta, NULL));
}

char *juxu_engine_state_json(const JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("{}");
    ensure_init();
    return dup_cstr(gs_juxu_engine_state_json(to_handle(handle), NULL));
}

void juxu_engine_set_context(JuxuEngineHandle *handle, const char *context_utf8)
{
    if (!handle) return;
    ensure_init();
    gs_juxu_engine_set_context(to_handle(handle), safe_cstr(context_utf8), NULL);
}

void juxu_engine_accept_prediction(JuxuEngineHandle *handle, const char *text_utf8, uint64_t timestamp_ms)
{
    if (!handle || !text_utf8) return;
    ensure_init();
    gs_juxu_engine_accept_prediction(to_handle(handle), text_utf8, (int64_t)timestamp_ms, NULL);
}

char *juxu_engine_predict_next_json(const JuxuEngineHandle *handle, uint32_t max_count)
{
    if (!handle) return dup_cstr("[]");
    ensure_init();
    return dup_cstr(gs_juxu_engine_predict_next_json(to_handle(handle), (int32_t)max_count, NULL));
}

char *juxu_engine_drain_eval_log_jsonl(JuxuEngineHandle *handle)
{
    if (!handle) return dup_cstr("");
    ensure_init();
    return dup_cstr(gs_juxu_engine_drain_eval_log_jsonl(to_handle(handle), NULL));
}
