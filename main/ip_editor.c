/* Fixed-width IPv4 digit editor. Pure C, see ip_editor.h. */
#include "ip_editor.h"

static unsigned octet_value(const ip_editor_t *ed, int octet)
{
    const uint8_t *d = &ed->d[octet * 3];
    return (unsigned)d[0] * 100u + (unsigned)d[1] * 10u + (unsigned)d[2];
}

static void clamp_octet(ip_editor_t *ed, int octet)
{
    if (octet_value(ed, octet) > 255u)
    {
        uint8_t *d = &ed->d[octet * 3];
        d[0] = 2;
        d[1] = 5;
        d[2] = 5;
    }
}

void ip_editor_set(ip_editor_t *ed, uint32_t ip_host)
{
    for (int i = 0; i < 4; i++)
    {
        unsigned v = (ip_host >> (24 - 8 * i)) & 0xFFu;
        ed->d[i * 3] = (uint8_t)(v / 100u);
        ed->d[i * 3 + 1] = (uint8_t)((v / 10u) % 10u);
        ed->d[i * 3 + 2] = (uint8_t)(v % 10u);
    }
    ed->pos = 0;
}

uint32_t ip_editor_get(const ip_editor_t *ed)
{
    uint32_t ip = 0;
    for (int i = 0; i < 4; i++)
    {
        unsigned v = octet_value(ed, i);
        if (v > 255u)
        {
            v = 255u;
        }
        ip = (ip << 8) | v;
    }
    return ip;
}

void ip_editor_format(const ip_editor_t *ed, char out[16])
{
    int n = 0;
    for (int i = 0; i < IP_EDITOR_DIGITS; i++)
    {
        if (i > 0 && i % 3 == 0)
        {
            out[n++] = '.';
        }
        out[n++] = (char)('0' + ed->d[i]);
    }
    out[n] = '\0';
}

int ip_editor_digit_col(const ip_editor_t *ed)
{
    return (ed->pos / 3) * 4 + (ed->pos % 3);
}

void ip_editor_up(ip_editor_t *ed)
{
    uint8_t max = (ed->pos % 3 == 0) ? 2 : 9;
    ed->d[ed->pos] = (ed->d[ed->pos] >= max) ? 0 : (uint8_t)(ed->d[ed->pos] + 1);
    clamp_octet(ed, ed->pos / 3);
}

void ip_editor_down(ip_editor_t *ed)
{
    uint8_t max = (ed->pos % 3 == 0) ? 2 : 9;
    ed->d[ed->pos] = (ed->d[ed->pos] == 0) ? max : (uint8_t)(ed->d[ed->pos] - 1);
    clamp_octet(ed, ed->pos / 3);
}

bool ip_editor_next(ip_editor_t *ed)
{
    if (ed->pos >= IP_EDITOR_DIGITS - 1)
    {
        return false;
    }
    ed->pos++;
    return true;
}

bool ip_editor_prev(ip_editor_t *ed)
{
    if (ed->pos == 0)
    {
        return false;
    }
    ed->pos--;
    return true;
}
