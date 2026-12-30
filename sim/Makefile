# No libraries. `make` and a C++17 compiler is the whole requirement, which is
# what keeps the iteration loop fast enough to actually do art in.
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

BIN = umbravox
SRC = ../ui/oui.cpp main_sim.cpp ../ui/palette.cpp ../ui/canvas.cpp ../ui/gnss.cpp ../ui/nav.cpp ../ui/screen_codex.cpp ../ui/screen_attune.cpp ../ui/screen_detail.cpp ../ui/screen_mesh.cpp ../ui/screen_domain.cpp ../ui/screen_omens.cpp ../ui/screen_echoes.cpp ../ui/screen_grimoire.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp ../ui/demo.cpp ../ui/font5x7.cpp ../ui/runes.cpp ../ui/screen_scan.cpp ../ui/seal.cpp ../ui/muffinseal.cpp ../ui/motif.cpp ../ui/themepack.cpp ../ui/sweep.cpp ../ui/screen_aspect.cpp ../ui/screen_files.cpp ../ui/files.cpp ../ui/prevstate.cpp ../ui/framediff.cpp ../ui/draw.cpp ../ui/portrait_chrome.cpp ../ui/portrait_scan.cpp ../ui/portrait_screens.cpp ../ui/themelayout.cpp ../ui/fontpack.cpp ../ui/artpack.cpp ../ui/packassets.cpp
# nav.cpp reaches every screen, and the screens share chrome and name tables,
# so this links the same sources as the simulator (minus its main) rather than
# a hand-picked subset that breaks each time a screen grows a dependency.
SRC_NOMAIN = $(filter-out main_sim.cpp,$(SRC))
# Every ui/v2 translation unit (the designer wasm build links these too: tools/build-designer-wasm.sh).
V2_SRC := $(sort $(wildcard ../ui/v2/*.cpp))

# Every ui header, found rather than listed. The hand-written list silently
# omitted nav.h, layout.h, signatures.h and wifi_auth.h, so editing any of
# them left umbravox stale -- and a stale binary makes `regress` pass while
# testing code that no longer exists. Later tasks add headers here; a wildcard
# cannot forget them.
HDR = $(wildcard ../ui/*.h) png_writer.h

$(BIN): $(SRC) $(HDR) packload.h
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) -lm

# Host reference for the designer's Waveshare (480x320 engine) preview; web/designer/test/wasm-parity.test.mjs builds and compares it.
ws_preview_png: ws_preview_png.cpp $(SRC_NOMAIN) $(HDR) packload.h
	$(CXX) $(CXXFLAGS) -o $@ ws_preview_png.cpp $(SRC_NOMAIN) -lm

run: $(BIN)
	./$(BIN) umbravox.png

sheet: $(BIN)
	./$(BIN) sheet.png --sheet 6

clean:
	rm -f $(BIN) ws_preview_png v2_goldens v2_areas v2_features $(TESTS) sdcmd_console snd_check bench_draw bench_art bench_alert_fx alert_fx_sheet *.png

# The host tests each carry their own main(), so each links as its own
# binary. They are listed explicitly rather than globbed: a test that stops
# being built is a test that stops failing, and nobody notices.
# palette.cpp reaches themepack.cpp (sanitizeStatus) and muffinseal.cpp
# (muffinEmblem), which reaches motif.cpp (drawEmblem), so any rule linking it links those too.
PAL_DEPS = ../ui/palette.cpp ../ui/themepack.cpp ../ui/muffinseal.cpp ../ui/motif.cpp ../ui/canvas.cpp ../ui/font5x7.cpp ../ui/fontpack.cpp ../ui/artpack.cpp ../ui/packassets.cpp
UI_CORE = ../ui/runes.cpp $(PAL_DEPS)

test_chanplan: test_chanplan.cpp ../device/chanplan.h ../device/mesh.h ../ui/model.h
	$(CXX) $(CXXFLAGS) -I../ui -o $@ test_chanplan.cpp -lm

test_phase: test_phase.cpp ../device/phase.h
	$(CXX) $(CXXFLAGS) -o $@ test_phase.cpp -lm

test_wigle: test_wigle.cpp ../device/wigle.h
	$(CXX) $(CXXFLAGS) -o $@ test_wigle.cpp -lm

test_savehold: test_savehold.cpp ../device/savehold.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_savehold.cpp

test_logging: test_logging.cpp ../device/savehold.h ../device/logging.cpp ../device/logging.h ../device/sdlog.h ../device/csv.h ../device/applog.h ../device/wigle.h ../device/nofixrow.h
	$(CXX) $(CXXFLAGS) -o $@ test_logging.cpp ../device/logging.cpp -lm

test_csv: test_csv.cpp ../device/csv.h ../ui/gnss.cpp ../ui/gnss.h
	$(CXX) $(CXXFLAGS) -o $@ test_csv.cpp ../ui/gnss.cpp -lm

test_gnss: test_gnss.cpp ../ui/gnss.cpp ../ui/gnss.h
	$(CXX) $(CXXFLAGS) -o $@ test_gnss.cpp ../ui/gnss.cpp -lm

test_signatures: test_signatures.cpp ../ui/signatures.cpp ../ui/signatures.h
	$(CXX) $(CXXFLAGS) -o $@ test_signatures.cpp ../ui/signatures.cpp -lm

test_wifi_auth: test_wifi_auth.cpp ../ui/wifi_auth.cpp ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -o $@ test_wifi_auth.cpp ../ui/wifi_auth.cpp -lm

test_mesh: test_mesh.cpp ../device/mesh.h
	$(CXX) $(CXXFLAGS) -o $@ test_mesh.cpp -lm

test_cluster: test_cluster.cpp ../device/balance.h ../device/chanplan.h ../device/phase.h ../device/mesh.h ../ui/model.h
	$(CXX) $(CXXFLAGS) -I../ui -o $@ test_cluster.cpp -lm

test_rehome: test_rehome.cpp ../device/rehome.h
	$(CXX) $(CXXFLAGS) -o $@ test_rehome.cpp -lm

# The BLE advertisement walk parses attacker-controlled lengths, so it runs
# under the address and UB sanitizers: a read past the payload fails the test.
test_ble_ad: test_ble_ad.cpp ../device/ble_ad.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_ble_ad.cpp -lm

# theme.json is read off an SD card anyone can write to: sanitizers, as above.
test_radarclip: test_radarclip.cpp packload.h $(ENGINE_HDR) ../ui/radar_clip.h ../ui/themepack.cpp ../ui/themepack.h ../ui/palette.cpp ../ui/palette.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_radarclip.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_themepack: test_themepack.cpp ../ui/themepack.cpp ../ui/themepack.h ../ui/model.h ../ui/palette.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_themepack.cpp ../ui/themepack.cpp -lm

test_fontpack: test_fontpack.cpp fontfix.h ../ui/fontpack.cpp ../ui/fontpack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_fontpack.cpp ../ui/fontpack.cpp -lm

test_v2_json: test_v2_json.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/json.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_json.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_loader: test_v2_loader.cpp v2_min_fixture.h $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/json.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/themepack.cpp ../ui/themepack.h ../ui/scan_render.h ../ui/scan_alert.h ../ui/signatures.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_loader.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_cases: test_v2_cases.cpp ../ui/v2/theme.h ../ui/v2/assets.h $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/json.h ../ui/v2/limits.h ../ui/v2/data.h ../ui/v2/nav.h $(shell find v2_cases -type f)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_cases.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_builtin: test_v2_builtin.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/builtin.h ../ui/v2/builtin_theme.inc ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/data.h ../ui/v2/nav.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_builtin.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_nav: test_v2_nav.cpp v2_min_fixture.h ../ui/v2/nav.h $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/json.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/data.h ../ui/layout_engine.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_nav.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_draw: test_v2_draw.cpp ../ui/v2/seal_block.h ../ui/seal_present.h v2_settings_fixture.h artfix.h fontfix.h v2_omens_files_fixture.h omens_fixture.h files_fixture.h v2_menu_detail_fixture.h menu_fixture.h detail_fixture.h ../ui/v2/project.h ../ui/project.h ../ui/oui_data.inc ../ui/v2/draw.h $(V2_SRC) ../ui/v2/compose.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_draw.cpp $(V2_SRC) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_v2_scan_draw: test_v2_scan_draw.cpp scan_fixture.h ../ui/v2/scan_blocks.h $(V2_SRC) ../ui/v2/draw.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_scan_draw.cpp $(V2_SRC) $(PAL_DEPS) -lm

test_v2_picker: test_v2_picker.cpp scan_fixture.h ../ui/v2/picker.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/builtin_theme.inc $(ENGINE_HDR) $(PAL_DEPS) ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_picker.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# ui/v2 is integer-only: the ESP32-C5 has no FPU. meter.h is host and wasm only (never compiled into the firmware): its Features are doubles.
v2-nofloat-check:
	@! grep -nE '\b(float|double)\b|<cmath>|math\.h' $(filter-out ../ui/v2/meter.h,$(wildcard ../ui/v2/*.h ../ui/v2/*.cpp))

test_v2_meter: test_v2_meter.cpp ../ui/v2/meter.h ../ui/v2/meter_weights.inc ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/builtin.h ../ui/v2/builtin_theme.inc
	$(CXX) $(CXXFLAGS) -o $@ test_v2_meter.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

v2_goldens: v2_goldens.cpp ../ui/v2/meter.h ../ui/v2/meter_weights.inc ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h
	$(CXX) $(CXXFLAGS) -o $@ v2_goldens.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# Rewrites the checked-in render goldens (make test only checks them). Review the diff: a changed hash is a changed frame.
v2-goldens: v2_goldens
	./v2_goldens > v2_goldens.json

v2-goldens-check: v2_goldens
	./v2_goldens --check v2_goldens.json

test_v2_pixels: test_v2_pixels.cpp fontfix.h ../ui/alert_fx.h ../ui/v2/loop.h ../ui/v2/frame.h engine_pixels.inc ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/builtin.h ../ui/v2/builtin_theme.inc
	$(CXX) $(CXXFLAGS) -o $@ test_v2_pixels.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_view: test_v2_view.cpp artfix.h v2_min_fixture.h ../ui/v2/meter.h ../ui/v2/assets.h ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h v2_mode_samples.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/builtin.h ../ui/v2/builtin_theme.inc $(wildcard ../docs/v2/examples/alert-video/*.json ../docs/v2/examples/alert-video/*/*)
	$(CXX) $(CXXFLAGS) -o $@ test_v2_view.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_assets: test_v2_assets.cpp v2_min_fixture.h artfix.h fontfix.h ../ui/v2/assets.h $(V2_SRC) ../ui/v2/draw.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/artpack.cpp ../ui/artpack.h ../ui/fontpack.cpp ../ui/fontpack.h ../ui/v2/data.h ../ui/v2/nav.h $(ENGINE_HDR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_assets.cpp $(V2_SRC) $(PAL_DEPS) ../ui/themelayout.cpp -lm

V2_FRAME_DEPS = ../ui/v2/seal_block.h ../ui/seal_present.h ../ui/coord_view.h v2_frames.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/v2/compose.h ../ui/v2/draw.h $(V2_SRC) ../ui/v2/assets.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/themelayout.cpp $(PAL_DEPS)
V2_FRAME_SRC = $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS)
# Calibration helper (tools/v2calib.py): the start screen's block areas of a theme folder, through the strict loader.
v2_areas: v2_areas.cpp ../ui/v2/meter.h ../ui/v2/meter_weights.inc ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h ../ui/v2/runner.h ../ui/v2/draw.h ../ui/v2/builtin.h ../ui/v2/theme.h ../ui/v2/limits.h $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) $(ENGINE_HDR) $(wildcard *_fixture.h)
	$(CXX) $(CXXFLAGS) -o $@ v2_areas.cpp $(V2_FRAME_SRC) -lm

