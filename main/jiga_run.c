/* jiga_run: shared jig run helpers (pure C, see jiga_run.h). */

#include "jiga_run.h"

const char *jiga_fail_str(jiga_fail_t reason)
{
    switch (reason)
    {
    case JIGA_FAIL_NONE:
        return "nenhum";
    case JIGA_FAIL_ENC_STUCK:
        return "encoder nao mudou com o motor ligado";
    case JIGA_FAIL_NO_RESPONSE:
        return "sem resposta do produto";
    case JIGA_FAIL_CONFIG_NOT_OK:
        return "comando de configuracao sem resposta OK";
    case JIGA_FAIL_TOTAL_TIMEOUT:
        return "tempo total do teste excedido";
    case JIGA_FAIL_ABORTED:
        return "abortado";
    case JIGA_FAIL_ENC_NO_PULSE:
        return "motor acionado, mas o encoder nao mudou por 5 s";
    case JIGA_FAIL_WINDOW_TIMEOUT:
        return "encoder nao atingiu a janela de posicao esperada a tempo";
    default:
        return "desconhecido";
    }
}
