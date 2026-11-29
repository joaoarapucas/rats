#pragma once

// Mini framework de testes compartilhado: CHECK conta verificações e falhas,
// e TestSummary imprime o resumo e devolve o código de saída.
#include <cstdio>

namespace testcheck {
inline int failures = 0;
inline int checks = 0;
} // namespace testcheck

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++testcheck::checks;                                                        \
        if (!(cond)) {                                                              \
            ++testcheck::failures;                                                  \
            std::fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                           \
    } while (0)

inline int TestSummary(const char* name)
{
    std::printf("%s: %d verificacoes, %d falhas\n", name, testcheck::checks, testcheck::failures);
    return testcheck::failures == 0 ? 0 : 1;
}