v2_features: v2_features.cpp ../ui/v2/meter.h ../ui/v2/meter_weights.inc ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h ../ui/v2/runner.h ../ui/v2/draw.h ../ui/v2/builtin.h ../ui/v2/theme.h ../ui/v2/limits.h $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) $(ENGINE_HDR) $(wildcard *_fixture.h)
	$(CXX) $(CXXFLAGS) -o $@ v2_features.cpp $(V2_FRAME_SRC) -lm

test_v2_example: test_v2_example.cpp $(V2_FRAME_DEPS) $(wildcard ../docs/v2/examples/blocks-demo/*.json ../docs/v2/examples/blocks-demo/*/*.json ../docs/v2/examples/blank/*.json ../docs/v2/examples/blank/*/*.json ../docs/v2/examples/alert-video/*.json ../docs/v2/examples/alert-video/*/*.json ../docs/v2/examples/alert-video/video/*.vid)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_example.cpp $(V2_FRAME_SRC) -lm

# The gallery themes (designer starting points): load, reach, fit, meter, and differ from the built-in and each other.
test_v2_gallery: test_v2_gallery.cpp $(V2_FRAME_DEPS) ../ui/v2/meter.h ../ui/v2/meter_weights.inc ../ui/v2/loop.h ../ui/v2/view.h v2_samples.h ../ui/v2/frame.h ../ui/v2/runner.h ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h ../ui/themelayout.h $(wildcard ../ui/v2/builtin/*.json ../ui/v2/builtin/*/*.json ../docs/v2/examples/slick/*.json ../docs/v2/examples/slick/*/*.json ../docs/v2/examples/cvlt/*.json ../docs/v2/examples/cvlt/*/*.json ../docs/v2/examples/cosmic-muffin/*.json ../docs/v2/examples/cosmic-muffin/*/*.json ../docs/v2/examples/grimoire/*.json ../docs/v2/examples/grimoire/*/*.json ../docs/v2/examples/grimoire/art/*.art ../docs/v2/examples/grimoire/fonts/*.fnt)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_gallery.cpp $(V2_FRAME_SRC) -lm

# Owner previews (not a test): ./v2_png <themeDir> <screenId> <out.png> [--theme N]
v2_png: v2_png.cpp png_writer.h $(V2_FRAME_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ v2_png.cpp $(V2_FRAME_SRC) -lm

test_v2_lists: test_v2_lists.cpp v2_mesh_domain_fixture.h mesh_fixture.h domain_fixture.h codex_fixture.h echoes_fixture.h v2_omens_files_fixture.h omens_fixture.h files_fixture.h ../ui/v2/lists.h $(V2_SRC) ../ui/v2/context.h ../ui/v2/project.h ../ui/v2/draw.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/project.h ../ui/oui_data.inc $(ENGINE_HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_lists.cpp $(V2_SRC) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_v2_list_draw: test_v2_list_draw.cpp v2_min_fixture.h ../ui/v2/loop.h ../ui/v2/frame.h v2_list_fixture.h v2_omens_files_fixture.h omens_fixture.h files_fixture.h codex_fixture.h echoes_fixture.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/compose.h ../ui/v2/gesture.h ../ui/v2/list_blocks.h ../ui/v2/lists.h ../ui/v2/draw.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/context.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/v2/nav.h ../ui/v2/limits.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_list_draw.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_gesture: test_v2_gesture.cpp v2_min_fixture.h v2_list_fixture.h v2_omens_files_fixture.h omens_fixture.h files_fixture.h codex_fixture.h v2_mesh_domain_fixture.h mesh_fixture.h domain_fixture.h ../ui/v2/gesture.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/builtin_theme.inc ../ui/v2/escape.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_gesture.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

v2-builtin-check:
	@python3 -I ../tools/embed_v2_builtin.py --check

test_v2_tryit: test_v2_tryit.cpp ../ui/v2/tryit.h v2_mode_samples.h v2_samples.h v2_frames.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/escape.h ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h ../ui/v2/builtin_theme.inc ../ui/router.h ../ui/input_events.h ../ui/pending_hit.h ../ui/project.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.cpp $(PAL_DEPS) $(wildcard ../docs/v2/examples/blocks-demo/*.json ../docs/v2/examples/blocks-demo/*/*.json ../docs/v2/examples/alert-video/*.json ../docs/v2/examples/alert-video/*/*) ../ui/v2/view.h ../ui/v2/loop.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_tryit.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_v2_runner: test_v2_runner.cpp ../ui/v2/seal_block.h ../ui/seal_present.h ../ui/alert_fx.h v2_min_fixture.h v2_settings_fixture.h ../ui/v2/loop.h v2_list_fixture.h v2_menu_detail_fixture.h ../device/clients.h v2_omens_files_fixture.h omens_fixture.h files_fixture.h ../ui/v2/frame.h ../ui/v2/scan_blocks.h ../ui/v2/picker.h scan_fixture.h menu_fixture.h detail_fixture.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/escape.h ../ui/v2/boot_choice.h ../ui/v2/builtin_theme.inc ../ui/router.h ../ui/input_events.h ../ui/v2/limits.h $(ENGINE_HDR) ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_v2_runner.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_themelayout: test_themelayout.cpp ../ui/themelayout.cpp ../ui/themelayout.h ../ui/layout_engine.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_themelayout.cpp ../ui/themelayout.cpp ../ui/themepack.cpp -lm

