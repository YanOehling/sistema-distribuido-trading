// cotacao.c — servico de cotacao (porta 8001)
//
// PADRAO: Content Enricher (EIP)
// Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//
// Este processo é um servidor TCP STATELESS. Ele:
//   1. Recebe uma Order com order_id e nome de UM ativo (campo ativo1).
//   2. Consulta a tabela de precos em memoria (banco de dados simulado).
//   3. Preenche preco1, ttl_ms e ts_cotacao na struct (enriquecimento).
//   4. Devolve a struct enriquecida ao orquestrador.
//
// IMPORTANTE: Este serviço cota apenas UM ativo por requisicao.
// O orquestrador usa o Splitter (padrao 3) para dividir a ordem
// em 2 requisicoes independentes, uma para cada ativo.
// Cada requisicao chega como uma conexao TCP separada.
//
// POR QUE FORK()?
//   O orquestrador usa Scatter-Gather: dispara 2 conexoes TCP SIMULTANEAS
//   para este servico. Sem fork(), o servidor atenderia uma conexao de cada
//   vez, e o Scatter nao funcionaria em paralelo (ficaria sequencial).
//   Com fork(), cada conexao gera um processo filho independente.
//   OBS: fork() nao esta nos exemplos da disciplina (Lab06) — nos exemplos,
//   o servidor atendia 1 cliente por vez no while(1). Aqui usamos fork()
//   para suportar concorrencia, similar ao modelo de servidor concorrente.
//
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include <signal.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
// Para simular cenarios de latencia, altere os valores abaixo.
// Valores em microsegundos (us): 1000us = 1ms.
#define LATENCIA_MIN_US   20000   // latencia minima: 20ms
#define LATENCIA_MAX_US   80000   // latencia maxima: 80ms
#define TTL_MIN_MS        250     // TTL minimo gerado: 250ms
#define TTL_MAX_MS        600     // TTL maximo gerado: 600ms

// Banco de dados simulado em memoria (array estatico).
// Em um sistema real, isso seria uma chamada a uma API de mercado.
// Cada ativo tem um preco base e uma variacao maxima aleatoria
// para simular a oscilacao natural dos precos de mercado.
typedef struct { char nome[16]; double base; double variacao; } Ativo;
Ativo tabela_precos[] = {
    { "ETH/USDT", 1300.0, 150.0 },   // Ethereum: base 1300, oscila ±150
    { "USD/BRL",     5.0,   0.5 },   // Dolar:    base 5.00, oscila ±0.50
    { "BTC/USDT", 42000.0, 2000.0 }, // Bitcoin:  base 42000, oscila ±2000
    { "BNB/USDT",  310.0,  30.0 },   // BNB:      base 310, oscila ±30
};
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// limpar_zumbis: handler de SIGCHLD.
// Quando um processo filho termina, o SO envia SIGCHLD ao pai.
// Sem este handler, filhos terminados viram "zumbis" (ocupam entrada na tabela de processos).
// waitpid(-1, NULL, WNOHANG) coleta todos os filhos terminados sem bloquear.
// OBS: signal() e waitpid() nao estao nos exemplos — sao necessarios com fork().
void limpar_zumbis(int sig) { (void)sig; while (waitpid(-1, NULL, WNOHANG) > 0); }

// buscar_preco: consulta a tabela e retorna preco com variacao aleatoria.
// Percorre a tabela ate encontrar o ativo pelo nome.
// A variacao simula a instabilidade de um feed de mercado real.
double buscar_preco(char *nome) {
    int i;
    for (i = 0; i < total_ativos; i++) {
        if (strcmp(tabela_precos[i].nome, nome) == 0) {
            // gera variacao entre 0 e variacao_max
            double v = ((double)rand() / RAND_MAX) * tabela_precos[i].variacao;
            if (rand() % 2) v = -v; // 50% chance de alta ou baixa
            return tabela_precos[i].base + v;
        }
    }
    return 0.0; // ativo nao encontrado
}

