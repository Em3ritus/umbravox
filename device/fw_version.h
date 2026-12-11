// The UMBRAVOX release version, as Rune sees it (info.fw = "umbravox/<version>", and the BLE Device
// Information firmware revision in RUNE mode). Bump it with each release (docs/RELEASE-MAINTENANCE.md).
// Not bridgewire::FW_VERSION: that "99.99.99" is a WarDriveGo compatibility sentinel and never changes.
#pragma once
#define UMBRAVOX_VERSION_STR "2.0.0"
constexpr const char* UMBRAVOX_VERSION=UMBRAVOX_VERSION_STR;
