/* Fixed-width IPv4 digit editor for the 16x2 selector menu (12 digits, "192.168.000.002").
 *
 * Pure C, no ESP-IDF dependency (host tests in tests/test_ip_editor.c). Values are host
 * byte order, same as eth_netcfg. */
#ifndef IP_EDITOR_H
#define IP_EDITOR_H

#include <stdbool.h>
#include <stdint.h>

#define IP_EDITOR_DIGITS 12

typedef struct
{
    uint8_t d[IP_EDITOR_DIGITS];
    uint8_t pos; /* cursor digit 0..11 */
} ip_editor_t;

/* Loads the value and puts the cursor on digit 0. */
void ip_editor_set(ip_editor_t *ed, uint32_t ip_host);
/* Every octet is <= 255 after any editor operation. */
uint32_t ip_editor_get(const ip_editor_t *ed);
/* "192.168.000.002" plus NUL (16 bytes). */
void ip_editor_format(const ip_editor_t *ed, char out[16]);
/* LCD column 0..14 of the cursor digit. */
int ip_editor_digit_col(const ip_editor_t *ed);

/* Change the digit under the cursor (wraps; the hundreds digit wraps over 0..2). An octet
 * above 255 is clamped to 255. */
void ip_editor_up(ip_editor_t *ed);
void ip_editor_down(ip_editor_t *ed);

/* Move the cursor. Return false and stay put at the last / first digit, so the caller can
 * leave the field. */
bool ip_editor_next(ip_editor_t *ed);
bool ip_editor_prev(ip_editor_t *ed);

#endif /* IP_EDITOR_H */
