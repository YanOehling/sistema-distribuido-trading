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
#define PORTA_COTACAO   8001   // porta TCP do servico de cotacao
#define PORTA_RISCO     8002   // porta TCP do servico de risco
#define PORTA_COMPRAS   8003   // porta TCP do servico de compras
#define TAMANHO_BATCH   4      // quantas ordens sao processadas em paralelo
#define NOME_ATIVO1     "ETH/USDT"   // primeiro ativo negociado
#define NOME_ATIVO2     "USD/BRL"    // segundo ativo negociado

// StatusOp: codigo de status que viaja dentro da struct Order.
// O orquestrador (Process Manager) usa este campo para decidir
// qual sera o proximo passo da transação (seguir, retentar ou abortar).
typedef enum {
    STATUS_OK           = 0,  // operacao concluida com sucesso
    STATUS_BUSY         = 1,  // servico ocupado — falha transitoria (Retry Pattern)
    STATUS_FALHA        = 2,  // falha definitiva — abortar transacao
    STATUS_TTL_EXPIRADO = 3   // cotacao venceu antes de completar o fluxo
} StatusOp;

// Order: o "envelope" que viaja pela rede TCP entre os processos.
// Cada campo começa zerado (memset na criação) e é preenchido
// pelo serviço responsável conforme a ordem avança no pipeline.
typedef struct {
    // --- campos criados pelo orquestrador (operacao.c) ---
    int      order_id;            // Correlation ID: identifica unicamente esta transacao
    char     ativo1[16];          // nome do primeiro ativo (ex: "ETH/USDT")
    char     ativo2[16];          // nome do segundo ativo (ex: "USD/BRL")

    // --- campos preenchidos pelo servico de cotacao ---
    double   preco1;              // preco cotado do ativo1
    double   preco2;              // preco cotado do ativo2
    int      ttl_ms;              // tempo de vida da cotacao em milissegundos
    struct   timespec ts_cotacao; // timestamp real do momento da cotacao

    // --- campos preenchidos pelo servico de risco ---
    int      score_risco;         // score de 0 a 100 (quanto maior, menor o risco)
    int      risco_aprovado;      // 1 = aprovado para compra, 0 = reprovado

    // --- campos preenchidos pelo servico de compras ---
    int      id_recibo1;          // recibo da compra do ativo1
    int      id_recibo2;          // recibo da compra do ativo2
    struct   timespec ts_compra;  // timestamp real da execucao da compra

    // --- campo gerenciado pelo orquestrador ---
    StatusOp status;              // resultado atual da operacao
} Order;

#endif
