/* jiga_wire: jig protocol framer / parser (pure C, see jiga_wire.h). */

#include "jiga_wire.h"

#include <string.h>

uint8_t jiga_wire_checksum(const uint8_t *data, size_t n)
{
    uint8_t x = 0;
    for (size_t i = 0; i < n; i++)
    {
        x ^= data[i];
    }
    return (uint8_t)~x;
}

size_t jiga_wire_build_request(jiga_family_t family, uint8_t cmd1, uint8_t cmd2,
                               uint8_t cmd3, uint8_t *out, size_t cap)
{
    if (family != JIGA_FAMILY_POP || out == NULL || cap < JIGA_POP_REQ_LEN)
    {
        return 0;
    }
    out[0] = JIGA_HEADER;
    out[1] = JIGA_POP_REQ_LEN;
    out[2] = JIGA_POP_ID;
    out[3] = cmd1;
    out[4] = cmd2;
    out[5] = cmd3;
    out[6] = jiga_wire_checksum(out, 6);
    out[7] = JIGA_POP_STOP;
    return JIGA_POP_REQ_LEN;
}

void jiga_wire_parser_reset(jiga_parser_t *p)
{
    p->len = 0;
}

void jiga_wire_parser_init(jiga_parser_t *p, jiga_family_t family)
{
    memset(p, 0, sizeof(*p));
    p->family = family;
}

/* Drops the partial frame; a rejected byte that is itself a header starts a new one. */
static void parser_reject(jiga_parser_t *p, uint8_t byte)
{
    if (byte == JIGA_HEADER)
    {
        p->buf[0] = byte;
        p->len = 1;
    }
    else
    {
        p->len = 0;
    }
}

bool jiga_wire_parser_feed(jiga_parser_t *p, uint8_t byte, jiga_response_t *out)
{
    if (p->family != JIGA_FAMILY_POP)
    {
        return false;
    }

    if (p->len == 0)
    {
        if (byte == JIGA_HEADER)
        {
            p->buf[0] = byte;
            p->len = 1;
        }
        return false;
    }

    if (p->len == 1 && byte != JIGA_POP_RESP_SIZE)
    {
        parser_reject(p, byte);
        return false;
    }
    if (p->len == 2 && byte != JIGA_POP_ID)
    {
        parser_reject(p, byte);
        return false;
    }

    p->buf[p->len++] = byte;
    if (p->len < JIGA_POP_RESP_ACCEPT_LEN)
    {
        return false;
    }

    if (out != NULL)
    {
        out->family = p->family;
        out->len = p->len;
        memcpy(out->raw, p->buf, p->len);
    }
    p->len = 0;
    return true;
}

uint8_t jiga_wire_pop_encoder(const jiga_response_t *r)
{
    return r->raw[9];
}

bool jiga_wire_pop_is_ok(const jiga_response_t *r)
{
    return r->raw[4] == 'O' && r->raw[5] == 'K';
}
