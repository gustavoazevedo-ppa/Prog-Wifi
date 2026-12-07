/* jiga_models: pop-up and produto tables and matching (pure C, see jiga_models.h). */

#include "jiga_models.h"

#include <stdio.h>
#include <string.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define CLEAN_MAX 64
#define POPUP_PARTIAL_MIN 8 /* shortest cut banner accepted as a prefix of a row */

/*
 * Table 0: model -> name, family, test.
 * To add a model: add the enum value in jiga_models.h and one row here.
 */
typedef struct
{
    jiga_model_t model;
    const char *name;
    jiga_family_t family;
    jiga_test_t test;
} model_row_t;

static const model_row_t s_models[] = {
    { JIGA_MODEL_LEGERO_V2,    "LEGERO_V2",    JIGA_FAMILY_POP,     JIGA_TEST_LEGERO },
    /* TODO(J8): Cancela has no study note and the original jig never dispatches it,
     * so the test is a stub: the model is recognised and the run is refused. */
    { JIGA_MODEL_CANCELA_V1,   "CANCELA_V1",   JIGA_FAMILY_POP,     JIGA_TEST_STUB   },
    { JIGA_MODEL_AGILITY_SP,   "AGILITY_SP",   JIGA_FAMILY_POP,     JIGA_TEST_SP     },
    { JIGA_MODEL_AGILITY_HIBRIDA, "AGILITY_HIBRIDA", JIGA_FAMILY_POP, JIGA_TEST_HIBRIDA_AXIS },
    { JIGA_MODEL_AGILITY_AXIS, "AGILITY_AXIS", JIGA_FAMILY_POP,     JIGA_TEST_HIBRIDA_AXIS },
    { JIGA_MODEL_FULL_RANGE,   "FULL_RANGE",   JIGA_FAMILY_TRIFLEX, JIGA_TEST_FULL_RANGE },
    { JIGA_MODEL_CONNECT,      "CONNECT",      JIGA_FAMILY_TRIFLEX, JIGA_TEST_CONNECT },
    { JIGA_MODEL_FACILITY,     "FACILITY",     JIGA_FAMILY_TRIFLEX, JIGA_TEST_FACILITY },
    { JIGA_MODEL_FACILITY_AXIS, "FACILITY_AXIS", JIGA_FAMILY_TRIFLEX, JIGA_TEST_FACILITY },
};

/*
 * Table 1: pop-up text -> model.
 * Keys are UPPER CASE with single spaces (the matcher cleans the pop-up the
 * same way). A key matches when it is a prefix of the cleaned pop-up that ends
 * at the end of the text or before a space, so the version suffix can be left
 * out but a longer version does not match a shorter key. To add a row: add one
 * line, keep it aligned.
 */
typedef struct
{
    const char *key;
    jiga_model_t model;
} popup_row_t;

static const popup_row_t s_popups[] = {
    { "AGILITY LEGERO V2.3", JIGA_MODEL_LEGERO_V2    },
    { "AGILITY LEGERO V2.4", JIGA_MODEL_LEGERO_V2    },
    { "AGILITY LEGERO V2.5", JIGA_MODEL_LEGERO_V2    },
    { "AGILITY LEGERO V2.6", JIGA_MODEL_LEGERO_V2    },
    { "AGILITY CANCELA V1.3", JIGA_MODEL_CANCELA_V1  },
    { "AGILITY CANCELA V1.4", JIGA_MODEL_CANCELA_V1  },
    { "AGILITY CANCELA V1.5", JIGA_MODEL_CANCELA_V1  },
    { "AGILITY CANCELA V1.6", JIGA_MODEL_CANCELA_V1  },
    { "AGILITY SP V1.0",     JIGA_MODEL_AGILITY_SP   },
    { "AGILITY SP V1.1",     JIGA_MODEL_AGILITY_SP   },
    { "AGILITY SP V1.2",     JIGA_MODEL_AGILITY_SP   },
    { "AGILITY SP V1.3",     JIGA_MODEL_AGILITY_SP   },
    { "AGILITY HIBRIDA V1.4", JIGA_MODEL_AGILITY_HIBRIDA },
    { "AGILITY HIBRIDA V1.5", JIGA_MODEL_AGILITY_HIBRIDA },
    { "AGILITY HIBRIDA V1.6", JIGA_MODEL_AGILITY_HIBRIDA },
    { "AGILITY HIBRIDA V1.7", JIGA_MODEL_AGILITY_HIBRIDA },
    /* Axis V1.2: the original table lists V1.1 twice and omits V1.2 (almost
     * surely a typo). Assumed to exist and to run the Axis test (open question J9). */
    { "AGILITY AXIS V1.0",   JIGA_MODEL_AGILITY_AXIS },
    { "AGILITY AXIS V1.1",   JIGA_MODEL_AGILITY_AXIS },
    { "AGILITY AXIS V1.2",   JIGA_MODEL_AGILITY_AXIS },
    { "TRIFLEX FULL RANGE",  JIGA_MODEL_FULL_RANGE   },
    { "TRIFLEX CONNECT",     JIGA_MODEL_CONNECT      },
    /* Axis first: the first prefix match wins. The pop-up text is unconfirmed (J13). */
    { "TRIFLEX FACILITY AXIS", JIGA_MODEL_FACILITY_AXIS },
    { "TRIFLEX FACILITY",    JIGA_MODEL_FACILITY     },
    { "POP CONNECT",    JIGA_MODEL_LEGERO_V2     },
};

