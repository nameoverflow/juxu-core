#include "juxu_core.h"

#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}

static double phys_footprint_mb(void)
{
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (double)info.phys_footprint / (1024.0 * 1024.0);
    }
    return 0.0;
}

static int cmp_double(const void *a, const void *b)
{
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : (da > db ? 1 : 0);
}

static void report_stats(const char *label, double *samples, int n)
{
    qsort(samples, (size_t)n, sizeof(double), cmp_double);
    double sum = 0.0;
    for (int i = 0; i < n; i++) sum += samples[i];
    double mean = sum / (double)n;
    double p50 = samples[n / 2];
    double p95 = samples[(n * 95) / 100];
    double p99 = samples[(n * 99) / 100];
    double maxv = samples[n - 1];
    printf("%-24s n=%-4d mean=%7.1f us  p50=%7.1f us  p95=%7.1f us  p99=%7.1f us  max=%7.1f us\n",
        label, n, mean, p50, p95, p99, maxv);
}

int main(int argc, char **argv)
{
    const char *dict_dir = "/Users/nomofu/code/juxu/Resources/Dicts";
    int profile_mode = (argc > 1 && strcmp(argv[1], "--profile") == 0);
    char path[512];
    uint64_t ts = 1000000;

    double mem0 = phys_footprint_mb();
    JuxuEngineHandle *eng = juxu_engine_new();

    snprintf(path, sizeof(path), "%s/wubi86.wbdict", dict_dir);
    juxu_engine_load_dict_mmap(eng, 86, path);
    snprintf(path, sizeof(path), "%s/pinyin.pydict", dict_dir);
    juxu_engine_load_pinyin_dict_mmap(eng, path);
    snprintf(path, sizeof(path), "%s/english.endict", dict_dir);
    juxu_engine_load_english_dict_mmap(eng, path);
    snprintf(path, sizeof(path), "%s/emoji.tsv", dict_dir);
    juxu_engine_load_emoji_table_mmap(eng, path);
    snprintf(path, sizeof(path), "%s/wubi_aux.wbaux", dict_dir);
    juxu_engine_load_aux_mmap(eng, path);

    double mem_loaded = phys_footprint_mb();

    const char *py_sents[] = {
        "nihao",
        "womenyiqiqukandianying",
        "jintiantianqizhenhao",
        "zhegeshurufazhenhaoyong",
        "shurufaneihe",
        "hello"
    };
    const int n_py_sents = (int)(sizeof(py_sents) / sizeof(py_sents[0]));

    if (profile_mode) {
        juxu_engine_set_config_toml(eng, "[general]\nschema = \"pinyin\"\n");
        for (int iter = 0; iter < 15; iter++) {
            for (int s = 0; s < n_py_sents; s++) {
                juxu_engine_clear(eng);
                const char *keys = py_sents[s];
                for (size_t i = 0; keys[i]; i++) {
                    ts += 60;
                    char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)keys[i], false, ts);
                    juxu_string_free(r);
                }
            }
        }
        juxu_engine_free(eng);
        return 0;
    }

    double samples[4096];

    /* 1. Wubi86 fixed-code (no spaceless) */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"86\"\n[typing]\nspaceless = false\nfourth_code_auto_commit = false\n");
    const char *wb_codes[] = { "q", "w", "trwu", "lwgl", "ifcy", "lgyi", "swfh", "qujq" };
    const int n_wb = (int)(sizeof(wb_codes) / sizeof(wb_codes[0]));
    /* Warmup */
    for (int i = 0; i < n_wb; i++) {
        juxu_engine_clear(eng);
        for (size_t j = 0; wb_codes[i][j]; j++) {
            ts += 60;
            char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)wb_codes[i][j], false, ts);
            juxu_string_free(r);
        }
    }
    int cnt = 0;
    for (int iter = 0; iter < 30; iter++) {
        for (int i = 0; i < n_wb; i++) {
            juxu_engine_clear(eng);
            for (size_t j = 0; wb_codes[i][j]; j++) {
                ts += 60;
                double t0 = now_us();
                char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)wb_codes[i][j], false, ts);
                double t1 = now_us();
                juxu_string_free(r);
                if (cnt < 4096) samples[cnt++] = t1 - t0;
            }
        }
    }
    report_stats("wubi86_fixed", samples, cnt);

    /* 2. Wubi86 spaceless + RWKV-7 */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"86\"\n[typing]\nspaceless = true\n");
    const char *wb_sl[] = { "trwulwgl", "qtrwuifcy", "lgyiswfh" };
    cnt = 0;
    for (int iter = 0; iter < 6; iter++) {
        for (int i = 0; i < 3; i++) {
            juxu_engine_clear(eng);
            for (size_t j = 0; wb_sl[i][j]; j++) {
                ts += 60;
                double t0 = now_us();
                char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)wb_sl[i][j], false, ts);
                double t1 = now_us();
                juxu_string_free(r);
                if (cnt < 4096) samples[cnt++] = t1 - t0;
            }
        }
    }
    report_stats("wubi86_spaceless_rwkv", samples, cnt);

    /* 3. Full Pinyin + Micro-RWKV-7 (warm) */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"pinyin\"\n");
    /* Warmup */
    juxu_engine_clear(eng);
    for (size_t i = 0; py_sents[0][i]; i++) {
        ts += 60;
        char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)py_sents[0][i], false, ts);
        juxu_string_free(r);
    }
    cnt = 0;
    for (int iter = 0; iter < 3; iter++) {
        for (int s = 0; s < n_py_sents; s++) {
            juxu_engine_clear(eng);
            const char *keys = py_sents[s];
            for (size_t i = 0; keys[i]; i++) {
                ts += 60;
                double t0 = now_us();
                char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)keys[i], false, ts);
                double t1 = now_us();
                juxu_string_free(r);
                if (cnt < 4096) samples[cnt++] = t1 - t0;
            }
        }
    }
    report_stats("pinyin_rwkv_warm", samples, cnt);

    /* 4. Xiaohe Shuangpin + RWKV-7 */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"xiaohe_sp\"\n");
    const char *sp_sents[] = { "nihk", "womf", "jmtmtmqiznhk" };
    cnt = 0;
    for (int iter = 0; iter < 5; iter++) {
        for (int s = 0; s < 3; s++) {
            juxu_engine_clear(eng);
            const char *keys = sp_sents[s];
            for (size_t i = 0; keys[i]; i++) {
                ts += 60;
                double t0 = now_us();
                char *r = juxu_engine_handle_key_json(eng, 0, (uint32_t)(unsigned char)keys[i], false, ts);
                double t1 = now_us();
                juxu_string_free(r);
                if (cnt < 4096) samples[cnt++] = t1 - t0;
            }
        }
    }
    report_stats("shuangpin_rwkv", samples, cnt);

    /* 5. Next-word prediction */
    juxu_engine_set_config_toml(eng, "[general]\nschema = \"pinyin\"\n");
    juxu_engine_set_context(eng, "今天天气");
    cnt = 0;
    for (int iter = 0; iter < 40; iter++) {
        double t0 = now_us();
        char *r = juxu_engine_predict_next_json(eng, 8);
        double t1 = now_us();
        juxu_string_free(r);
        samples[cnt++] = t1 - t0;
    }
    report_stats("predict_next", samples, cnt);

    double mem_peak = phys_footprint_mb();
    juxu_engine_trim_memory(eng);
    double mem_trimmed = phys_footprint_mb();
    printf("phys_footprint: init=%.2f MB  loaded=%.2f MB  after_bench=%.2f MB  after_trim=%.2f MB\n",
        mem0, mem_loaded, mem_peak, mem_trimmed);

    juxu_engine_free(eng);
    return 0;
}
