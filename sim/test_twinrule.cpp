// Host tests for the ROGUE rule's loudness (device/twinrule.h): a same-named network is worth a card only when it is
// joined another way (open, a password, a login); any other security difference is logged LOW.
#include "../device/twinrule.h"
#include <stdio.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

int main() {
    using namespace ui;
    using namespace twinrule;
    using twinbudget::MATCH; using twinbudget::WEAK; using twinbudget::NO_MATCH;
    const uint16_t P = AUTH_ESS | AUTH_PRIVACY;
    const uint16_t open = AUTH_ESS;
    const uint16_t wpa  = P | AUTH_WPA | AUTH_PSK | AUTH_TKIP;
    const uint16_t wpa2 = P | AUTH_WPA2 | AUTH_PSK | AUTH_CCMP;
    const uint16_t wpa3 = P | AUTH_WPA2 | AUTH_WPA3 | AUTH_SAE | AUTH_CCMP;
    const uint16_t mix  = wpa2 | wpa3;
    const uint16_t eap  = P | AUTH_WPA2 | AUTH_EAP | AUTH_CCMP;
    const uint16_t eapOld = eap | AUTH_WPA | AUTH_TKIP;
    const uint16_t owe  = P | AUTH_WPA2 | AUTH_OWE | AUTH_CCMP;
    const uint16_t wep  = P | AUTH_WEP;
    const uint16_t garbled = P | AUTH_WPA2 | AUTH_TKIP;      // an RSN element whose join method was not read

    printf("how a network is joined:\n");
    check("open and enhanced open are free",   joinWays(open) == J_FREE && joinWays(owe) == J_FREE);
    check("WEP, WPA, WPA2, WPA3 take a password",
          joinWays(wep) == J_PASSWORD && joinWays(wpa) == J_PASSWORD && joinWays(wpa2) == J_PASSWORD && joinWays(wpa3) == J_PASSWORD);
    check("enterprise takes a login",          joinWays(eap) == J_LOGIN);
    check("no join method read: unknown",      joinWays(garbled) == J_UNKNOWN && joinWays(0) == J_UNKNOWN);

    printf("worth a card (MED):\n");
    check("an open copy of a WPA2 network",    clash(open, wpa2) == MATCH && clash(wpa2, open) == MATCH);
    check("an open copy of a WPA3 network",    clash(open, wpa3) == MATCH);
    check("an open copy of a login network",   clash(eap, open) == MATCH);
    check("a password copy of a login network", clash(eap, wpa2) == MATCH);
    check("enhanced open against a password",  clash(owe, wpa2) == MATCH);

    printf("logged only (LOW):\n");
    check("WPA2 against WPA3 (two iPhones)",   clash(wpa2, wpa3) == WEAK && clash(wpa3, wpa2) == WEAK);
    check("WPA2 against mixed WPA2/WPA3",      clash(wpa2, mix) == WEAK);
    check("WEP against WPA",                   clash(wep, wpa) == WEAK);
    check("a provider's old and new login boxes", clash(eap, eapOld) == WEAK);
    check("open against enhanced open",        clash(open, owe) == WEAK);
    check("a garbled reading is no proof",     clash(garbled, open) == WEAK && clash(wpa2, garbled) == WEAK);
    check("the same way among several is shared", clash(wpa2 | AUTH_EAP, eap) == WEAK);

    printf("no clash:\n");
    check("identical security",                clash(wpa2, wpa2) == NO_MATCH && clash(open, open) == NO_MATCH);
    check("nothing read on one side",          clash(0, wpa2) == NO_MATCH && clash(wpa2, 0) == NO_MATCH);

    printf("what is shown and kept:\n");
    check("a join clash is MED",               confOf(MATCH) == CONF_MED);
    check("any other clash is LOW",            confOf(WEAK) == CONF_LOW);
    check("an unmarked network takes either",  mayMark(TH_NONE, CONF_LOW, CONF_LOW) && mayMark(TH_NONE, CONF_LOW, CONF_MED));
    check("MED replaces a LOW match",          mayMark(TH_CAMERA, CONF_LOW, CONF_MED));
    check("a LOW clash does not replace a LOW match", !mayMark(TH_FLOCK, CONF_LOW, CONF_LOW));
    check("nor a clash a stronger match",      !mayMark(TH_BODYCAM, CONF_HIGH, CONF_MED) && !mayMark(TH_CAMERA, CONF_MED, CONF_LOW));

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
