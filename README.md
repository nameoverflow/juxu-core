# juxu-core

Zero-copy Chinese/English input method engine written in [Geisha](https://github.com/nameoverflow/geisha) (`.gsa`) with ARM64 NEON RWKV-7 neural decoding, exposing **two unified interfaces** backed by a single implementation (`src/juxu_core.gsa`):

1. **Idiomatic Geisha API** (`use juxu_core.{...}`):
   - Unified algebraic state transition: `step(eng, ev: InputEvent): EngineSnapshot`
   - Typed ADTs with `: Eq` deriving: `InputEvent`, `KeyInput`, `SpecialKey`, `DictKind`, `ConfigFormat`, `PageDir`, `CandidateBadge`, `JuxuError`
   - Composable `Result _ JuxuError` (`?` operator) & zero-JSON `EngineSnapshot`
2. **C ABI** (`include/juxu_core.h`, `libjuxu_core*.a`):
   - 52 C symbols (`juxu_engine_*`, `juxu_config_*`, `juxu_string_free`) implemented as a thin adapter (`src/ffi.gsa` -> `src/juxu_core.gsa`)

## Architecture

```
Geisha callers   ──▶  src/juxu_core.gsa  (InputEvent + step, DictKind, ConfigFormat, JuxuError, Eq)
                            ▲
                            │ thin adapter (GC handle unwrapping, Ptr marshaling, JSON wire format)
C / Swift / ObjC ──▶  include/juxu_core.h ─▶ csrc/juxu_ffi_shim.c ─▶ src/main.gsa ─▶ src/ffi.gsa
```

## Geisha Usage

Add `juxu_core` to your `geisha.toml` (only `csrc/juxu_neon.c` is compiled for Geisha consumers):

```geisha
use std.result.{Result, Ok}
use std.vec.{vecGetOr}
use juxu_core.{
    JuxuEngine, JuxuError, Pinyin, PinyinDict, AuxModel, Toml,
    SelectPage, TurnPage, PageNext, emptyCandidate,
    engineNew, loadDict, applyConfig, typeAscii, step, snapCommitText,
}

def setup(eng: JuxuEngine): Result Void JuxuError = {
    loadDict(eng, PinyinDict, "pinyin.pydict")?;
    loadDict(eng, AuxModel, "wubi_aux.wbaux")?;
    applyConfig(eng, Toml, "[general]\nschema = \"pinyin\"\n");
    Ok(())
}

let eng = engineNew();
let _ = setup(eng);
let snap = typeAscii(eng, "nihao", intToI64(1000), intToI64(50));
let top  = vecGetOr(snap.pageCandidates, 0, emptyCandidate());
let out  = step(eng, SelectPage { index: 0, atMs: intToI64(2000) });
printLn(snapCommitText(out)); // "你好"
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
| Dictionaries | `loadDict(eng, DictKind, path): Result Void JuxuError` | `juxu_engine_load_{dict,pinyin_dict,english_dict,emoji_table,aux}_mmap` |
| Config | `getConfig` / `setConfig` / `loadConfig` / `saveConfig` / `applyConfig(eng, ConfigFormat, raw)` / `exportConfig` / `convertConfig` | `juxu_engine_{load,save}_config`, `juxu_engine_{get,set}_config_{toml,json}`, `juxu_config_{toml_to_json,json_to_toml}` |
| State Transitions | `step(eng, InputEvent)` / `stepAll` / `typeAscii` -> `EngineSnapshot` | `juxu_engine_{handle_key,push_touch,push_t9_touch,lock_t9_syllable,select_candidate,select_abs_candidate,page_turn,toggle_ascii,commit_pending}_json` |
| Inspection & Prediction | `state` / `allCandidates` / `setContext` / `acceptPrediction` / `predictNext` / `listUserPhrases` | `juxu_engine_{state,all_candidates,predict_next,list_user_phrases}_json`, `juxu_engine_{set_context,accept_prediction}` |
