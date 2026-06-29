// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1
#ifndef CONFIG_H
#define CONFIG_H

#include <time.h>

// === CONFIGURACOES GERAIS ===

// 1. Servicos (Portas e IP)
#define IP_SERVIDOR                     "127.0.0.1" //loopback pra própria máquina
#define PORTA_SPLITTER_AGGREGATOR       8001
#define PORTA_COTACAO                   8002
#define PORTA_RISCO                     8003
#define PORTA_COMPRAS                   8004


// 2. Orquestrador (Operacao)
#define TIMEOUT_SISTEMA_MS              2000

// 3. Servico de Cotacao
#define COTACAO_MAX_TENTATIVAS          3
#define COTACAO_BACKOFF_BASE_MS         200
#define COTACAO_LATENCIA_MIN_MS         100
#define COTACAO_LATENCIA_MAX_MS         300
#define COTACAO_TTL_MIN_MS              3000
#define COTACAO_TTL_MAX_MS              5000
#define COTACAO_TAXA_SUCESSO            80 // % 

// 4. Servico de Risco
#define RISCO_LATENCIA_MIN_MS           100
#define RISCO_LATENCIA_MAX_MS           300
#define RISCO_TAXA_SUCESSO              85 // % 
#define RISCO_SCORE_MINIMO              30 // de 100

// 5. Servico de Compras
#define COMPRAS_LATENCIA_MIN_MS         100
#define COMPRAS_LATENCIA_MAX_MS         300
#define COMPRAS_TAXA_SUCESSO            80 // % 


typedef enum {
    STATUS_OK = 0,
    STATUS_FALHA = 1,
    STATUS_TTL_EXPIRADO = 2
} StatusOperacao;



// Mensagem isolada para envio ao serviço de cotacao (Padrão Splitter)
typedef struct {
    int id_correlacao;
    char ativo[16];
    double preco;
    int ttl_ms;
    struct timespec timestamp;
    int status;
} MensagemCotacao;

typedef struct {
    int id_ordem;
    char ativo1[16];
    char ativo2[16];

    double preco1;
    double preco2;
    int ttl_ms;
    struct timespec timestamp_cotacao;

    int score_risco;
    int risco_aprovado;

    int id_recibo1;
    int id_recibo2;
    struct timespec timestamp_compra;

    StatusOperacao status;
} OrdemCompra;

#endif