/*
 * Table 2: produto code -> model (only used when the check is enabled).
 * One line per produto, aligned. A produto that is not here is run by the
 * pop-up alone, with a note. PLACEHOLDER rows below are not real products:
 * replace them with the real list.
 */
typedef struct
{
    const char *produto;
    jiga_model_t model;
} produto_row_t;

static const produto_row_t s_produtos[] = {
    { "12345", JIGA_MODEL_LEGERO_V2 }, /* PLACEHOLDER */
    { "12346", JIGA_MODEL_LEGERO_V2 }, /* PLACEHOLDER */
    { "12347", JIGA_MODEL_AGILITY_HIBRIDA }, /* PLACEHOLDER, used by the host tests */
    { "12348", JIGA_MODEL_FACILITY_AXIS },   /* PLACEHOLDER, used by the host tests */
};

static const model_row_t *find_model(jiga_model_t model)
{
    for (size_t i = 0; i < ARRAY_LEN(s_models); i++)
    {
        if (s_models[i].model == model)
        {
            return &s_models[i];
        }
    }
    return NULL;
}

const char *jiga_model_name(jiga_model_t model)
{
    const model_row_t *m = find_model(model);
    return m ? m->name : "UNKNOWN";
}

/* Models run the same test when family and test agree (Facility and Facility
 * Axis, Hibrida and Axis): the produto check does not refuse that pair. */
static bool same_test(jiga_model_t a, jiga_model_t b)
{
    const model_row_t *ra = find_model(a);
    const model_row_t *rb = find_model(b);

    if (a == b)
    {
        return true;
    }
    return ra != NULL && rb != NULL && ra->family == rb->family && ra->test == rb->test;
}

static char upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static bool is_name_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '.' || c == '-' || c == '_';
}

static bool starts_with_nocase(const char *s, const char *prefix)
{
    for (; *prefix != '\0'; s++, prefix++)
    {
        if (upper(*s) != upper(*prefix))
        {
            return false;
        }
    }
    return true;
}

/* A row key matches the cleaned pop-up when it is a prefix that ends at a word
 * boundary: the next character is the end of the text or a space. So the key
 * "AGILITY SP V1.1" does not match "AGILITY SP V1.10". */
static bool key_matches(const char *text, const char *key)
{
    size_t klen = strlen(key);

    return starts_with_nocase(text, key) && (text[klen] == '\0' || text[klen] == ' ');
}

static const char *find_nocase(const char *s, const char *needle)
{
    for (; *s != '\0'; s++)
    {
        if (starts_with_nocase(s, needle))
        {
            return s;
        }
    }
    return NULL;
}

/* Keeps name characters and single spaces, then drops text before the first
 * anchor found (in priority order). Case is preserved. */
static void clean_popup(const char *in, char *out, size_t cap)
{
    static const char *const anchors[] = { "TRIFLEX", "AGILITY", "FACILITY" };
    char tmp[CLEAN_MAX];
    size_t n = 0;
    bool pending_space = false;

    for (; in != NULL && *in != '\0' && n < sizeof(tmp) - 1; in++)
    {
        if (is_name_char(*in))
        {
            if (pending_space && n > 0)
            {
                tmp[n++] = ' ';
                if (n >= sizeof(tmp) - 1)
                {
                    break;
                }
            }
            pending_space = false;
            tmp[n++] = *in;
        }
        else if (*in == ' ')
        {
            pending_space = true;
        }
    }
    tmp[n] = '\0';

    const char *start = tmp;
    for (size_t i = 0; i < ARRAY_LEN(anchors); i++)
    {
        const char *p = find_nocase(tmp, anchors[i]);
        if (p != NULL)
        {
            start = p;
            break;
        }
    }
    snprintf(out, cap, "%s", start);
}

