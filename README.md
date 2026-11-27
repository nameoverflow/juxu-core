# juxu-core

Zero-copy Chinese/English input method engine written in [Geisha](https://github.com/nameoverflow/geisha) (`.gsa`) with ARM64 NEON RWKV-7 neural decoding, exposing **two unified interfaces** backed by a single implementation (`src/juxu_core.gsa`):

1. **Idiomatic Geisha API** (`use juxu_core.{...}`): ADTs (`DictKind`, `KeyEvent`, `TouchEvent`, `T9TouchEvent`, `PageDir`, `InputSchema`), `Result`/`Option`/`Vec`, and zero-JSON `EngineSnapshot`.
2. **C ABI** (`include/juxu_core.h`, `libjuxu_core*.a`): 52 C symbols (`juxu_engine_*`, `juxu_config_*`, `juxu_string_free`) implemented as a thin 1-to-1 adapter (`src/ffi.gsa` + `src/main.gsa` + `csrc/juxu_ffi_shim.c`) over `src/juxu_core.gsa`.

## Architecture

```
Geisha callers  ──▶  src/juxu_core.gsa  (ADTs, Result/Option, EngineSnapshot, JSON serializers)
                           ▲
                           │ 1-to-1 thin adapter (handle unwrapping & C types only)
C / Swift / ObjC ──▶  include/juxu_core.h ─▶ csrc/juxu_ffi_shim.c ─▶ src/main.gsa ─▶ src/ffi.gsa
```

## Geisha Usage

Add `juxu_core` to your `geisha.toml` (only `csrc/juxu_neon.c` is compiled for Geisha consumers):

```geisha
use std.result.{Ok, Err}
use std.vec.{vecGetOr}
use juxu_core.{
    Pinyin, PinyinDict, AuxModel, PageNext, emptyCandidate,
    engineNew, loadDict, setConfigToml, handleKey, keyPressAscii,
    selectCandidate, pageTurn, predictNext,
}

let eng = engineNew();
let _ = loadDict(eng, PinyinDict, "pinyin.bin");
let _ = loadDict(eng, AuxModel, "aux.bin");
setConfigToml(eng, "schema = \"pinyin\"\n");

let snap = handleKey(eng, keyPressAscii(110, intToI64(1000))); // 'n'
let top  = vecGetOr(snap.pageCandidates, 0, emptyCandidate());
```

Inspect the full Geisha API with:

```sh
geisha doc src/juxu_core.gsa
```

## C ABI Build & Test

```sh
make check          # Typecheck both Geisha facade and C FFI entry
make all-targets    # Build macOS, iOS, and iOS Simulator static libraries
make test           # Run both Geisha API test and C parity test
```

## Unified API Mapping (Geisha ↔ C)

| Domain | Geisha (`juxu_core`) | C (`include/juxu_core.h`) |
|---|---|---|
| Lifecycle | `engineNew()` (GC-managed) | `juxu_engine_new()` / `juxu_engine_free()` |
| Dictionaries | `loadDict(eng, DictKind, path)` & `loadSchemaDict` / `loadPinyinDict` / `loadEnglishDict` / `loadEmojiTable` / `loadAux` | `juxu_engine_load_{dict,pinyin_dict,english_dict,emoji_table,aux}_mmap` |
| Config | `getConfig` / `setConfig` / `loadConfig` / `saveConfig` / `{get,set}Config{Toml,Json}` / `tomlToJson` / `jsonToToml` | `juxu_engine_{load,save}_config`, `juxu_engine_{get,set}_config_{toml,json}`, `juxu_config_{toml_to_json,json_to_toml}` |
| Input | `handleKey(eng, KeyEvent)` / `pushTouch(eng, TouchEvent)` / `pushT9Touch(eng, T9TouchEvent)` -> `EngineSnapshot` | `juxu_engine_{handle_key,push_touch,push_t9_touch}_json` -> JSON string |
| Candidates | `selectCandidate` / `selectAbsCandidate` / `pageTurn(eng, PageDir)` / `allCandidates` / `state` | `juxu_engine_{select_candidate,select_abs_candidate,page_turn,all_candidates,state}_json` |
| Prediction & User | `setContext` / `acceptPrediction` / `predictNext` / `addUserPhrase` / `removeUserPhrase` / `listUserPhrases` | `juxu_engine_{set_context,accept_prediction,predict_next_json,add_user_phrase,remove_user_phrase,list_user_phrases_json}` |
