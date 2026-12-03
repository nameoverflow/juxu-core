SIDRA      ?= $(HOME)/.sidra/bin/sidra
SIDRA_LIB  ?= $(HOME)/.sidra/lib
XCODE_DEV   ?= /Applications/Xcode.app/Contents/Developer
BUILD_DIR   := build
CC          ?= cc
CFLAGS_MAC  := -O3 -march=armv8.2-a+dotprod -target arm64-apple-macosx14.0 -Iinclude -Wall -Wextra
CFLAGS_IOS  := -O3 -march=armv8.2-a+dotprod -target arm64-apple-ios16.0 -Iinclude -Wall -Wextra
CFLAGS_SIM  := -O3 -march=armv8.2-a+dotprod -target arm64-apple-ios16.0-simulator -Iinclude -Wall -Wextra

EXPORTS := \
	--export sdr_juxu_engine_new \
	--export sdr_juxu_engine_free \
	--export sdr_juxu_engine_load_dict_mmap \
	--export sdr_juxu_engine_load_pinyin_dict_mmap \
	--export sdr_juxu_engine_load_english_dict_mmap \
	--export sdr_juxu_engine_load_emoji_table_mmap \
	--export sdr_juxu_engine_load_aux_mmap \
	--export sdr_juxu_engine_retain_only_schema_dict \
	--export sdr_juxu_engine_has_active_dict \
	--export sdr_juxu_engine_load_config \
	--export sdr_juxu_engine_save_config \
	--export sdr_juxu_engine_set_config_toml \
	--export sdr_juxu_engine_get_config_toml \
	--export sdr_juxu_engine_set_config_json \
	--export sdr_juxu_engine_get_config_json \
	--export sdr_juxu_config_toml_to_json \
	--export sdr_juxu_config_json_to_toml \
	--export sdr_juxu_engine_load_user_data \
	--export sdr_juxu_engine_import_user_data_tsv \
	--export sdr_juxu_engine_user_data_seq \
	--export sdr_juxu_engine_export_user_data_tsv \
	--export sdr_juxu_engine_is_user_dirty \
	--export sdr_juxu_engine_get_schema \
	--export sdr_juxu_engine_toggle_ascii_json \
	--export sdr_juxu_engine_set_key_layout \
	--export sdr_juxu_engine_set_t9_layout \
	--export sdr_juxu_engine_reset_touch_profile \
	--export sdr_juxu_engine_set_touch_profile \
	--export sdr_juxu_engine_add_user_phrase \
	--export sdr_juxu_engine_remove_user_phrase \
	--export sdr_juxu_engine_list_user_phrases_json \
	--export sdr_juxu_engine_clear \
	--export sdr_juxu_engine_trim_memory \
	--export sdr_juxu_engine_abandon \
	--export sdr_juxu_engine_notify_post_commit_backspace \
	--export sdr_juxu_engine_commit_pending_json \
	--export sdr_juxu_engine_reset_quote_state \
	--export sdr_juxu_engine_handle_key_json \
	--export sdr_juxu_engine_push_touch_json \
	--export sdr_juxu_engine_push_t9_touch_json \
	--export sdr_juxu_engine_lock_t9_syllable_json \
	--export sdr_juxu_engine_select_candidate_json \
	--export sdr_juxu_engine_select_abs_candidate_json \
	--export sdr_juxu_engine_all_candidates_json \
	--export sdr_juxu_engine_touch_profile_json \
	--export sdr_juxu_engine_page_turn_json \
	--export sdr_juxu_engine_state_json \
	--export sdr_juxu_engine_set_context \
	--export sdr_juxu_engine_accept_prediction \
	--export sdr_juxu_engine_predict_next_json \
	--export sdr_juxu_engine_drain_eval_log_jsonl

.PHONY: all check macos ios ios-sim all-targets test test-sidra clean

all: macos

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

check:
	$(SIDRA) check --src-root src src/juxu_core.sdr
	$(SIDRA) check --src-root src src/main.sdr

macos: $(BUILD_DIR)/libjuxu_core.a

