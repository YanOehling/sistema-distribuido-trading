// protocolo.h — payload compartilhado entre todos os processos
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include <time.h>

// === CONFIGURACOES GERAIS (ajustaveis) ===
#define PORTA_COTACAO   8001
#define PORTA_RISCO     8002
#define PORTA_COMPRAS   8003
#define TAMANHO_BATCH   4
#define NOME_ATIVO1     "ETH/USDT"
#define NOME_ATIVO2     "USD/BRL"

// codigos de status da operacao
typedef enum {
    STATUS_OK           = 0,
    STATUS_BUSY         = 1,
    STATUS_FALHA        = 2,
    STATUS_TTL_EXPIRADO = 3
} StatusOp;

// struct Order — envelope que viaja pela rede (Content Enricher)
// campos preenchidos progressivamente por cada servico
typedef struct {
    int      order_id;
    char     ativo1[16];
    char     ativo2[16];
    double   preco1;
    double   preco2;
    int      ttl_ms;
    struct   timespec ts_cotacao;
    int      score_risco;
    int      risco_aprovado;
    int      id_recibo1;
    int      id_recibo2;
    struct   timespec ts_compra;
    StatusOp status;
} Order;

#endif
