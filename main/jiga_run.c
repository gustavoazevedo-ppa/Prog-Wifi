/* jiga_run: shared jig run helpers (pure C, see jiga_run.h). */

#include "jiga_run.h"

const char *jiga_fail_str(jiga_fail_t reason)
{
    switch (reason)
    {
    case JIGA_FAIL_NONE:
        return "none";
    case JIGA_FAIL_ENC_STUCK:
        return "encoder did not change with the motor on";
    case JIGA_FAIL_NO_RESPONSE:
        return "no response from the product";
    case JIGA_FAIL_CONFIG_NOT_OK:
        return "config command not answered with OK";
    case JIGA_FAIL_TOTAL_TIMEOUT:
        return "total run time limit exceeded";
    case JIGA_FAIL_ABORTED:
        return "aborted";
    case JIGA_FAIL_ENC_NO_PULSE:
        return "motor commanded but the encoder did not change for 5 s";
    case JIGA_FAIL_WINDOW_TIMEOUT:
        return "encoder did not reach the expected position window in time";
    default:
        return "unknown";
    }
}