$(BUILD_DIR)/libjuxu_core.a: src/*.sdr csrc/juxu_neon.c csrc/juxu_ffi_shim.c include/juxu_core.h | $(BUILD_DIR)
	$(SIDRA) --src-root src --no-main -c $(EXPORTS) -o $(BUILD_DIR)/juxu_core_mac.o src/main.sdr
	MACOSX_DEPLOYMENT_TARGET=14.0 $(CC) $(CFLAGS_MAC) -c csrc/juxu_neon.c -o $(BUILD_DIR)/juxu_neon_mac.o
	MACOSX_DEPLOYMENT_TARGET=14.0 $(CC) $(CFLAGS_MAC) -c csrc/juxu_ffi_shim.c -o $(BUILD_DIR)/juxu_ffi_shim_mac.o
	libtool -static -o $(BUILD_DIR)/libjuxu_core.a \
		$(BUILD_DIR)/juxu_core_mac.o \
		$(BUILD_DIR)/juxu_neon_mac.o \
		$(BUILD_DIR)/juxu_ffi_shim_mac.o \
		$(SIDRA_LIB)/libsidra_runtime.a

ios: $(BUILD_DIR)/libjuxu_core_ios.a

$(BUILD_DIR)/libjuxu_core_ios.a: src/*.sdr csrc/juxu_neon.c csrc/juxu_ffi_shim.c include/juxu_core.h | $(BUILD_DIR)
	$(SIDRA) --target ios --src-root src --no-main -c $(EXPORTS) -o $(BUILD_DIR)/juxu_core_ios.o src/main.sdr
	DEVELOPER_DIR=$(XCODE_DEV) IPHONEOS_DEPLOYMENT_TARGET=16.0 xcrun --sdk iphoneos clang $(CFLAGS_IOS) -c csrc/juxu_neon.c -o $(BUILD_DIR)/juxu_neon_ios.o
	DEVELOPER_DIR=$(XCODE_DEV) IPHONEOS_DEPLOYMENT_TARGET=16.0 xcrun --sdk iphoneos clang $(CFLAGS_IOS) -c csrc/juxu_ffi_shim.c -o $(BUILD_DIR)/juxu_ffi_shim_ios.o
	libtool -static -o $(BUILD_DIR)/libjuxu_core_ios.a \
		$(BUILD_DIR)/juxu_core_ios.o \
		$(BUILD_DIR)/juxu_neon_ios.o \
		$(BUILD_DIR)/juxu_ffi_shim_ios.o \
		$(SIDRA_LIB)/libsidra_runtime_ios.a

ios-sim: $(BUILD_DIR)/libjuxu_core_ios_sim.a

$(BUILD_DIR)/libjuxu_core_ios_sim.a: src/*.sdr csrc/juxu_neon.c csrc/juxu_ffi_shim.c include/juxu_core.h | $(BUILD_DIR)
	$(SIDRA) --target ios-sim --src-root src --no-main -c $(EXPORTS) -o $(BUILD_DIR)/juxu_core_sim.o src/main.sdr
	DEVELOPER_DIR=$(XCODE_DEV) IPHONEOS_DEPLOYMENT_TARGET=16.0 xcrun --sdk iphonesimulator clang $(CFLAGS_SIM) -c csrc/juxu_neon.c -o $(BUILD_DIR)/juxu_neon_sim.o
	DEVELOPER_DIR=$(XCODE_DEV) IPHONEOS_DEPLOYMENT_TARGET=16.0 xcrun --sdk iphonesimulator clang $(CFLAGS_SIM) -c csrc/juxu_ffi_shim.c -o $(BUILD_DIR)/juxu_ffi_shim_sim.o
	libtool -static -o $(BUILD_DIR)/libjuxu_core_ios_sim.a \
		$(BUILD_DIR)/juxu_core_sim.o \
		$(BUILD_DIR)/juxu_neon_sim.o \
		$(BUILD_DIR)/juxu_ffi_shim_sim.o \
		$(SIDRA_LIB)/libsidra_runtime_ios_sim.a

all-targets: macos ios ios-sim

test: macos test-sidra
	MACOSX_DEPLOYMENT_TARGET=14.0 $(CC) -O2 -target arm64-apple-macosx14.0 -Iinclude tests/parity_test.c $(BUILD_DIR)/libjuxu_core.a -lm -pthread -o $(BUILD_DIR)/parity_test
	$(BUILD_DIR)/parity_test

test-sidra: | $(BUILD_DIR)
	$(SIDRA) --src-root src -c -o $(BUILD_DIR)/sidra_api_test.o tests/sidra_api_test.sdr
	MACOSX_DEPLOYMENT_TARGET=14.0 $(CC) $(CFLAGS_MAC) -c csrc/juxu_neon.c -o $(BUILD_DIR)/juxu_neon_mac.o
	MACOSX_DEPLOYMENT_TARGET=14.0 $(CC) -O2 -target arm64-apple-macosx14.0 $(BUILD_DIR)/sidra_api_test.o $(BUILD_DIR)/juxu_neon_mac.o $(SIDRA_LIB)/libsidra_runtime.a -lm -pthread -o $(BUILD_DIR)/sidra_api_test
	$(BUILD_DIR)/sidra_api_test

clean:
	rm -rf $(BUILD_DIR)
