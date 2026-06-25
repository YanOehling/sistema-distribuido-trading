// protocolo.h — payload compartilhado entre todos os processos
//
// PADRAO: Content Enricher (Enterprise Integration Patterns)
// Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//
// A ideia do Content Enricher é que a mensagem (struct Order) começa quase vazia
// e vai sendo "enriquecida" por cada serviço que ela visita:
//   - operacao  cria: order_id, ativo1, ativo2
//   - cotacao   adiciona: preco1, preco2, ttl_ms, ts_cotacao
//   - risco     adiciona: score_risco, risco_aprovado
//   - compras   adiciona: id_recibo1 (ou id_recibo2), ts_compra
// Ao final, a struct está completamente preenchida para o log.
//
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#ifndef PROTOCOLO_H
#define PROTOCOLO_H

// struct timespec: necessaria para armazenar timestamps reais.
// Nao esta nos exemplos da disciplina — é parte do <time.h> do C padrão.
// Contém dois campos: tv_sec (segundos) e tv_nsec (nanossegundos).
#include <time.h>

// === CONFIGURACOES GERAIS (ajustaveis) ===
// Para alterar portas, tamanho do batch ou ativos, basta mudar aqui.
// Todos os processos incluem este header, então a mudança se propaga.
#define PORTA_COTACAO   8001
#define PORTA_RISCO     8002
#define PORTA_COMPRAS   8003
#define TAMANHO_BATCH   4
#define NOME_ATIVO1     "ETH/USDT"
#define NOME_ATIVO2     "USD/BRL"

// StatusOp: codigo de status que viaja dentro da struct Order.
// O orquestrador (Process Manager) usa este campo para decidir
// qual sera o proximo passo da transação (seguir, retentar ou abortar).
typedef enum {
    STATUS_OK           = 0,
    STATUS_BUSY         = 1,
    STATUS_FALHA        = 2,
    STATUS_TTL_EXPIRADO = 3
} StatusOp;

// Order: o "envelope" que viaja pela rede TCP entre os processos.
// Cada campo começa zerado (memset na criação) e é preenchido
// pelo serviço responsável conforme a ordem avança no pipeline.
typedef struct {
    // --- campos criados pelo orquestrador (operacao.c) ---
    int      order_id;
    char     ativo1[16];
    char     ativo2[16];

    // --- campos preenchidos pelo servico de cotacao ---
    double   preco1;
    double   preco2;
    int      ttl_ms;
    struct   timespec ts_cotacao;

    // --- campos preenchidos pelo servico de risco ---
    int      score_risco;
    int      risco_aprovado;

    // --- campos preenchidos pelo servico de compras ---
    int      id_recibo1;
    int      id_recibo2;
    struct   timespec ts_compra;

    // --- campo gerenciado pelo orquestrador ---
    StatusOp status;
} Order;

#endif
