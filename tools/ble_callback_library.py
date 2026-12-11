"""Expose Arduino BLE's existing NimBLE callback-only result mode locally.

PlatformIO pre script: never modifies the installed framework. Preserve the
library and its license in the build directory, add one public setter, and link
that copy instead of the framework BLE library. Fail if expected semantics drift.
"""
from pathlib import Path

ANCHOR = "#if defined(CONFIG_NIMBLE_ENABLED)\n  void setDuplicateFilter(bool enabled);"
SETTER = """#if defined(CONFIG_NIMBLE_ENABLED)
  // Set before starting discovery. Zero releases each device after its callback.
  void setMaxResults(uint8_t count) { m_maxResults = count; }
  void setDuplicateFilter(bool enabled);"""


def patched_header(header, source):
    if header.count(ANCHOR) != 1 or "void setMaxResults(" in header:
        raise RuntimeError("BLEScan API changed: review callback-only integration")
    callback = "pScan->m_pAdvertisedDeviceCallbacks->onResult(*advertisedDevice);"
    release = "if (pScan->m_maxResults == 0 && advertisedDevice->m_callbackSent) {\n        pScan->erase(advertisedAddress);"
    start = source.find("int BLEScan::handleGAPEvent(")
    end = source.find("case BLE_GAP_EVENT_DISC_COMPLETE:", start)
    block = source[start:end] if start >= 0 and end > start else ""
    if block.count(release) != 1 or block.count(callback) != 2:
        raise RuntimeError("BLEScan callback release semantics changed")
    # Both immediate and scan-response callbacks must finish before deletion.
    if block.rfind(callback) > block.index(release):
        raise RuntimeError("BLEScan release no longer follows callback")
    return header.replace(ANCHOR, SETTER)


def patched_source(source):
    # Callback-only active scanning retains scannable advertisements until a
    # response arrives. Bound the unanswered set; blescan recycles it every 2s.
    anchor = "        advertisedDevice = new BLEAdvertisedDevice();"
    begin = source.find("int BLEScan::handleGAPEvent(")
    if begin < 0 or source[begin:].count(anchor) != 1:
        raise RuntimeError("BLE pending-result allocation changed")
    pos = source.index(anchor, begin)
    guard = """        if (pScan->m_maxResults == 0 && !pScan->m_scan_params.passive &&
            pScan->m_scanResults.m_vectorAdvertisedDevices.size() >= 16) {
          return 0; // bounded unanswered scan-response cache
        }
"""
    return source[:pos] + guard + source[pos:]


REPEAT_ANCHOR = "    case BLE_GAP_EVENT_REPEAT_PAIRING:\n    {\n"
REPEAT_HOOK = """    case BLE_GAP_EVENT_REPEAT_PAIRING:
    {
      // UMBRAVOX screenless core: never delete a bond for a re-pairing while its pairing window is closed
      // (device/ble_bridge.cpp). Just Works authenticates no address, so the peer may not be who it claims.
      if (!umbravox_core_allow_repeat_pairing()) {
        return BLE_GAP_REPEAT_PAIRING_IGNORE;
      }
"""
REPEAT_DECL = 'extern "C" bool umbravox_core_allow_repeat_pairing(void);  // UMBRAVOX core (ble_bridge.cpp)\n'


def patched_server(source):
    # Screenless core only: the REPEAT_PAIRING handler deletes the old bond and retries; gate it first.
    start = source.find("int BLEServer::handleGATTServerEvent(")
    if start < 0 or source.count(REPEAT_ANCHOR) != 1 or source.find(REPEAT_ANCHOR) < start:
        raise RuntimeError("BLEServer REPEAT_PAIRING handler changed: review the core pairing gate")
    block = source[source.find(REPEAT_ANCHOR):]
    block = block[:block.find("}  // BLE_GAP_EVENT_REPEAT_PAIRING")]
    if "ble_store_util_delete_peer(&desc.peer_id_addr);" not in block or "return BLE_GAP_REPEAT_PAIRING_RETRY;" not in block:
        raise RuntimeError("BLEServer REPEAT_PAIRING semantics changed: review the core pairing gate")
    source = source.replace(REPEAT_ANCHOR, REPEAT_HOOK)
    return source.replace("int BLEServer::handleGATTServerEvent(", REPEAT_DECL + "int BLEServer::handleGATTServerEvent(", 1)


def stage_library(original, destination, core=False):
    original, destination = Path(original), Path(destination)
    header = original / "src/BLEScan.h"
    source = original / "src/BLEScan.cpp"
    server = original / "src/BLEServer.cpp"
    patched = patched_header(header.read_text(), source.read_text())
    patched_cpp = patched_source(source.read_text())
    # Handheld envs keep BLEServer.cpp byte-for-byte; only the screenless core gates repeat pairing.
    patched_srv = patched_server(server.read_text()) if core else None
    # Remove obsolete sources only from this owned build-local staging directory.
    if destination.exists():
        for old in destination.rglob("*"):
            if old.is_file() and not (original / old.relative_to(destination)).is_file():
                old.unlink()
    # Refresh only changed files, retaining incremental build timestamps.
    for src in original.rglob("*"):
        if not src.is_file():
            continue
        target = destination / src.relative_to(original)
        target.parent.mkdir(parents=True, exist_ok=True)
        data = patched.encode() if src == header else patched_cpp.encode() if src == source \
            else patched_srv.encode() if (src == server and patched_srv is not None) else src.read_bytes()
        if not target.exists() or target.read_bytes() != data:
            target.write_bytes(data)
    return destination / "src"


CORE_ENVS = ("c5-devkit-core", "xiao-c5-core")


def configure(env):
    pioenv = env.subst("$PIOENV")
    if pioenv not in ("nm-cyd-c5", "nm-cyd-c5-engine", "ws-c5-35", "ws-c5-35-engine", "ws-c5-35-engine-coexble", "ws-c5-35-engine-coexbal", "ws-c5-35-v2", "ws-c5-28-engine", "c5-devkit-core", "xiao-c5-core"):
        return
    framework = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32"))
    build = Path(env.subst("$BUILD_DIR"))
    libraries = build / "ble-libraries"
    stage_library(framework / "libraries/BLE", libraries / "BLE", core=pioenv in CORE_ENVS)
    # Let normal dependency resolution/linking handle BLE and its IDF components.
    # This location wins over the framework's library search path.
    env.Prepend(LIBSOURCE_DIRS=[str(libraries)])


if "Import" in globals():
    Import("env")
    configure(env)