test_elog: test_elog.cpp ../device/elog.h
	$(CXX) $(CXXFLAGS) -o $@ test_elog.cpp -lm

test_perflog: test_perflog.cpp ../device/perflog.h
	$(CXX) $(CXXFLAGS) -o $@ test_perflog.cpp -lm

test_palette: test_palette.cpp $(PAL_DEPS) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_palette.cpp $(PAL_DEPS) -lm

test_muffin: test_muffin.cpp $(PAL_DEPS) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_muffin.cpp $(PAL_DEPS) -lm

test_sweep: test_sweep.cpp ../ui/sweep.cpp $(PAL_DEPS) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_sweep.cpp ../ui/sweep.cpp $(PAL_DEPS) -lm

# The append-only WiGLE logger core: cursors, row cap, retry, exact-once
# delivery across failed writes, and the rollover rule. Pure; faked card.
test_applog: test_applog.cpp ../device/applog.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_applog.cpp -lm

test_wiglerow: test_wiglerow.cpp ../device/wiglerow.h ../device/csv.h
	$(CXX) $(CXXFLAGS) -o $@ test_wiglerow.cpp -lm

# The DOMAIN map projection: bounding-box cull, agreement with the old
# per-node projection, the refresh cache, and a host timing of both loops.
test_plotproj: test_plotproj.cpp ../device/plotproj.h
	$(CXX) $(CXXFLAGS) -o $@ test_plotproj.cpp -lm

# The dedup probe cap::insert and the BLE callback run with interrupts off:
# bounded, never overwrites a slot when full, gates the evil-twin pass.
test_dedup: test_dedup.cpp ../device/dedup.h ../device/ap_name.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_dedup.cpp -lm

# Active discovery is forced off while a session records.
test_discoverypolicy: test_discoverypolicy.cpp ../device/discoverypolicy.h
	$(CXX) $(CXXFLAGS) -o $@ test_discoverypolicy.cpp -lm

# When blescan stops and restarts the scan to empty the library's result map.
test_blerecycle: test_blerecycle.cpp ../device/blerecycle.h
	$(CXX) $(CXXFLAGS) -o $@ test_blerecycle.cpp -lm

# Node expiry (wrap-safe, 75 s) and the Core's camp hold after the last node.
test_meshlive: test_meshlive.cpp ../device/meshlive.h
	$(CXX) $(CXXFLAGS) -o $@ test_meshlive.cpp -lm

# The evil-twin pass budget: a token bucket of entry visits, so a beacon flood
# cannot keep interrupts off for the whole table on every fake SSID.
test_twinrule: test_twinrule.cpp ../device/twinrule.h ../device/twinbudget.h ../ui/signatures.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_twinrule.cpp -lm

test_twinbudget: test_twinbudget.cpp ../device/twinbudget.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_twinbudget.cpp -lm

# The GPS bring-up hints: no bytes after 10 s, or bytes that never parse.
test_gpshint: test_gpshint.cpp ../device/gpshint.h
	$(CXX) $(CXXFLAGS) -o $@ test_gpshint.cpp -lm

# AUTO LOG: when the unit may start a session itself on a GPS fix.
test_autolog: test_autolog.cpp ../device/autolog.h
	$(CXX) $(CXXFLAGS) -o $@ test_autolog.cpp -lm

test_enrollwin: test_enrollwin.cpp ../device/enrollwin.h
	$(CXX) $(CXXFLAGS) -o $@ test_enrollwin.cpp -lm

test_idlemode: test_idlemode.cpp ../device/idlemode.h ../ui/model.h ../ui/nav.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_idlemode.cpp $(SRC_NOMAIN) -lm

test_settings: test_settings.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_settings.cpp $(SRC_NOMAIN) -lm

test_motif: test_motif.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_motif.cpp $(SRC_NOMAIN) -lm

# The canvas's runtime geometry (portrait): stride, clip, whole-frame passes.
test_canvas: test_canvas.cpp ../ui/canvas.cpp ../ui/font5x7.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_canvas.cpp ../ui/canvas.cpp ../ui/font5x7.cpp -lm

