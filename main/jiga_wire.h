/*
 * jiga_wire: framer / parser for the maintenance-jig protocol on the central
 * UART (docs/jiga-protocol.md). Pure C, no ESP-IDF dependency, so it is unit
 * tested on the host (tests/).
 *
 * The API is family neutral: a family selects the request layout and the
 * response parser. Only the Pop family (ID 'J', Legero) is implemented.
 * Triflex (IDs 'L' / 'C', 17 / 19 byte responses with checksum and stop byte)
 * would add a family value and a branch in each function below.
 */

#ifndef JIGA_WIRE_H
#define JIGA_WIRE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define JIGA_HEADER 0x7E
#define JIGA_POP_ID 'J'
#define JIGA_POP_STOP 0x81
#define JIGA_POP_REQ_LEN 8
#define JIGA_POP_RESP_SIZE 0x0D /* declared size, byte [1] */
#define JIGA_POP_RESP_ACCEPT_LEN 12 /* accepted at the 12th byte, no checksum */
#define JIGA_MAX_FRAME 32

typedef enum
{
    JIGA_FAMILY_POP = 0,
    JIGA_FAMILY_TRIFLEX /* declared for the model tables, not implemented */
} jiga_family_t;

typedef struct
{
    jiga_family_t family;
    uint8_t len;
    uint8_t raw[JIGA_MAX_FRAME];
} jiga_response_t;

typedef struct
{
    jiga_family_t family;
    uint8_t len;
    uint8_t buf[JIGA_MAX_FRAME];
} jiga_parser_t;

/* Request checksum: bitwise NOT of the XOR of the first n bytes. */
uint8_t jiga_wire_checksum(const uint8_t *data, size_t n);

/* Builds a request; returns its length, or 0 when the family is not
 * implemented or cap is too small. */
size_t jiga_wire_build_request(jiga_family_t family, uint8_t cmd1, uint8_t cmd2,
                               uint8_t cmd3, uint8_t *out, size_t cap);

void jiga_wire_parser_init(jiga_parser_t *p, jiga_family_t family);
void jiga_wire_parser_reset(jiga_parser_t *p);

/* Feeds one received byte. Returns true and fills *out when a response is
 * accepted. Garbage before or inside a header is skipped and the parser
 * resyncs on the next 0x7E. */
bool jiga_wire_parser_feed(jiga_parser_t *p, uint8_t byte, jiga_response_t *out);

/* Pop response fields. */
uint8_t jiga_wire_pop_encoder(const jiga_response_t *r);
bool jiga_wire_pop_is_ok(const jiga_response_t *r);

#endif /* JIGA_WIRE_H */
