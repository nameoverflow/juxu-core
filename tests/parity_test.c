#include "juxu_core.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void extract_first_cand(const char *json, char *out, size_t cap)
{
    out[0] = '\0';
    const char *cands = strstr(json, "\"candidates\":[");
    if (!cands) return;
    const char *txt = strstr(cands, "\"text\":\"");
    if (!txt) return;
    txt += 8;
    size_t i = 0;
    while (txt[i] && txt[i] != '"' && i + 1 < cap) {
        out[i] = txt[i];
        i++;
    }
    out[i] = '\0';
}

static void extract_str_field(const char *json, const char *key, char *out, size_t cap)
{
    out[0] = '\0';
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return;
    p += strlen(pat);
    size_t i = 0;
    while (p[i] && p[i] != '"' && i + 1 < cap) {
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
}

static char *type_ascii(JuxuEngineHandle *eng, const char *keys, uint64_t *ts)
{
    char *last = NULL;
    for (size_t i = 0; keys[i]; i++) {
        if (last) juxu_string_free(last);
        *ts += 80;
        last = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)keys[i], false, *ts);
    }
    return last ? last : juxu_engine_state_json(eng);
}

int main(int argc, char **argv)
{
    const char *dict_dir = (argc > 1) ? argv[1] : "/Users/nomofu/code/juxu/Resources/Dicts";
    char path[512];
    uint64_t ts = 1000000;

    /* 1. Config TOML <-> JSON roundtrip */
    char *cfg_json = juxu_config_toml_to_json("[general]\nschema = \"pinyin\"\npage_size = 7\n");
    assert(strstr(cfg_json, "\"pageSize\":7") != NULL);
    char *cfg_toml = juxu_config_json_to_toml(cfg_json);
    assert(strstr(cfg_toml, "pinyin") != NULL);
    printf("[config] roundtrip OK (json_len=%zu)\n", strlen(cfg_json));
    juxu_string_free(cfg_json);
    juxu_string_free(cfg_toml);

    /* 2. Create engine & load ALL real mmap dictionaries */
    JuxuEngineHandle *eng = juxu_engine_new();
    assert(eng != NULL);

    snprintf(path, sizeof(path), "%s/wubi86.wbdict", dict_dir);
    assert(juxu_engine_load_dict_mmap(eng, 86, path));
    snprintf(path, sizeof(path), "%s/xiaohe.wbdict", dict_dir);
    assert(juxu_engine_load_dict_mmap(eng, 10, path));
    snprintf(path, sizeof(path), "%s/cangjie5.wbdict", dict_dir);
    assert(juxu_engine_load_dict_mmap(eng, 31, path));
    snprintf(path, sizeof(path), "%s/pinyin.pydict", dict_dir);
    assert(juxu_engine_load_pinyin_dict_mmap(eng, path));
    snprintf(path, sizeof(path), "%s/english.endict", dict_dir);
    assert(juxu_engine_load_english_dict_mmap(eng, path));
    snprintf(path, sizeof(path), "%s/emoji.tsv", dict_dir);
    assert(juxu_engine_load_emoji_table_mmap(eng, path));
    snprintf(path, sizeof(path), "%s/wubi_aux.wbaux", dict_dir);
    assert(juxu_engine_load_aux_mmap(eng, path));
    assert(juxu_engine_has_active_dict(eng));
    printf("[dicts] all 7 real mmap dicts loaded OK\n");

    char top1[128], preedit[128], commit[128];

    /* 3. Wubi86 exact lookup */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"86\"\n[typing]\nspaceless = false\nfourth_code_auto_commit = false\n");
    printf("[wubi86] schema=%u\n", juxu_engine_get_schema(eng));
    char *r = type_ascii(eng, "q", &ts);
    extract_first_cand(r, top1, sizeof(top1));
    printf("[wubi86] q -> %s\n", top1);
    juxu_string_free(r);
    juxu_engine_clear(eng);

    r = type_ascii(eng, "trwu", &ts);
    extract_first_cand(r, top1, sizeof(top1));
    printf("[wubi86] trwu -> %s\n", top1);
    juxu_string_free(r);
    juxu_engine_clear(eng);

    /* 4. Full Pinyin + Micro-RWKV-7 sentence decoding */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"pinyin\"\n");
    printf("[pinyin] schema=%u\n", juxu_engine_get_schema(eng));

    const char *py_cases[] = {
        "nihao",
        "women",
        "shurufa",
        "jintiantianqizhenhao",
        "hello"
    };
    double t0 = now_ms();
    int total_keys = 0;
    for (size_t i = 0; i < sizeof(py_cases) / sizeof(py_cases[0]); i++) {
        juxu_engine_clear(eng);
        r = type_ascii(eng, py_cases[i], &ts);
        total_keys += (int)strlen(py_cases[i]);
        extract_first_cand(r, top1, sizeof(top1));
        extract_str_field(r, "preedit", preedit, sizeof(preedit));
        printf("[pinyin] %s -> top1=%s (preedit=%s)\n", py_cases[i], top1, preedit);
        juxu_string_free(r);
    }
    double dt = now_ms() - t0;
    printf("[perf] %d pinyin+RWKV7 keys in %.2f ms (%.3f ms/key)\n", total_keys, dt, dt / (double)total_keys);

    /* Select candidate 0 & test next-word prediction */
    juxu_engine_clear(eng);
    r = type_ascii(eng, "nihao", &ts);
    juxu_string_free(r);
    r = juxu_engine_select_candidate_json(eng, 0, ts + 50);
    extract_str_field(r, "commitText", commit, sizeof(commit));
    printf("[select] nihao[0] commit=%s\n", commit);
    juxu_string_free(r);

    char *pred = juxu_engine_predict_next_json(eng, 5);
    printf("[predict] after '%s': %s\n", commit, pred);
    juxu_string_free(pred);

    /* 5. Xiaohe Shuangpin */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"xiaohe_sp\"\n");
    printf("[shuangpin] schema=%u\n", juxu_engine_get_schema(eng));
    juxu_engine_clear(eng);
    r = type_ascii(eng, "nihk", &ts);
    extract_first_cand(r, top1, sizeof(top1));
    printf("[shuangpin] nihk -> %s\n", top1);
    juxu_string_free(r);

    /* 6. T9 Pinyin */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"pinyin\"\n[typing]\npinyin_t9_layout = true\n");
    juxu_engine_clear(eng);
    const char *t9_digits = "64426";
    r = NULL;
    for (size_t i = 0; t9_digits[i]; i++) {
        if (r) juxu_string_free(r);
        ts += 80;
        r = juxu_engine_push_t9_touch_json(eng, (uint8_t)t9_digits[i], 0.5f, 0.5f, true, ts);
    }
    extract_first_cand(r, top1, sizeof(top1));
    printf("[t9] 64426 -> %s\n", top1);
    juxu_string_free(r);

    /* 7. User phrases & TSV export/import */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"86\"\n");
    juxu_engine_clear(eng);
    char *code_added = juxu_engine_add_user_phrase(eng, "句序");
    char *phrases_json = juxu_engine_list_user_phrases_json(eng);
    char *tsv = juxu_engine_export_user_data_tsv(eng);
    printf("[user] add='句序' code='%s' dirty=%d seq=%llu tsv_len=%zu\n",
        code_added, juxu_engine_is_user_dirty(eng) ? 1 : 0,
        (unsigned long long)juxu_engine_user_data_seq(eng), strlen(tsv));
    assert(juxu_engine_remove_user_phrase(eng, "句序"));
    juxu_string_free(code_added);
    juxu_string_free(phrases_json);
    juxu_string_free(tsv);

    /* 8. Trim memory, eval log, free */
    char *eval_log = juxu_engine_drain_eval_log_jsonl(eng);
    printf("[eval_log] len=%zu\n", strlen(eval_log));
    juxu_string_free(eval_log);

    juxu_engine_trim_memory(eng);
    juxu_engine_free(eng);
    printf("ALL PARITY CHECKS FINISHED!\n");
    return 0;
}