# Portrait mode: layout, hit zones, placeholder BACK, bounds, the pixel diff,
# landscape parity. Loads the sim packs, so it runs from sim/ like the rest.
test_portrait: test_portrait.cpp packload.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_portrait.cpp $(SRC_NOMAIN) -lm

# The XPT2046's landscape calibration carried to any display rotation.
test_touchmap: test_touchmap.cpp ../device/touchmap.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_touchmap.cpp -lm

test_nav: test_nav.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_nav.cpp $(SRC_NOMAIN) -lm

# Every trig call is routed through an auditing shim (trig_audit.h) so the test
# can assert none is ever handed an argument beyond the FPU-less fast path.
test_contrast: test_contrast.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_contrast.cpp $(SRC_NOMAIN) -lm

test_trig: test_trig.cpp trig_audit.h packload.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -include trig_audit.h -o $@ test_trig.cpp $(SRC_NOMAIN) -lm

# Links the host pack loader; PACKS_DIR is relative to sim/, where make runs it.
test_pack_parity: test_pack_parity.cpp packload.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_pack_parity.cpp $(SRC_NOMAIN) -lm

# FILES: the screen's state machine, its renders, and the list/delete rules
# (device/filescan.h) against the serial SDDEL's policy.
test_files: test_files.cpp ../device/filescan.h ../device/sdcmd.h ../device/sdlog.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ test_files.cpp $(SRC_NOMAIN) -lm

test_footer: test_footer.cpp $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_footer.cpp $(SRC_NOMAIN) -lm

# The serial SD commands (SDPUT/SDDEL/SDRMDIR/REBOOT): the path policy, the
# strict decoders and the upload state machine against a fake card. The
# commands come off a wire anyone can type into: sanitizers, as above.
test_sdcmd: test_sdcmd.cpp fakesd.h ../device/sdcmd.h ../ui/themepack.cpp ../ui/themepack.h sdput_golden.txt
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ test_sdcmd.cpp ../ui/themepack.cpp -lm

# The same Console on stdin/stdout, over the same fake card: the designer's
# Web Serial client (web/designer/test/usbinstall.test.mjs) is run against it.
snd_check: snd_check.cpp ../ui/themepack.cpp ../ui/themepack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ snd_check.cpp ../ui/themepack.cpp -lm

sdcmd_console: sdcmd_console.cpp fakesd.h ../device/sdcmd.h ../ui/themepack.cpp ../ui/themepack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ sdcmd_console.cpp ../ui/themepack.cpp -lm

# --- UI design engine (ws-ui-engine): resolution-independent layout + the
# composited dirty-tile presentation core, asserted against the delivered
# geometry.json oracle. These were previously only buildable via the g++ line
# in each test's header; wiring them here puts the engine lane under `make test`.
# The oracle test is header-only; the render/present/engine tests need the theme
# model + font (PAL_DEPS), same as the other draw tests.
ENGINE_HDR = ../ui/muffin.h ../ui/muffin_packed.inc ../ui/crew_art.h ../ui/domain_range.h ../ui/radar_geometry.h ../ui/layout_engine.h ../ui/scan_render.h ../ui/scan_alert.h ../ui/scan_present.h \
             ../ui/domain_render.h ../ui/domain_present.h \
             ../ui/codex_render.h ../ui/codex_present.h \
             ../ui/menu_render.h ../ui/menu_present.h \
             ../ui/sub_render.h ../ui/mesh_render.h ../ui/mesh_present.h \
             ../ui/omens_render.h ../ui/omens_present.h \
             ../ui/echoes_render.h ../ui/echoes_present.h \
             ../ui/attune_render.h ../ui/attune_present.h ../ui/settings_controls.h \
             ../ui/aspect_render.h ../ui/aspect_present.h ../ui/display_controls.h \
             ../ui/detail_render.h ../ui/detail_present.h \
             ../ui/files_render.h ../ui/files_present.h \
             ../ui/router.h ../ui/project.h ../ui/gnss.h ../ui/model.h

test_layout_override: test_layout_override.cpp ../ui/layout_engine.h ../ui/themelayout.h ../ui/themelayout.cpp oracle_hits.inc
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_layout_override.cpp ../ui/themelayout.cpp ../ui/themepack.cpp -lm

test_engine_pixels: test_engine_pixels.cpp $(wildcard engine_pixels.inc) $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_engine_pixels.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_layout_pack: test_layout_pack.cpp packload.h fontfix.h artfix.h ../ui/themelayout.h ../ui/themelayout.cpp ../ui/layout_engine.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_layout_pack.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_ring_gen: test_ring_gen.cpp ../ui/ring_gen.h ../ui/radar_geometry.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_ring_gen.cpp -lm

test_layout_engine: test_layout_engine.cpp ../ui/layout_engine.h oracle_hits.inc
	$(CXX) $(CXXFLAGS) -o $@ test_layout_engine.cpp -lm

test_scan_present: test_scan_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_scan_present.cpp $(PAL_DEPS) -lm

test_art_draw: test_art_draw.cpp packload.h scan_fixture.h artfix.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/artpack.cpp ../ui/artpack.h ../ui/themelayout.h ../ui/themelayout.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_art_draw.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm
test_artpack: test_artpack.cpp artfix.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/artpack.cpp ../ui/artpack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_artpack.cpp $(PAL_DEPS) -lm

test_packassets: test_packassets.cpp fontfix.h artfix.h ../ui/packassets.h ../ui/packassets.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_packassets.cpp $(PAL_DEPS) -lm

test_style_render: test_style_render.cpp packload.h scan_fixture.h fontfix.h artfix.h $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_style_render.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

# Art draw-time benchmark (not part of `test`): bench_art PACK_DIR, the pack from tools/stress-pack.mjs.
bench_art: bench_art.cpp packload.h scan_fixture.h $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_art.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_screen_style: test_screen_style.cpp packload.h $(wildcard *_fixture.h) fontfix.h artfix.h $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_screen_style.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_text_font: test_text_font.cpp fontfix.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_text_font.cpp $(PAL_DEPS) -lm

test_radar_trig: test_radar_trig.cpp ../ui/hepta_geometry.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_radar_trig.cpp $(PAL_DEPS) -Wl,--wrap=cos,--wrap=sin,--wrap=sincos -lm

test_hepta: test_hepta.cpp ../ui/hepta_geometry.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_hepta.cpp $(PAL_DEPS) -lm

test_scan_render: test_scan_render.cpp scan_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_scan_render.cpp $(PAL_DEPS) -lm

test_scan_engine: test_scan_engine.cpp scan_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_scan_engine.cpp $(PAL_DEPS) -lm

test_domain_present: test_domain_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_domain_present.cpp $(PAL_DEPS) -lm

test_domain_render: test_domain_render.cpp domain_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_domain_render.cpp $(PAL_DEPS) -lm

test_domain_engine: test_domain_engine.cpp domain_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_domain_engine.cpp $(PAL_DEPS) -lm

test_codex_present: test_codex_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_codex_present.cpp $(PAL_DEPS) -lm

