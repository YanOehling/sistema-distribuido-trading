// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// O comando #ifndef verifica se PROTOCOLO_H ja foi definido.
// Isso evita que o conteudo deste arquivo seja incluido multiplas vezes
// no mesmo binario, o que geraria um erro de redefinicao de variaveis no compilador.
#ifndef PROTOCOLO_H
#define PROTOCOLO_H

// Incluimos a biblioteca de tempo para podermos usar a estrutura 'timespec',
// que nos permite registrar o tempo com alta precisao (usada para o TTL).
#include <time.h>

// === CONFIGURACOES GERAIS (ajustaveis) ===
// Abaixo estao as portas utilizadas pelos servidores.
// Cada processo (cotacao, risco e compras) ficara escutando em uma porta diferente
// no localhost (127.0.0.1). Isso permite que rodem de forma distribuida e independente.
#define PORTA_COTACAO  8001
#define PORTA_RISCO  8002
#define PORTA_COMPRAS  8003

// Definimos o tamanho do batch, ou seja, quantas ordens serao
// disparadas simultaneamente pelo orquestrador.
#define TAMANHO_BATCH  4

// Estes sao os nomes reais dos ativos que iremos comprar (par de moedas).
#define NOME_ATIVO1  "ETH/USDT"
#define NOME_ATIVO2  "USD/BRL"

// Um 'enum' eh basicamente uma lista de constantes nomeadas.
// Usamos o StatusOp para sinalizar se uma operacao passou, falhou ou se
// a cotação expirou (passou do tempo limite - TTL).
typedef enum {
    STATUS_OK = 0,
    STATUS_FALHA = 1,
    STATUS_TTL_EXPIRADO = 2
} StatusOp;

// Esta eh a estrutura de dados principal do nosso Process Manager (Hub).
// Ela representa uma 'Ordem de Compra'.
// Padrao Content Enricher: O orquestrador vai preenchendo essa estrutura 
// vazia gradativamente conforme ela passa pelos servicos de cotação, risco e compras.
typedef struct {
    int order_id; // ID unico da ordem gerado pelo orquestrador
    
    // Nomes dos dois ativos que compoem essa ordem de compra
    char ativo1[16];
    char ativo2[16];

    // Espacos para salvar o preco recebido pelo servico de cotacao
    double preco1;
    double preco2;
    
    // Tempo limite de validade da cotacao em milissegundos
    int ttl_ms;
    
    // Timestamp (carimbo de data/hora) do exato instante em que a cotacao foi feita
    struct timespec ts_cotacao;

    // Campos preenchidos pelo servico de analise de risco
    int score_risco;
    int risco_aprovado; // 1 = Aprovado, 0 = Reprovado

    // Campos preenchidos pelo servico de execucao de compras
    int id_recibo1;
    int id_recibo2;
    
    // Timestamp do momento exato em que a compra foi efetuada
    struct timespec ts_compra;

    // Status atual da ordem em relacao as operacoes da rede
    StatusOp status;
} Order;

#endif
