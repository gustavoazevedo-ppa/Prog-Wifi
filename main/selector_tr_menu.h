/*
 * Prog menu translator: the Prog's own pages on the selector while the central is silent
 * (project / version, then IP and MAC of each interface enabled in the firmware), and the
 * central's screens as soon as it talks. Navigation: RIGHT ("->", right arrow) next,
 * LEFT ("<-", left arrow) previous.
 * With Ethernet enabled, the Ethernet IP page shows the addressing tag (DHCP / AUTOIP / STATIC) and
 * two entries follow the interface pages: [ETH NETWORK] (edit session: mode, IP, mask, gateway, DNS,
 * Apply; PLUS/MINUS change the value, LEFT/RIGHT move) and [ETH TO DHCP] (PLUS twice).
 * Design: docs/selector-bridge-design.md section 7b
 */
#ifndef SELECTOR_TR_MENU_H
#define SELECTOR_TR_MENU_H

#include "selector_bridge.h"

const selector_translator_t *selector_tr_menu(void);


// Asks the menu to replay the macro in the scratchpad for a running POST /iniciar run. Never
// blocks. False when the bridge has not started. The result comes back through
// preset_server_macro_run_finish().
bool selector_tr_menu_run_macro(void);

// Copies the central's stored start-screen pop-up (normalized text) into out. Safe from any task;
// the copy is refreshed every bridge tick. False = no pop-up stored (no central, or the bridge has not
// started). Used by the jig run to choose the model (jiga_models.h).
bool selector_tr_menu_popup(char *out, size_t cap);

#endif // SELECTOR_TR_MENU_H