test_codex_render: test_codex_render.cpp codex_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_codex_render.cpp $(PAL_DEPS) -lm

test_codex_engine: test_codex_engine.cpp codex_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_codex_engine.cpp $(PAL_DEPS) -lm

test_menu_present: test_menu_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_menu_present.cpp $(PAL_DEPS) -lm

test_menu_render: test_menu_render.cpp menu_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_menu_render.cpp $(PAL_DEPS) -lm

test_menu_engine: test_menu_engine.cpp menu_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_menu_engine.cpp $(PAL_DEPS) -lm

test_mesh_present: test_mesh_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_mesh_present.cpp $(PAL_DEPS) -lm

test_mesh_render: test_mesh_render.cpp mesh_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_mesh_render.cpp $(PAL_DEPS) -lm

test_mesh_engine: test_mesh_engine.cpp mesh_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_mesh_engine.cpp $(PAL_DEPS) -lm

test_omens_present: test_omens_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_omens_present.cpp $(PAL_DEPS) -lm

test_omens_render: test_omens_render.cpp omens_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_omens_render.cpp $(PAL_DEPS) -lm

test_omens_engine: test_omens_engine.cpp omens_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_omens_engine.cpp $(PAL_DEPS) -lm

test_echoes_present: test_echoes_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_echoes_present.cpp $(PAL_DEPS) -lm

test_echoes_render: test_echoes_render.cpp echoes_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_echoes_render.cpp $(PAL_DEPS) -lm

test_echoes_engine: test_echoes_engine.cpp echoes_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_echoes_engine.cpp $(PAL_DEPS) -lm

test_attune_present: test_attune_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_attune_present.cpp $(PAL_DEPS) -lm

test_attune_render: test_attune_render.cpp attune_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_attune_render.cpp $(PAL_DEPS) -lm

test_attune_engine: test_attune_engine.cpp attune_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_attune_engine.cpp $(PAL_DEPS) -lm

test_aspect_present: test_aspect_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_aspect_present.cpp $(PAL_DEPS) -lm

test_aspect_render: test_aspect_render.cpp aspect_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_aspect_render.cpp $(PAL_DEPS) -lm

test_aspect_engine: test_aspect_engine.cpp aspect_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_aspect_engine.cpp $(PAL_DEPS) -lm

test_detail_present: test_detail_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_detail_present.cpp $(PAL_DEPS) -lm

test_detail_render: test_detail_render.cpp detail_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_detail_render.cpp $(PAL_DEPS) -lm

test_detail_engine: test_detail_engine.cpp detail_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_detail_engine.cpp $(PAL_DEPS) -lm

test_files_present: test_files_present.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_files_present.cpp $(PAL_DEPS) -lm

test_files_render: test_files_render.cpp files_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_files_render.cpp $(PAL_DEPS) -lm

test_files_engine: test_files_engine.cpp files_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_files_engine.cpp $(PAL_DEPS) -lm

# The router is pure (Action/payload -> transitions/State), so it needs no theme
# model or font -- it links against layout_engine.h alone.
test_router: test_router.cpp ../ui/router.h ../ui/layout_engine.h
	$(CXX) $(CXXFLAGS) -o $@ test_router.cpp -lm

