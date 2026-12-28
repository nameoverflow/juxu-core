#include "juxu_core.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Sidra runtime & exported entry points */
extern void __sidra_init(void);
extern void rc_set_external_soft_limit(int64_t soft_limit_bytes);

extern int64_t sdr_juxu_engine_new(void *fv);
extern void sdr_juxu_engine_free(int64_t h, void *fv);
extern int32_t sdr_juxu_engine_load_dict_mmap(int64_t h, int32_t schema_id, const char *path, void *fv);
extern int32_t sdr_juxu_engine_load_pinyin_dict_mmap(int64_t h, const char *path, void *fv);
extern int32_t sdr_juxu_engine_load_english_dict_mmap(int64_t h, const char *path, void *fv);
extern int32_t sdr_juxu_engine_load_emoji_table_mmap(int64_t h, const char *path, void *fv);
extern int32_t sdr_juxu_engine_load_aux_mmap(int64_t h, const char *path, void *fv);
extern void sdr_juxu_engine_retain_only_schema_dict(int64_t h, int32_t schema_id, void *fv);
extern int32_t sdr_juxu_engine_has_active_dict(int64_t h, void *fv);
extern int32_t sdr_juxu_engine_load_config(int64_t h, const char *path, void *fv);
extern int32_t sdr_juxu_engine_save_config(int64_t h, const char *path, void *fv);
extern void sdr_juxu_engine_set_config_toml(int64_t h, const char *toml_str, void *fv);
extern const char *sdr_juxu_engine_get_config_toml(int64_t h, void *fv);
extern void sdr_juxu_engine_set_config_json(int64_t h, const char *json_str, void *fv);
extern const char *sdr_juxu_engine_get_config_json(int64_t h, void *fv);
extern const char *sdr_juxu_config_toml_to_json(const char *toml_str, void *fv);
extern const char *sdr_juxu_config_json_to_toml(const char *json_str, void *fv);
extern int32_t sdr_juxu_engine_load_user_data(int64_t h, const char *path, void *fv);
extern int32_t sdr_juxu_engine_import_user_data_tsv(int64_t h, const char *tsv_str, void *fv);
extern int64_t sdr_juxu_engine_user_data_seq(int64_t h, void *fv);
extern const char *sdr_juxu_engine_export_user_data_tsv(int64_t h, void *fv);
extern int32_t sdr_juxu_engine_is_user_dirty(int64_t h, void *fv);
extern int32_t sdr_juxu_engine_get_schema(int64_t h, void *fv);
extern const char *sdr_juxu_engine_toggle_ascii_json(int64_t h, void *fv);
extern void sdr_juxu_engine_set_key_layout(int64_t h, const void *c, double ox, double oy, double px, double py, void *fv);
extern void sdr_juxu_engine_set_t9_layout(int64_t h, const void *c, double ox, double oy, double px, double py, void *fv);
extern void sdr_juxu_engine_reset_touch_profile(int64_t h, void *fv);
extern void sdr_juxu_engine_set_touch_profile(int64_t h, const void *o, const void *c, void *fv);
extern const char *sdr_juxu_engine_add_user_phrase(int64_t h, const char *phrase, void *fv);
extern int32_t sdr_juxu_engine_remove_user_phrase(int64_t h, const char *phrase, void *fv);
extern const char *sdr_juxu_engine_list_user_phrases_json(int64_t h, void *fv);
extern void sdr_juxu_engine_clear(int64_t h, void *fv);
extern void sdr_juxu_engine_trim_memory(int64_t h, void *fv);
extern void sdr_juxu_engine_abandon(int64_t h, int64_t timestamp_ms, void *fv);
extern void sdr_juxu_engine_notify_post_commit_backspace(int64_t h, int64_t timestamp_ms, void *fv);
extern const char *sdr_juxu_engine_commit_pending_json(int64_t h, int64_t timestamp_ms, void *fv);
extern void sdr_juxu_engine_reset_quote_state(int64_t h, void *fv);
extern const char *sdr_juxu_engine_handle_key_json(int64_t h, int32_t kc, int32_t u, int32_t cmd, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_push_touch_json(int64_t h, int32_t ch, double x, double y, int32_t n, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_push_t9_touch_json(int64_t h, int32_t d, double x, double y, int32_t n, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_lock_t9_syllable_json(int64_t h, const char *syl, void *fv);
extern const char *sdr_juxu_engine_select_candidate_json(int64_t h, int32_t idx, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_select_abs_candidate_json(int64_t h, int32_t idx, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_all_candidates_json(int64_t h, int32_t max_c, void *fv);
extern const char *sdr_juxu_engine_touch_profile_json(int64_t h, void *fv);
extern const char *sdr_juxu_engine_page_turn_json(int64_t h, int32_t delta, void *fv);
extern const char *sdr_juxu_engine_state_json(int64_t h, void *fv);
extern void sdr_juxu_engine_set_context(int64_t h, const char *ctx, void *fv);
extern void sdr_juxu_engine_accept_prediction(int64_t h, const char *text, int64_t ts, void *fv);
extern const char *sdr_juxu_engine_predict_next_json(int64_t h, int32_t max_c, void *fv);
extern const char *sdr_juxu_engine_drain_eval_log_jsonl(int64_t h, void *fv);

static pthread_once_t g_juxu_init_once = PTHREAD_ONCE_INIT;

static void juxu_do_init(void) {
    __sidra_init();
    rc_set_external_soft_limit(24u * 1024u * 1024u);
}
static inline void ensure_init(void) { pthread_once(&g_juxu_init_once, juxu_do_init); }
static inline int64_t to_handle(const JuxuEngineHandle *h) { return (int64_t)(uintptr_t)h; }
static inline char *dup_cstr(const char *s) { return strdup(s ? s : ""); }
static inline const char *safe_cstr(const char *s) { return s ? s : ""; }

#define DEF_VOID_0(name) \
    void juxu_engine_##name(JuxuEngineHandle *h) { if (!h) return; ensure_init(); sdr_juxu_engine_##name(to_handle(h), NULL); }
#define DEF_VOID_STR(name) \
    void juxu_engine_##name(JuxuEngineHandle *h, const char *s) { if (!h || !s) return; ensure_init(); sdr_juxu_engine_##name(to_handle(h), s, NULL); }
#define DEF_VOID_TS(name) \
    void juxu_engine_##name(JuxuEngineHandle *h, uint64_t ts) { if (!h) return; ensure_init(); sdr_juxu_engine_##name(to_handle(h), (int64_t)ts, NULL); }
#define DEF_BOOL_STR(htype, name) \
    bool juxu_engine_##name(htype *h, const char *s) { if (!h || !s) return false; ensure_init(); return sdr_juxu_engine_##name(to_handle(h), s, NULL) != 0; }
#define DEF_STR_0(htype, name, fallback) \
    char *juxu_engine_##name(htype *h) { if (!h) return dup_cstr(fallback); ensure_init(); return dup_cstr(sdr_juxu_engine_##name(to_handle(h), NULL)); }

JuxuEngineHandle *juxu_engine_new(void) { ensure_init(); return (JuxuEngineHandle *)(uintptr_t)sdr_juxu_engine_new(NULL); }
void juxu_string_free(char *ptr) { free(ptr); }

DEF_VOID_0(free)
DEF_VOID_0(reset_touch_profile)
DEF_VOID_0(clear)
DEF_VOID_0(trim_memory)
DEF_VOID_0(reset_quote_state)
DEF_VOID_STR(set_config_toml)
DEF_VOID_STR(set_config_json)
DEF_VOID_TS(abandon)
DEF_VOID_TS(notify_post_commit_backspace)

DEF_BOOL_STR(JuxuEngineHandle, load_pinyin_dict_mmap)
DEF_BOOL_STR(JuxuEngineHandle, load_english_dict_mmap)
DEF_BOOL_STR(JuxuEngineHandle, load_emoji_table_mmap)
DEF_BOOL_STR(JuxuEngineHandle, load_aux_mmap)
DEF_BOOL_STR(JuxuEngineHandle, load_config)
DEF_BOOL_STR(const JuxuEngineHandle, save_config)
DEF_BOOL_STR(JuxuEngineHandle, load_user_data)
DEF_BOOL_STR(JuxuEngineHandle, import_user_data_tsv)
DEF_BOOL_STR(JuxuEngineHandle, remove_user_phrase)

DEF_STR_0(const JuxuEngineHandle, get_config_toml, "")
DEF_STR_0(const JuxuEngineHandle, get_config_json, "{}")
DEF_STR_0(JuxuEngineHandle, export_user_data_tsv, "")
DEF_STR_0(JuxuEngineHandle, toggle_ascii_json, "{}")
DEF_STR_0(const JuxuEngineHandle, list_user_phrases_json, "[]")
DEF_STR_0(const JuxuEngineHandle, touch_profile_json, "{\"keys\":[]}")
DEF_STR_0(const JuxuEngineHandle, state_json, "{}")
DEF_STR_0(JuxuEngineHandle, drain_eval_log_jsonl, "")

bool juxu_engine_load_dict_mmap(JuxuEngineHandle *h, uint32_t schema_id, const char *path) {
    if (!h || !path) return false; ensure_init();
    return sdr_juxu_engine_load_dict_mmap(to_handle(h), (int32_t)schema_id, path, NULL) != 0;
}
void juxu_engine_retain_only_schema_dict(JuxuEngineHandle *h, uint32_t schema_id) {
    if (!h) return; ensure_init(); sdr_juxu_engine_retain_only_schema_dict(to_handle(h), (int32_t)schema_id, NULL);
}
bool juxu_engine_has_active_dict(const JuxuEngineHandle *h) {
    if (!h) return false; ensure_init(); return sdr_juxu_engine_has_active_dict(to_handle(h), NULL) != 0;
}
char *juxu_config_toml_to_json(const char *s) { ensure_init(); return dup_cstr(sdr_juxu_config_toml_to_json(safe_cstr(s), NULL)); }
char *juxu_config_json_to_toml(const char *s) { ensure_init(); return dup_cstr(sdr_juxu_config_json_to_toml(safe_cstr(s), NULL)); }
uint64_t juxu_engine_user_data_seq(const JuxuEngineHandle *h) {
    if (!h) return 0; ensure_init(); return (uint64_t)sdr_juxu_engine_user_data_seq(to_handle(h), NULL);
}
bool juxu_engine_is_user_dirty(const JuxuEngineHandle *h) {
    if (!h) return false; ensure_init(); return sdr_juxu_engine_is_user_dirty(to_handle(h), NULL) != 0;
}
uint32_t juxu_engine_get_schema(const JuxuEngineHandle *h) {
    if (!h) return 0; ensure_init(); return (uint32_t)sdr_juxu_engine_get_schema(to_handle(h), NULL);
}
void juxu_engine_set_key_layout(JuxuEngineHandle *h, const float *c, float ox, float oy, float px, float py) {
    if (!h || !c) return; ensure_init(); sdr_juxu_engine_set_key_layout(to_handle(h), c, ox, oy, px, py, NULL);
}
void juxu_engine_set_t9_layout(JuxuEngineHandle *h, const float *c, float ox, float oy, float px, float py) {
    if (!h || !c) return; ensure_init(); sdr_juxu_engine_set_t9_layout(to_handle(h), c, ox, oy, px, py, NULL);
}
void juxu_engine_set_touch_profile(JuxuEngineHandle *h, const float *o, const uint32_t *c) {
    if (!h || !o || !c) return; ensure_init(); sdr_juxu_engine_set_touch_profile(to_handle(h), o, c, NULL);
}
char *juxu_engine_add_user_phrase(JuxuEngineHandle *h, const char *p) {
    if (!h || !p) return dup_cstr(""); ensure_init(); return dup_cstr(sdr_juxu_engine_add_user_phrase(to_handle(h), p, NULL));
}
char *juxu_engine_commit_pending_json(JuxuEngineHandle *h, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init(); return dup_cstr(sdr_juxu_engine_commit_pending_json(to_handle(h), (int64_t)ts, NULL));
}
char *juxu_engine_handle_key_json(JuxuEngineHandle *h, uint16_t kc, uint32_t u, bool cmd, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_handle_key_json(to_handle(h), (int32_t)kc, (int32_t)u, cmd ? 1 : 0, (int64_t)ts, NULL));
}
char *juxu_engine_push_touch_json(JuxuEngineHandle *h, uint8_t ch, float x, float y, bool n, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_push_touch_json(to_handle(h), (int32_t)ch, x, y, n ? 1 : 0, (int64_t)ts, NULL));
}
char *juxu_engine_push_t9_touch_json(JuxuEngineHandle *h, uint8_t d, float x, float y, bool n, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_push_t9_touch_json(to_handle(h), (int32_t)d, x, y, n ? 1 : 0, (int64_t)ts, NULL));
}
char *juxu_engine_lock_t9_syllable_json(JuxuEngineHandle *h, const char *syl) {
    if (!h) return dup_cstr("{}"); ensure_init(); return dup_cstr(sdr_juxu_engine_lock_t9_syllable_json(to_handle(h), safe_cstr(syl), NULL));
}
char *juxu_engine_select_candidate_json(JuxuEngineHandle *h, uint32_t idx, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_select_candidate_json(to_handle(h), (int32_t)idx, (int64_t)ts, NULL));
}
char *juxu_engine_select_abs_candidate_json(JuxuEngineHandle *h, uint32_t idx, uint64_t ts) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_select_abs_candidate_json(to_handle(h), (int32_t)idx, (int64_t)ts, NULL));
}
char *juxu_engine_all_candidates_json(const JuxuEngineHandle *h, uint32_t max_c) {
    if (!h) return dup_cstr("[]"); ensure_init();
    return dup_cstr(sdr_juxu_engine_all_candidates_json(to_handle(h), (int32_t)max_c, NULL));
}
char *juxu_engine_page_turn_json(JuxuEngineHandle *h, int32_t delta) {
    if (!h) return dup_cstr("{}"); ensure_init();
    return dup_cstr(sdr_juxu_engine_page_turn_json(to_handle(h), delta, NULL));
}
void juxu_engine_set_context(JuxuEngineHandle *h, const char *ctx) {
    if (!h) return; ensure_init(); sdr_juxu_engine_set_context(to_handle(h), safe_cstr(ctx), NULL);
}
void juxu_engine_accept_prediction(JuxuEngineHandle *h, const char *text, uint64_t ts) {
    if (!h || !text) return; ensure_init(); sdr_juxu_engine_accept_prediction(to_handle(h), text, (int64_t)ts, NULL);
}
char *juxu_engine_predict_next_json(const JuxuEngineHandle *h, uint32_t max_c) {
    if (!h) return dup_cstr("[]"); ensure_init();
    return dup_cstr(sdr_juxu_engine_predict_next_json(to_handle(h), (int32_t)max_c, NULL));
}
