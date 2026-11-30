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

/* Triflex request: 7E 08 <id> 'T' <cmd> 20 <cks> 51. */
size_t jiga_wire_build_triflex_request(uint8_t id, uint8_t cmd, uint8_t *out, size_t cap)
{
    if ((id != JIGA_TRIFLEX_ID_CONNECT && id != JIGA_TRIFLEX_ID_FACILITY) || out == NULL ||
        cap < JIGA_TRIFLEX_REQ_LEN)
    {
        return 0;
    }
    out[0] = JIGA_HEADER;
    out[1] = JIGA_TRIFLEX_REQ_LEN;
    out[2] = id;
    out[3] = 'T';
    out[4] = cmd;
    out[5] = 0x20;
    out[6] = jiga_wire_checksum(out, 6);
    out[7] = JIGA_TRIFLEX_STOP;
    return JIGA_TRIFLEX_REQ_LEN;
}

static bool triflex_id_ok(uint8_t id)
{
    return id == JIGA_TRIFLEX_ID_CONNECT || id == JIGA_TRIFLEX_ID_FACILITY || id == 0x00 ||
           id == JIGA_TRIFLEX_ID_AXIS;
}

/* One byte through the Triflex state machine. Sets *failed when a complete
 * frame fails the checksum or stop check (the buffer is left intact). */
static bool triflex_push(jiga_parser_t *p, uint8_t byte, jiga_response_t *out, bool *failed)
{
    if (p->len == 0)
    {
        if (byte == JIGA_HEADER)
        {
            p->buf[0] = byte;
            p->len = 1;
        }
        return false;
    }
    if (p->len == 1 && byte != JIGA_TRIFLEX_RESP_LEN && byte != JIGA_TRIFLEX_RESP_LEN_IA)
    {
        parser_reject(p, byte);
        return false;
    }
    if (p->len == 2 && !triflex_id_ok(byte))
    {
        parser_reject(p, byte);
        return false;
    }

    p->buf[p->len++] = byte;
    if (p->len < p->buf[1])
    {
        return false;
    }

    if (p->buf[p->len - 1] != JIGA_TRIFLEX_STOP ||
        p->buf[p->len - 2] != jiga_wire_checksum(p->buf, (size_t)p->len - 2))
    {
        *failed = true;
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

/* On a failed frame the first byte is dropped and the rest is replayed so a
 * header inside the discarded span is not lost (bounded by the frame size). */
static bool triflex_feed(jiga_parser_t *p, uint8_t byte, jiga_response_t *out)
{
    uint8_t q[JIGA_MAX_FRAME * 2];
    size_t qn = 1;
    size_t qi = 0;

    q[0] = byte;
    while (qi < qn)
    {
        bool failed = false;
        if (triflex_push(p, q[qi++], out, &failed))
        {
            return true;
        }
        if (failed)
        {
            uint8_t t[JIGA_MAX_FRAME * 2];
            size_t n = (size_t)p->len - 1;
            size_t rest = qn - qi;
            memcpy(t, p->buf + 1, n);
            memcpy(t + n, q + qi, rest);
            memcpy(q, t, n + rest);
            qn = n + rest;
            qi = 0;
            p->len = 0;
        }
    }
    return false;
}

bool jiga_wire_parser_feed(jiga_parser_t *p, uint8_t byte, jiga_response_t *out)
{
    if (p->family == JIGA_FAMILY_TRIFLEX)
    {
        return triflex_feed(p, byte, out);
    }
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

uint16_t jiga_wire_triflex_encoder(const jiga_response_t *r)
{
    return (uint16_t)(((uint16_t)r->raw[5] << 8) | r->raw[6]);
}