// atender_cliente: executada pelo processo filho para UMA conexao.
// Aqui acontece o CONTENT ENRICHER: a struct chega com order_id e ativo1,
// e sai com preco1, ttl_ms e ts_cotacao preenchidos.
void atender_cliente(int cliente_fd) {
    Order ordem;
    // read() recebe a struct Order completa do orquestrador.
    // read() é bloqueante: aguarda até receber dados.
    // (baseado no read() dos exemplos servidor3.c/cliente3.c)
    read(cliente_fd, &ordem, sizeof(Order));

    printf("[COTACAO] #%d recebida — ativo: %s\n", ordem.order_id, ordem.ativo1);

    // Simula latencia de processamento (tempo de consulta ao feed de mercado).
    // usleep() recebe microsegundos. Gera um valor entre LATENCIA_MIN e LATENCIA_MAX.
    usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

    // === CONTENT ENRICHER: preenche campos de cotacao ===
    // A struct chegou apenas com order_id e ativo1.
    // Adicionamos os campos que sao responsabilidade DESTE servico:
    ordem.preco1 = buscar_preco(ordem.ativo1); // preco do ativo solicitado
    ordem.ttl_ms = TTL_MIN_MS + rand() % (TTL_MAX_MS - TTL_MIN_MS); // TTL aleatorio
    // clock_gettime: nao esta nos exemplos — captura o timestamp real do sistema.
    // CLOCK_REALTIME retorna a hora do sistema (relogio de parede).
    clock_gettime(CLOCK_REALTIME, &ordem.ts_cotacao);
    ordem.status = STATUS_OK;

    printf("[COTACAO] #%d — %s = %.2f | TTL = %dms\n",
           ordem.order_id, ordem.ativo1, ordem.preco1, ordem.ttl_ms);

    // Devolve a struct enriquecida ao orquestrador pelo mesmo socket.
    // write() envia sizeof(Order) bytes — o orquestrador lê o mesmo tamanho.
    write(cliente_fd, &ordem, sizeof(Order));
    // Fecha o socket — servico é stateless, nao guarda nada entre conexoes.
    close(cliente_fd);
}

int main() {
    // srand() inicializa o gerador de numeros aleatorios.
    // Sem isso, rand() retornaria a mesma sequencia toda execucao.
    srand(time(NULL));

    // Registra o handler para limpar filhos terminados automaticamente.
    signal(SIGCHLD, limpar_zumbis);

    // Cria o socket TCP do servidor.
    // AF_INET = IPv4, SOCK_STREAM = TCP (confiavel, orientado a conexao).
    // (igual ao servidor2.c dos exemplos)
    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);

    // SO_REUSEADDR: permite rebind imediato na mesma porta apos restart.
    // Sem isso, apos encerrar o servidor, o SO pode bloquear a porta por ~60s.
    // OBS: setsockopt nao esta nos exemplos — mas é essencial em desenvolvimento.
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Configura o endereco do servidor (baseado no servidor2.c dos exemplos)
    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); // aceita conexoes em qualquer interface
    endereco.sin_port        = htons(PORTA_COTACAO); // converte porta para formato de rede
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10); // fila de ate 10 conexoes pendentes

    printf("[COTACAO] aguardando na porta %d...\n", PORTA_COTACAO);

    // Loop principal: aceita conexoes indefinidamente.
    // (estrutura while(1)/accept igual aos exemplos)
    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        // accept() bloqueia ate chegar uma conexao TCP.
        // Retorna um NOVO fd exclusivo para aquele cliente.
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue; // erro no accept, tenta de novo

        // fork() cria um processo filho para atender este cliente.
        // O pai retorna imediatamente ao accept() para o proximo cliente.
        // Isso permite que o Scatter-Gather do orquestrador funcione:
        // 2+ conexoes TCP podem ser processadas ao mesmo tempo.
        pid_t pid = fork();
        if (pid == 0) {
            // Processo FILHO: fecha o fd do servidor (nao precisa dele)
            // e atende o cliente. Ao terminar, faz exit(0).
            close(servidor_fd);
            atender_cliente(cliente_fd);
            exit(0);
        }
        // Processo PAI: fecha o fd do cliente (o filho tem sua copia)
        // e volta ao accept() para a proxima conexao.
        close(cliente_fd);
    }
    return 0;
}