static jiga_model_t match_cleaned(const char *text)
{
    size_t tlen = strlen(text);

    for (size_t i = 0; i < ARRAY_LEN(s_popups); i++)
    {
        if (key_matches(text, s_popups[i].key))
        {
            return s_popups[i].model;
        }
    }

    /* Banner cut short: the text is a prefix of one or more rows. */
    if (tlen >= POPUP_PARTIAL_MIN)
    {
        jiga_model_t found = JIGA_MODEL_UNKNOWN;
        for (size_t i = 0; i < ARRAY_LEN(s_popups); i++)
        {
            if (strlen(s_popups[i].key) >= tlen && starts_with_nocase(s_popups[i].key, text))
            {
                if (found != JIGA_MODEL_UNKNOWN && found != s_popups[i].model)
                {
                    return JIGA_MODEL_UNKNOWN;
                }
                found = s_popups[i].model;
            }
        }
        return found;
    }
    return JIGA_MODEL_UNKNOWN;
}

jiga_model_t jiga_models_from_popup(const char *popup)
{
    char text[CLEAN_MAX];

    clean_popup(popup, text, sizeof(text));
    return match_cleaned(text);
}

jiga_model_t jiga_models_from_produto(const char *produto)
{
    if (produto == NULL)
    {
        return JIGA_MODEL_UNKNOWN;
    }
    while (*produto == ' ')
    {
        produto++;
    }
    size_t len = strlen(produto);
    while (len > 0 && produto[len - 1] == ' ')
    {
        len--;
    }
    if (len == 0)
    {
        return JIGA_MODEL_UNKNOWN;
    }
    for (size_t i = 0; i < ARRAY_LEN(s_produtos); i++)
    {
        if (strlen(s_produtos[i].produto) == len && strncmp(s_produtos[i].produto, produto, len) == 0)
        {
            return s_produtos[i].model;
        }
    }
    return JIGA_MODEL_UNKNOWN;
}

void jiga_models_select_ex(const char *popup, const char *produto, bool check_produto,
                           jiga_selection_t *out)
{
    char text[CLEAN_MAX];
    char code[24];
    const model_row_t *row;

    memset(out, 0, sizeof(*out));
    clean_popup(popup, text, sizeof(text));
    out->model = match_cleaned(text);

    if (out->model == JIGA_MODEL_UNKNOWN)
    {
        out->status = JIGA_SEL_REFUSE_POPUP_UNKNOWN;
        snprintf(out->msg, sizeof(out->msg), "pop-up da central \"%.63s\" nao reconhecido", text);
        return;
    }
    row = find_model(out->model);
    out->family = row->family;
    out->test = row->test;

    if (check_produto && produto != NULL)
    {
        const char *p = produto;
        while (*p == ' ')
        {
            p++;
        }
        snprintf(code, sizeof(code), "%s", p);
        size_t len = strlen(code);
        while (len > 0 && code[len - 1] == ' ')
        {
            code[--len] = '\0';
        }
        if (len > 0)
        {
            jiga_model_t expected = jiga_models_from_produto(code);
            if (expected == JIGA_MODEL_UNKNOWN)
            {
                out->status = JIGA_SEL_NOTE_UNLISTED;
                snprintf(out->msg, sizeof(out->msg),
                         "produto %s fora da tabela, teste escolhido somente pelo pop-up", code);
            }
            else if (!same_test(expected, out->model))
            {
                out->status = JIGA_SEL_REFUSE_MISMATCH;
                snprintf(out->msg, sizeof(out->msg),
                         "produto %s espera o modelo %s, central mostra \"%.63s\" (%s)", code,
                         jiga_model_name(expected), text, row->name);
                return;
            }
        }
    }

    if (row->test == JIGA_TEST_STUB)
    {
        out->status = JIGA_SEL_REFUSE_NO_TEST;
        snprintf(out->msg, sizeof(out->msg), "modelo %s: teste da jiga ainda nao implementado (stub)", row->name);
    }
    else if (row->test == JIGA_TEST_NONE)
    {
        out->status = JIGA_SEL_REFUSE_NO_TEST;
        snprintf(out->msg, sizeof(out->msg), "modelo %s sem teste da jiga implementado", row->name);
    }
}

void jiga_models_select(const char *popup, const char *produto, jiga_selection_t *out)
{
    jiga_models_select_ex(popup, produto, JIGA_PRODUTO_CHECK_ENABLED != 0, out);
}
