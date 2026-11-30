/*
 * jiga_models: maps the central's start-screen pop-up text to a product model
 * and a jig test, and optionally cross-checks the Stinger's "produto" code
 * against the model. Pure C, no ESP-IDF dependency. The tables are in
 * jiga_models.c.
 *
 * The pop-up decides the model and the test. The produto code is only a
 * safety check: when JIGA_PRODUTO_CHECK_ENABLED is 1 and the produto is in
 * table 2, its model must equal the pop-up model or the run is refused.
 */

#ifndef JIGA_MODELS_H
#define JIGA_MODELS_H

#include <stdbool.h>
#include <stddef.h>

#include "jiga_wire.h"

/* 1 = enforce the produto vs pop-up model check. The code is compiled in
 * either case; when 0 the produto is ignored. */
#ifndef JIGA_PRODUTO_CHECK_ENABLED
#define JIGA_PRODUTO_CHECK_ENABLED 0
#endif

typedef enum
{
    JIGA_MODEL_UNKNOWN = 0,
    JIGA_MODEL_LEGERO_V2,
    JIGA_MODEL_CANCELA_V1,
    JIGA_MODEL_AGILITY_SP,
    JIGA_MODEL_AGILITY_AXIS,
    JIGA_MODEL_FULL_RANGE,
    JIGA_MODEL_CONNECT,
    JIGA_MODEL_FACILITY
} jiga_model_t;

typedef enum
{
    JIGA_TEST_NONE = 0, /* recognised model with no jig test implemented */
    JIGA_TEST_LEGERO
} jiga_test_t;

typedef enum
{
    JIGA_SEL_OK = 0,
    JIGA_SEL_NOTE_UNLISTED, /* run allowed, msg holds a note */
    JIGA_SEL_REFUSE_POPUP_UNKNOWN,
    JIGA_SEL_REFUSE_MISMATCH,
    JIGA_SEL_REFUSE_NO_TEST
} jiga_sel_status_t;

#define JIGA_SEL_MSG_LEN 160

typedef struct
{
    jiga_sel_status_t status;
    jiga_model_t model; /* from the pop-up */
    jiga_test_t test;
    jiga_family_t family;
    char msg[JIGA_SEL_MSG_LEN]; /* empty when there is nothing to say */
} jiga_selection_t;

const char *jiga_model_name(jiga_model_t model);

/* Pop-up text to model. Matching is case-insensitive on the cleaned text
 * (invalid characters dropped, spaces collapsed, text before the TRIFLEX /
 * AGILITY / FACILITY anchor dropped). A banner cut short still matches when
 * every table entry it prefixes maps to the same model. */
jiga_model_t jiga_models_from_popup(const char *popup);

/* Produto code to model; JIGA_MODEL_UNKNOWN when not listed. */
jiga_model_t jiga_models_from_produto(const char *produto);

/* Full decision, check enabled by JIGA_PRODUTO_CHECK_ENABLED. */
void jiga_models_select(const char *popup, const char *produto, jiga_selection_t *out);

/* Same with the check flag given, so both behaviours can be tested. */
void jiga_models_select_ex(const char *popup, const char *produto, bool check_produto,
                           jiga_selection_t *out);

#endif /* JIGA_MODELS_H */
