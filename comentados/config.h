// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// O comando #ifndef evita que o conteudo deste arquivo seja incluido multiplas
// vezes no mesmo binario, o que causaria erro de redefinicao de variaveis.
#ifndef CONFIG_H_H
#define CONFIG_H_H

// Precisamos de 'timespec' para registrar o timestamp da cotacao e da compra.
#include <time.h>

// === CONFIGURACOES GERAIS (Painel de Controle) ===

// 1. Servicos (Portas e IP)
#define IP_SERVIDOR                     "127.0.0.1"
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
#define COTACAO_TAXA_SUCESSO            80 // % de sucesso (80% sucesso, 20% falha)

// 4. Servico de Risco
#define RISCO_LATENCIA_MIN_MS           100
#define RISCO_LATENCIA_MAX_MS           300
#define RISCO_TAXA_SUCESSO              85 // % de sucesso (85% sucesso, 15% falha)
#define RISCO_SCORE_MINIMO              30 // de 100

// 5. Servico de Compras
#define COMPRAS_LATENCIA_MIN_MS         100
#define COMPRAS_LATENCIA_MAX_MS         300
#define COMPRAS_TAXA_SUCESSO            80 // % de sucesso (80% sucesso, 20% falha)

typedef enum {
    STATUS_OK = 0,
    STATUS_FALHA = 1,
    STATUS_TTL_EXPIRADO = 2
} StatusOperacao;

// Esta e a estrutura principal — a "mensagem" que trafega pelo sistema.
// Padrao Content Enricher: nasce vazia e vai sendo preenchida por cada spoke.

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
    int id_ordem;       // ID unico gerado pelo orquestrador
    char ativo1[16];    // Nome do primeiro par de moedas (ex: "ETH/USDT")
    char ativo2[16];    // Nome do segundo par de moedas (ex: "USD/BRL")

    double preco1;      // Preco cotado para o ativo1
    double preco2;      // Preco cotado para o ativo2
    int ttl_ms;         // Tempo de vida da cotacao em milissegundos
    struct timespec timestamp_cotacao; // Momento exato em que a cotacao foi gerada

    int score_risco;    // Pontuacao de risco (0-100) gerada pelo servico de risco
    int risco_aprovado; // 1 = aprovado, 0 = reprovado

    int id_recibo1;     // Numero do recibo emitido pela compra do ativo1
    int id_recibo2;     // Numero do recibo emitido pela compra do ativo2
    struct timespec timestamp_compra; // Momento da execucao da compra

    StatusOperacao status;    // Estado atual da ordem
} OrdemCompra;

#endif
