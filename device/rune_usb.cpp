// Rune over USB (see rune_usb.h). Moved out of main.cpp unchanged so the screenless core shares it.
#include "rune_usb.h"
#if defined(UMBRAVOX_SCAN_ENGINE) || defined(UMBRAVOX_CORE)
#include "rune_session.h"
#include "rune_source.h"
#include "sigil_wire.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <new>
#include <stdlib.h>
#include <string.h>

namespace usbrune {
namespace {
// ~0.9 KB, in PSRAM (internal RAM is scarce), made on the first Sigil command: a console that never sees
// Rune never pays for it.
runesession::Session* session=nullptr;
// A whole line or nothing, never blocking the loop: the USB TX buffer is 256 bytes, so a long line is
// written once at least half of it is free (the rest drains in a few ms). false: the session holds it.
bool put(void*,const char* line){
    const size_t n=strlen(line);
    const int need=int(n<128?n:128);
    if(Serial.availableForWrite()<need)return false;
    Serial.write((const uint8_t*)line,n);
    return true;
}
} // namespace

bool command(const char* line){
    if(sigilwire::parseCmd(line).cmd==sigilwire::NONE)return false;   // empty or upper case: the console's
    if(!session){
        void* p=heap_caps_malloc(sizeof(runesession::Session),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#if defined(UMBRAVOX_CORE)
        if(!p)p=malloc(sizeof(runesession::Session));                 // the core is Rune's only console
#endif
        if(!p)return false;                                            // no session: the console answers
        session=new(p)runesession::Session{};
    }
    return runesession::command(*session,runesource::source(),line,millis(),put,nullptr);
}
void pump(){if(session)runesession::pump(*session,runesource::source(),millis(),2,put,nullptr);}
}
#endif