# The State->Store projections. Needs the theme model + the signature/auth name
# tables (ui/signatures.cpp, ui/wifi_auth.cpp) on top of PAL_DEPS.
test_project: ../ui/oui_data.inc test_project.cpp ../ui/project.h $(ENGINE_HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_project.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_sight_order: test_sight_order.cpp ../device/sight_order.h
	$(CXX) $(CXXFLAGS) -o $@ test_sight_order.cpp

test_ble_bridge: test_ble_bridge.cpp ../device/ble_bridge_protocol.h ../device/ble_bridge_init.h ../device/ble_bridge_auth.h $(HDR) $(SRC_NOMAIN)
	$(CXX) $(CXXFLAGS) -o $@ test_ble_bridge.cpp $(SRC_NOMAIN) -lm

# The @SIGIL lines Rune reads (device/sigil_wire.h). Header-only; sanitizers on.
test_sigil_wire: test_sigil_wire.cpp ../device/sigil_wire.h ../device/vfiles.h ../device/ble_bridge_protocol.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_sigil_wire.cpp

# The handheld's logs as Rune names them (device/vfiles.h). Header-only; sanitizers on.
test_vfiles: test_vfiles.cpp ../device/vfiles.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_vfiles.cpp

# nofix.csv row, header and anchor bytes (device/nofixrow.h). Header-only; sanitizers on.
test_nofixrow: test_nofixrow.cpp ../device/nofixrow.h ../device/csv.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_nofixrow.cpp

# The transport-free Rune session (device/rune_session.h). Header-only; sanitizers on.
test_rune_session: test_rune_session.cpp ../device/rune_session.h ../device/vfiles.h ../device/sigil_wire.h ../device/ble_bridge_protocol.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_rune_session.cpp

# The screenless core's pairing gate: key writes, vetting, repeat pairing (device/ble_bridge_auth.h). Sanitizers on.
test_core_pairing: test_core_pairing.cpp ../device/ble_bridge_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_core_pairing.cpp

# Coordinator screen model: node slots, history, activity (ui/coord_view.h). Header-only; sanitizers on.
test_coord_view: test_coord_view.cpp ../ui/coord_view.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_coord_view.cpp

# Grimoire seal state: flares, rotation, embers (ui/seal_present.h). Header-only; sanitizers on.
test_seal_present: test_seal_present.cpp ../ui/seal_present.h ../ui/coord_view.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_seal_present.cpp

# The Grimoire seal block (ui/v2/seal_block.*): seeking, sigils, slots, strips, clipping, inks, clock wrap, goldens.
# SEAL_PNG_DIR=<dir> ./test_seal_block also writes the golden frames as PNGs. Sanitizers on.
SEAL_DEPS = ../ui/v2/seal_block.h ../ui/seal_present.h ../ui/coord_view.h ../ui/scan_render.h ../ui/v2/theme.h ../ui/v2/draw.h
test_seal_block: test_seal_block.cpp png_writer.h $(SEAL_DEPS) $(V2_SRC) $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_seal_block.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# GRIMOIRE's alert (ui/v2/seance.*): strips, clipping, settled regions, words inside the ring, the spelling. Sanitizers on.
test_seance: test_seance.cpp ../ui/v2/seance.h ../ui/signatures.h ../ui/signatures.cpp $(SEAL_DEPS) $(V2_SRC) $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_seance.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# EM3RITUS's living parts (ui/v2/em3.*): marks, reactions, changed rects equal the full picture, menu, alert, idle. Sanitizers on.
test_em3: test_em3.cpp png_writer.h ../ui/v2/em3.h ../ui/v2/em3_art.inc $(SEAL_DEPS) $(V2_SRC) $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_em3.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# The screenless core's BOOT button: press, long hold, debounce (device/core_button.h). Header-only; sanitizers on.
test_core_button: test_core_button.cpp ../device/core_button.h ../device/ble_bridge_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_core_button.cpp

# The Rune Source's per-session pass over a sighting table (device/rune_cursor.h). Header-only; sanitizers on.
test_rune_cursor: test_rune_cursor.cpp ../device/rune_cursor.h ../device/ble_bridge_protocol.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_rune_cursor.cpp

test_header: test_header.cpp $(HDR) $(PAL_DEPS) ../ui/signatures.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_header.cpp $(PAL_DEPS) ../ui/signatures.cpp -lm

test_poi: test_poi.cpp ../device/poi.cpp ../device/poi.h $(HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_poi.cpp ../device/poi.cpp $(PAL_DEPS) -lm

test_bundled_themes: test_bundled_themes.cpp $(HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_bundled_themes.cpp $(PAL_DEPS) -lm

test_sigil_cluster: test_sigil_cluster.cpp ../device/sigil_cluster.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -I../ui -fsanitize=address,undefined -o $@ test_sigil_cluster.cpp

test_sigil_node: test_sigil_node.cpp ../device/sigil_node.h ../device/sigil_cluster.h ../ui/wifi_auth.h
	$(CXX) $(CXXFLAGS) -I../ui -fsanitize=address,undefined -o $@ test_sigil_node.cpp

test_node_console: test_node_console.cpp ../device/node_console.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_node_console.cpp

test_node_led: test_node_led.cpp ../device/node_led.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_node_led.cpp

test_ap_name: test_ap_name.cpp ../device/ap_name.h ../device/node_queue.h ../device/mesh.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_ap_name.cpp

test_node_queue: test_node_queue.cpp ../device/node_queue.h ../device/mesh.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_node_queue.cpp

TESTS = test_ap_name test_twinrule test_savehold test_em3 test_seance test_sigil_cluster test_sigil_node test_node_console test_node_led test_alert_fx test_v2_cases test_v2_meter test_fontpack test_screen_style test_style_render test_packassets test_art_draw test_artpack test_text_font test_art_switches test_cosmic_clip test_cvlt_clip test_packmedia test_soundpack test_alert_tone test_radarclip test_radar_video test_scan_fx test_alert_takeover test_scan_frame test_meter test_alert_gate test_alert_repeat test_sweep_styles test_theme_art test_scan_layout test_radar_window test_sweep_tail test_mesh_timing_queue test_node_queue test_bundled_themes test_ws28_touch test_clean_radar test_oui_registry test_alert_history test_alert_demo test_storage_paths test_settings_controls test_display_controls test_evidence_csv test_probe_ui test_probe_evidence test_client_ui test_clients test_gpx test_mesh_telemetry test_pcap test_ap_info test_active_discovery test_poi test_header test_ble_bridge test_sigil_wire test_rune_session test_vfiles test_nofixrow test_rune_cursor test_core_button test_core_pairing test_sight_order test_scan_latency test_input_presentation test_frame_mirror test_row_swap test_dma_plan test_canvas test_portrait test_touchmap test_files test_sdcmd test_dedup test_twinbudget test_meshlive test_blerecycle test_discoverypolicy test_applog test_wiglerow test_plotproj test_footer test_chanplan test_gnss test_gpshint test_signatures test_wifi_auth test_settings test_nav test_csv test_wigle test_logging test_mesh test_phase test_cluster test_rehome test_ble_ad test_themepack test_themelayout test_elog test_palette test_muffin test_motif test_sweep test_enrollwin test_autolog test_idlemode test_perflog test_trig test_contrast test_pack_parity test_layout_engine test_layout_override test_engine_pixels test_layout_pack test_ring_gen test_scan_present test_hepta test_radar_trig test_scan_render test_scan_engine test_domain_present test_domain_render test_domain_engine test_codex_present test_codex_render test_codex_engine test_menu_present test_menu_render test_menu_engine test_mesh_present test_mesh_render test_mesh_engine test_omens_present test_omens_render test_omens_engine test_echoes_present test_echoes_render test_echoes_engine test_attune_present test_attune_render test_attune_engine test_aspect_present test_aspect_render test_aspect_engine test_detail_present test_detail_render test_detail_engine test_files_present test_files_render test_files_engine test_router test_project test_v2_json test_v2_loader test_v2_builtin test_v2_runner test_v2_nav test_v2_draw test_v2_pixels test_v2_assets test_v2_example test_v2_gallery test_v2_scan_draw test_v2_picker test_v2_lists test_v2_list_draw test_v2_gesture test_v2_tryit test_v2_view test_coord_view test_seal_present test_seal_block

# The committed cosmic-clone emblem must be what the converter makes of ui/muffin.h.
emblem-check:
	@python3 -I ../tools/muffin_to_emblem.py ../ui/muffin.h $(CURDIR)/.emblem.tmp >/dev/null && \
	 cmp $(CURDIR)/.emblem.tmp packs/cosmic-clone/emblem.bin && echo "emblem-check: emblem.bin matches ui/muffin.h"; \
	 rc=$$?; rm -f $(CURDIR)/.emblem.tmp; exit $$rc

# tools/sdput.py's own checks (CRC-32, hex, folder names), and the golden
# transcript test_sdcmd replays must be exactly what the tool sends today:
# the host encoder and the device decoder are compared byte for byte.
sdput-check:
	@python3 -I ../tools/sdput.py selftest >/dev/null && \
	 python3 -I ../tools/sdput.py transcript packs/cosmic-clone | cmp - sdput_golden.txt && \
	 echo "sdput-check: selftest passed, sdput_golden.txt matches tools/sdput.py"

ble-library-check:
	@python3 -B -m unittest discover -s ../tools/tests -p test_ble_callback_library.py

bootprobe-check:
	@python3 -B -m unittest discover -s ../tools/tests -p test_bootprobe.py

v2calib-check: v2_areas v2_features
	@python3 -B -m unittest discover -s ../tools/tests -p test_v2calib.py
	@python3 -B -m unittest discover -s ../tools/tests -p test_meterprobe_v2.py
	@python3 -B -m unittest discover -s ../tools/tests -p test_meterfit_v2.py
	@python3 -B -m unittest discover -s ../tools/tests -p test_train_themes.py

sdpull-check:
	@python3 -B -m unittest discover -s ../tools/tests -p test_sdpull.py

perf-report-check:
	@python3 -B -m unittest discover -s ../tools/tests -p test_perf_report.py

hepta-generator-check:
	@python3 -I ../tools/gen_hepta_geometry.py | diff -q - ../ui/hepta_geometry.h >/dev/null || { echo 'ui/hepta_geometry.h is stale: python3 tools/gen_hepta_geometry.py > ui/hepta_geometry.h'; exit 1; }

oui-generator-check:
	@python3 -I ../tools/test_generate_oui.py

test: oui-generator-check hepta-generator-check v2-builtin-check v2-nofloat-check v2-goldens-check $(TESTS) sdcmd_console emblem-check sdput-check ble-library-check perf-report-check sdpull-check bootprobe-check v2calib-check
	@rc=0; for t in $(TESTS); do \
	   echo "== $$t"; ./$$t || rc=1; done; \
	 exit $$rc

# UMBRAVOX must render exactly as it did before this work started. With no
# version control there is nothing to diff against after the fact, so the
# baseline was captured up front and this target is the contract.
SCREENS = scan codex detail domain mesh omens echoes grimoire attune files
# Portrait (--orient portrait): the core screens, and CODEX for the placeholder.
# Added to the baseline when portrait landed; the landscape lines are untouched.
PORTRAIT_SCREENS = scan grimoire attune files codex

MANIFEST = $(CURDIR)/../private/baseline/MANIFEST.md5

regress: $(BIN)
	@[ -f $(MANIFEST) ] || { \
	   echo "regress: no baseline at $(MANIFEST)" >&2; \
	   echo "  see private/baseline/README.txt to re-capture it" >&2; exit 1; }
	@set -e; \
	 d=$$(mktemp -d); \
	 trap 'rm -rf "$$d"' EXIT; \
	 for s in $(SCREENS); do \
	   ./$(BIN) "$$d/$$s.png" --screen $$s --frame 0 --scale 4 >/dev/null; \
	 done; \
	 for s in $(PORTRAIT_SCREENS); do \
	   ./$(BIN) "$$d/portrait-$$s.png" --orient portrait --screen $$s --frame 0 --scale 4 >/dev/null; \
	 done; \
	 ./$(BIN) "$$d/portrait-attune-p2.png" --orient portrait --screen attune --setpage 2 --frame 0 --scale 4 >/dev/null; \
	 ./$(BIN) "$$d/portrait-alert.png" --orient portrait --alert 0 --frame 30 --scale 4 >/dev/null; \
	 cd "$$d" && md5sum -c --quiet $(MANIFEST); \
	 echo "regress: UMBRAVOX unchanged (landscape and portrait)"

# Draw-time benchmark (not part of `test`): host us/frame for the landscape
# scan screen under each theme. Run before and after touching ui/canvas.*.
bench_draw: bench.cpp packload.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ bench.cpp $(SRC_NOMAIN) -lm

# The 2.0 speed gate (plan decision 14): the built-in block Scan against v1's Scan engine; exits 1 on a regression.
bench_v2_scan: bench_v2_scan.cpp ../ui/v2/loop.h scan_fixture.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/scan_blocks.h ../ui/v2/builtin_theme.inc ../ui/frame_present.h ../ui/scan_frame.h ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_v2_scan.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

# The seal block at side 208 (12 live) against the radar block at its largest (side 209); exits 1 past 1.5x.
bench_seal_block: bench_seal_block.cpp scan_fixture.h ../ui/v2/scan_blocks.h $(SEAL_DEPS) $(V2_SRC) $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_seal_block.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

bench_v2_lists: bench_v2_lists.cpp ../ui/v2/loop.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/builtin_theme.inc ../ui/codex_present.h ../ui/echoes_present.h ../ui/omens_present.h ../ui/files_present.h ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_v2_lists.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

bench_v2_menu_detail: bench_v2_menu_detail.cpp ../ui/v2/loop.h v2_menu_detail_fixture.h menu_fixture.h detail_fixture.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/draw.h ../ui/v2/builtin_theme.inc ../ui/v2/compose.h ../ui/v2/context.h ../ui/v2/gesture.h ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_v2_menu_detail.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

bench_v2_settings: bench_v2_settings.cpp ../ui/v2/loop.h v2_settings_fixture.h ../ui/attune_render.h ../ui/aspect_render.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/draw.h ../ui/v2/builtin_theme.inc ../ui/v2/compose.h ../ui/v2/context.h ../ui/v2/gesture.h ../ui/v2/theme.h ../ui/v2/data.h ../ui/v2/nav.h ../ui/v2/limits.h ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_v2_settings.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

bench_v2_weights: bench_v2_weights.cpp ../ui/v2/loop.h v2_samples.h ../ui/v2/frame.h ../ui/v2/runner.h $(V2_SRC) ../ui/v2/gesture.h ../ui/v2/context.h ../ui/v2/escape.h ../ui/router.h $(wildcard *_fixture.h) $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS) ../ui/v2/compose.h ../ui/v2/draw.h ../ui/v2/nav.h ../ui/v2/data.h ../ui/v2/theme.h ../ui/v2/limits.h ../ui/v2/builtin.h ../ui/v2/builtin_theme.inc
	$(CXX) $(CXXFLAGS) -o $@ bench_v2_weights.cpp $(V2_SRC) ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_alert_fx: test_alert_fx.cpp ../ui/alert_fx.h ../ui/scan_render.h ../ui/palette.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_alert_fx.cpp $(PAL_DEPS) -lm

# Per-transition host draw time at 480x320, t = 512, and its ratio to the plain video rect (not part of `test`).
alert_fx_sheet: alert_fx_sheet.cpp png_writer.h ../ui/alert_fx.h ../ui/scan_render.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ alert_fx_sheet.cpp $(PAL_DEPS) -lm

bench_alert_fx: bench_alert_fx.cpp ../ui/alert_fx.h ../ui/scan_render.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_alert_fx.cpp $(PAL_DEPS) -lm

bench: bench_draw bench_v2_scan bench_v2_lists bench_v2_menu_detail bench_v2_settings bench_v2_weights bench_seal_block
	@./bench_draw 2000
	@./bench_v2_scan
	@./bench_v2_lists
	@./bench_v2_menu_detail
	@./bench_v2_settings
	@./bench_v2_weights
	@./bench_seal_block

.PHONY: bench run sheet clean test regress emblem-check sdput-check v2-builtin-check v2-nofloat-check hepta-generator-check

# Input retention and off-screen presentation, with exact fake-panel comparisons.
test_dma_plan: test_dma_plan.cpp ../ui/dma_plan.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_dma_plan.cpp

test_row_swap: test_row_swap.cpp ../ui/row_swap.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_row_swap.cpp

test_frame_mirror: test_frame_mirror.cpp ../ui/frame_present.h ../ui/layout_engine.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_frame_mirror.cpp

test_input_presentation: test_input_presentation.cpp ../device/i2c_budget.h ../ui/input_events.h ../ui/pending_hit.h ../ui/frame_present.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_input_presentation.cpp $(PAL_DEPS) -lm

# Exact raster parity and animated-field restoration at both native profiles.
test_scan_latency: test_scan_latency.cpp scan_fixture.h ../ui/frame_present.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_scan_latency.cpp $(PAL_DEPS) -lm

bench_radar: bench_radar.cpp scan_fixture.h $(ENGINE_HDR) ../ui/themelayout.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_radar.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

bench_scan: bench_scan.cpp scan_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ bench_scan.cpp $(PAL_DEPS) -lm

bridge_png: bridge_png.cpp $(HDR) $(PAL_DEPS) ../ui/signatures.cpp
	$(CXX) $(CXXFLAGS) -o $@ bridge_png.cpp $(PAL_DEPS) ../ui/signatures.cpp -lm

ui_review_png: ../ui/oui_data.inc ui_review_png.cpp $(HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -o $@ ui_review_png.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_active_discovery: test_active_discovery.cpp ../device/active_discovery.cpp ../device/active_discovery.h ../device/mesh_timing.h ../device/chanplan.h
	$(CXX) $(CXXFLAGS) -Idiscovery_stubs -I../ui -o $@ test_active_discovery.cpp ../device/active_discovery.cpp

test_ap_info: test_ap_info.cpp ../ui/ap_info.h ../ui/oui.cpp ../ui/oui_data.inc
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_ap_info.cpp ../ui/oui.cpp

test_pcap: test_pcap.cpp ../device/pcap.cpp ../device/pcap.h
	$(CXX) $(CXXFLAGS) -pthread -fsanitize=address,undefined -o $@ test_pcap.cpp ../device/pcap.cpp

test_mesh_telemetry: ../device/node_diagnostics.h ../device/meshcore.h test_mesh_telemetry.cpp ../device/mesh_timing.h $(HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -I../ui -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_mesh_telemetry.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_gpx: test_gpx.cpp ../device/savehold.h ../device/gpx.cpp ../device/gpx.h ../device/sdlog.h ../device/csv.h ../ui/gnss.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_gpx.cpp ../device/gpx.cpp

test_clients: test_clients.cpp ../device/clients.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_clients.cpp


test_client_ui: test_client_ui.cpp $(HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_client_ui.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_mesh_timing_queue: test_mesh_timing_queue.cpp ../device/mesh_timing_queue.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_mesh_timing_queue.cpp

test_probe_evidence: test_probe_evidence.cpp ../device/probe_evidence.h ../device/clients.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_probe_evidence.cpp

test_probe_ui: test_probe_ui.cpp $(HDR) $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_probe_ui.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_evidence_csv: test_evidence_csv.cpp ../device/savehold.h ../device/evidence_csv.cpp ../device/evidence_csv.h ../device/clients.h ../device/probe_evidence.h ../device/csv.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_evidence_csv.cpp ../device/evidence_csv.cpp

menu_layout_preview: menu_layout_preview.cpp $(HDR) $(PAL_DEPS) ../ui/signatures.cpp
	$(CXX) $(CXXFLAGS) -o $@ menu_layout_preview.cpp $(PAL_DEPS) ../ui/signatures.cpp -lm

# Native display controls, geometry, transitions and bounded touch trail.
test_display_controls: test_display_controls.cpp $(HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ $< $(PAL_DEPS) -lm

display_controls_preview: display_controls_preview.cpp $(HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ $< $(PAL_DEPS) -lm

# General settings use the real production adjustment path.
test_settings_controls: test_settings_controls.cpp $(HDR) $(SRC_NOMAIN)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ $< $(SRC_NOMAIN) -lm

# Writer path helpers must invalidate their native binaries too.
test_logging test_pcap test_gpx test_evidence_csv: ../device/storage_paths.h ../ui/capture_paths.h

test_storage_paths: test_storage_paths.cpp $(HDR) ../device/storage_paths.h ../device/filescan.h ../device/sdcmd.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -I../ui -o $@ $< $(PAL_DEPS) -lm

test_alert_demo: test_alert_demo.cpp ../device/alertlog.cpp ../device/alertlog.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -DUMBRAVOX_V2 -I../ui -fsanitize=address,undefined -o $@ test_alert_demo.cpp ../device/alertlog.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_alert_history: test_alert_history.cpp ../device/alertlog.cpp ../device/alertlog.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -I../ui -fsanitize=address,undefined -o $@ test_alert_history.cpp ../device/alertlog.cpp $(PAL_DEPS) ../ui/oui.cpp ../ui/signatures.cpp ../ui/wifi_auth.cpp -lm

test_oui_registry: test_oui_registry.cpp ../ui/oui.cpp ../ui/oui_data.inc
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_oui_registry.cpp ../ui/oui.cpp

test_scan_layout: test_scan_layout.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_scan_layout.cpp $(PAL_DEPS) -lm

test_radar_window: test_radar_window.cpp $(ENGINE_HDR) ../ui/frame_present.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_radar_window.cpp $(PAL_DEPS) -lm

test_sweep_tail: test_sweep_tail.cpp $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_sweep_tail.cpp $(PAL_DEPS) -lm

test_clean_radar: test_clean_radar.cpp $(wildcard ../packs/*/theme.json) $(wildcard ../packs/*/emblem.bin) $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_clean_radar.cpp $(PAL_DEPS) -lm

test_ws28_touch: test_ws28_touch.cpp ../device/cst3530_sample.h ../ui/display_controls.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $@ test_ws28_touch.cpp

test_theme_art: test_theme_art.cpp scan_fixture.h $(ENGINE_HDR) $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_theme_art.cpp $(PAL_DEPS) -lm

test_soundpack: test_soundpack.cpp ../ui/themepack.cpp ../ui/themepack.h ../ui/palette.cpp ../ui/palette.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_soundpack.cpp $(PAL_DEPS) -lm

test_cvlt_clip: test_cvlt_clip.cpp ../device/cvlt_clip.h ../ui/themepack.cpp ../ui/themepack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_cvlt_clip.cpp ../ui/themepack.cpp

test_cosmic_clip: test_cosmic_clip.cpp ../device/cosmic_muffin_clip.h ../ui/themepack.cpp ../ui/themepack.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_cosmic_clip.cpp ../ui/themepack.cpp

test_packmedia: test_packmedia.cpp ../ui/packmedia.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_packmedia.cpp

test_alert_tone: test_alert_tone.cpp ../ui/alert_tone.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ test_alert_tone.cpp -lm

test_art_switches: test_art_switches.cpp scan_fixture.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_art_switches.cpp $(SRC_NOMAIN) -lm

test_radar_video: test_radar_video.cpp scan_fixture.h $(ENGINE_HDR) ../ui/frame_present.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_radar_video.cpp $(PAL_DEPS) -lm

test_scan_fx: test_scan_fx.cpp scan_fixture.h $(ENGINE_HDR) ../ui/frame_present.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_scan_fx.cpp $(PAL_DEPS) -lm

test_sweep_styles: test_sweep_styles.cpp scan_fixture.h $(ENGINE_HDR) ../ui/frame_present.h $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_sweep_styles.cpp $(PAL_DEPS) -lm

test_alert_gate: test_alert_gate.cpp ../ui/alert_gate.h
	$(CXX) $(CXXFLAGS) -o $@ test_alert_gate.cpp -lm

test_alert_repeat: test_alert_repeat.cpp ../ui/alert_repeat.h ../ui/signatures.h
	$(CXX) $(CXXFLAGS) -o $@ test_alert_repeat.cpp -lm

test_meter: test_meter.cpp packload.h ../ui/meter.h ../ui/scan_frame.h ../ui/preview_ws.h $(SRC_NOMAIN) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ test_meter.cpp $(SRC_NOMAIN) -lm

test_scan_frame: test_scan_frame.cpp scan_fixture.h $(ENGINE_HDR) ../ui/frame_present.h ../ui/scan_frame.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_scan_frame.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm

test_alert_takeover: test_alert_takeover.cpp scan_fixture.h fontfix.h artfix.h $(ENGINE_HDR) ../ui/frame_present.h ../ui/themelayout.cpp $(PAL_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_alert_takeover.cpp ../ui/themelayout.cpp $(PAL_DEPS) -lm
