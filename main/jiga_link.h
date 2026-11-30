/*
 * Jig link: runs a jig test (stepper) on the central UART (UART2, GPIO17 TX / GPIO16 RX,
 * 9600 8N1) in a high priority task of its own.
 *
 * While a run lasts the task owns the line. The selector bridge's panel port is suspended
 * (selector_bridge_suspend_central()), so the bridge forwards nothing and replies nothing. The dialog is
 * lockstep: one request per valid response, the last request is repeated when none arrives, no gaps.
 * The test logic (jiga_pop) is only a stepper called from the same loop, so it never blocks the link.
 * On every exit the safe-stop sequence of the stepper is sent. After the run the Prog goes mute, the
 * bridge resumes and the central goes back to the selector dialect by its own timeout.
 *
 * Design and open items: docs/jiga-protocol.md section "Port no prog_wifi", docs/open-questions.md (J1, J2,
 * J3, J5, J6).
 */
#ifndef JIGA_LINK_H
#define JIGA_LINK_H

#include <stdbool.h>
#include "jiga_models.h"

// Called from the link task when the run is over and the bridge has the UART back. pass = the test
// passed; reason = short ASCII text for a failure (empty on a pass).
typedef void (*jiga_link_done_cb_t)(bool pass, const char *reason);

// True when a jig test exists for this test id.
bool jiga_link_supports(jiga_test_t test);

// Starts one run (only tests accepted by jiga_link_supports()). Never blocks: false when a run is already going, the test is
// not implemented, or the task could not be created. done is called exactly once per accepted run.
bool jiga_link_start(jiga_test_t test, jiga_link_done_cb_t done);

// True from jiga_link_start() until the done callback has returned.
bool jiga_link_busy(void);

#endif // JIGA_LINK_H
