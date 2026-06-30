// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// ==============================================================================
// === BIBLIOTECAS UTILIZADAS                                                 ===
// ==============================================================================
#include <stdio.h>      // Funções básicas de entrada e saída (printf, scanf)
#include <stdlib.h>     // Alocação de memória (malloc, free) e geração de números aleatórios (rand, srand)
#include <string.h>     // Manipulação de strings (strncpy, memset)
#include <unistd.h>     // Funções do sistema operacional POSIX (close, read, write)
#include <time.h>       // Manipulação de tempo, necessário para a seed do rand() e time_t
#include <pthread.h>    // Biblioteca POSIX para criação e sincronização de Threads (programação paralela)
#include <sys/socket.h> // Interface principal para criação de Sockets (programação distribuída)
#include <netinet/in.h> // Estruturas de endereços de rede da família INET (IPv4)
#include <arpa/inet.h>  // Funções de conversão de endereços IP (inet_addr)
#include <sys/time.h>   // Fornece gettimeofday(), que mede o tempo em precisão de microssegundos (para o TTL)
#include "config.h"     // Nosso arquivo com as configurações, portas e definição da struct OrdemCompra

// ==============================================================================
// === LISTA DE ATIVOS DISPONÍVEIS                                            ===
// ==============================================================================
// Esta é a nossa lista de "moedas" que o sistema pode comprar. 
// O qualificador 'static const' significa que essa lista pertence apenas a este 
// arquivo e que não pode ser modificada durante a execução (é apenas leitura).
static const char *ativos[] = {
    "ETH/USDT", "USDT/ETH",
    "ETH/BRL",  "BRL/ETH",
    "BTC/USDT", "USDT/BTC",
    "BTC/BRL",  "BRL/BTC",
    "USD/BRL",  "BRL/USD",
    "USD/USDT", "USDT/USD"
};
// Calcula o tamanho da lista dinamicamente: (tamanho total em bytes) / (tamanho de 1 elemento em bytes)
static const int total_ativos = sizeof(ativos) / sizeof(ativos[0]);

// ==============================================================================
// === VARIÁVEIS GLOBAIS E MUTEXES                                            ===
// ==============================================================================
// Um 'Mutex' (Mutual Exclusion) é como a "chave do banheiro". Quando temos várias
// threads (várias ordens sendo processadas ao mesmo tempo), elas podem tentar
// escrever na tela ao mesmo tempo (bagunçando o texto) ou pegar o mesmo ID de ordem.
// O mutex garante que apenas UMA thread faça essas ações por vez.

// Protege a impressão na tela (printf) para evitar que mensagens se sobreponham.
pthread_mutex_t mutex_log;

// Protege a variável proximo_id. Sem isso, duas ordens simultâneas poderiam
// ler o valor "5" ao mesmo tempo e ambas acharem que são a Ordem #5.
pthread_mutex_t mutex_id;
int proximo_id = 1;

// ==============================================================================
// === FUNÇÕES DE REDE (CONEXÃO E SOCKETS)                                    ===
// ==============================================================================
// Sockets são a forma de fazer dois processos se comunicarem (mesmo em máquinas diferentes).
// Esta função cria um "telefone" (socket) e "liga" (connect) para uma porta específica.
int conectar(int porta) {
    // 1. Cria o Socket. AF_INET (IPv4), SOCK_STREAM (TCP - Confiável, não perde pacotes).
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    
    // 2. Prepara o endereço de destino (para onde vamos ligar)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR); // "127.0.0.1" (nós mesmos)
    endereco.sin_port = htons(porta); // htons garante a ordem correta dos bytes na rede (endianness)
    int tamanho_endereco = sizeof(endereco);

    // 3. Configura um "Timeout" de recebimento (SO_RCVTIMEO).
    // Se o serviço que chamamos demorar mais do que o esperado para responder,
    // o socket vai retornar erro, e assim nosso orquestrador não fica travado para sempre (Deadlock).
    struct timeval timeout;
    int timeout_ms = TIMEOUT_SISTEMA_MS;
    
    // Como o Splitter faz várias tentativas se falhar (Retry Pattern), precisamos
    // dar a ele um tempo limite muito maior do que damos aos outros serviços.
    if (porta == PORTA_SPLITTER_AGGREGATOR) {
        timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS;
    }
    
    // A struct timeval separa os segundos dos microssegundos
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // 4. Executa a conexão propriamente dita
    int resultado = connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco);
    if (resultado == -1) {
        perror("ORDEM connect"); // perror escreve o motivo exato do erro na tela
        close(file_descriptor);
        return -1; // Retorna erro
    }
    return file_descriptor; // Retorna o identificador do socket aberto
}

// ==============================================================================
// === FUNÇÕES DE CONTROLE DE TEMPO (TTL)                                     ===
// ==============================================================================

// Calcula a diferença de tempo (em milissegundos) entre o momento atual
// e o momento 'inicio' que foi passado como parâmetro.
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL); // Pega a hora exata atual do sistema operacional
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

// Verifica se a cotação da ordem de compra ainda está valendo.
// Em finanças, preços mudam muito rápido, por isso usamos o "Time to Live" (TTL).
int ttl_valido(OrdemCompra *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("ORDEM #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->id_ordem, tempo, ordem->ttl_ms);
        return 0; // 0 significa Falso (Inválido)
    }
    return 1; // 1 significa Verdadeiro (Válido)
}

// ==============================================================================
// === COMUNICAÇÃO EXTERNA: COTAÇÃO (Padrão Splitter-Aggregator)              ===
// ==============================================================================
// Como Orquestrador (Process Manager), nós não nos preocupamos com a complexidade
// da cotação paralela. Nós apenas enviamos a ordem (ainda crua) para o processo 
// que lida com isso (o processo splitter_aggregator) e recebemos a resposta enriquecida.
int cotar(OrdemCompra *ordem) {
    int file_descriptor = conectar(PORTA_SPLITTER_AGGREGATOR);
    if (file_descriptor < 0) return -1; // Se não conseguiu conectar, falhou

    // Reajusta o tempo limite, porque a cotação é a etapa que pode demorar mais
    struct timeval timeout;
    int timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS + 1000;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Envia a ordem pela rede (write)
    write(file_descriptor, ordem, sizeof(OrdemCompra));
    
    // Fica bloqueado esperando a resposta da rede (read)
    int bytes_lidos = read(file_descriptor, ordem, sizeof(OrdemCompra));
    
    // Fecha a conexão após receber a resposta (libera recursos do SO)
    close(file_descriptor);

    // Valida se o pacote inteiro chegou ou se foi corrompido
    if (bytes_lidos != (int)sizeof(OrdemCompra) || ordem->status != STATUS_OK) {
        return -1;
    }
    return 0;
}

// ==============================================================================
// === COMUNICAÇÃO EXTERNA: COMPRAS (Content Enricher)                        ===
// ==============================================================================
// Manda o pedido de compra de APENAS UM ativo para o serviço de compras.
// Recebe a mensagem de volta com o "id_recibo1" preenchido (Enricher).
StatusOperacao comprar_ativo(OrdemCompra *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int file_descriptor = conectar(PORTA_COMPRAS);
    if (file_descriptor < 0) return STATUS_FALHA;

    // Criamos uma cópia da ordem original (para não mexermos nos dados reais sem querer)
    OrdemCompra requisicao = *ordem;
    
    // Para simplificar a lógica do Serviço de Compras, sempre colocamos
    // os dados do ativo que queremos comprar no campo "ativo1" da struct.
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    printf("ORDEM #%d — enviando compra %s @ %.2f\n", ordem->id_ordem, nome_ativo, preco);

    write(file_descriptor, &requisicao, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, &requisicao, sizeof(OrdemCompra));
    
    if (bytes_lidos != sizeof(OrdemCompra)) {
        close(file_descriptor);
        return STATUS_FALHA;
    }

    if (requisicao.status == STATUS_OK) {
        // Pega o número do recibo (gerado pelo serviço de compras) e passa para cima
        *recibo_saida = requisicao.id_recibo1;
        close(file_descriptor);
        return STATUS_OK;
    }

    close(file_descriptor);
    return STATUS_FALHA;
}

// Como as pthreads (threads em C) aceitam apenas 1 parâmetro (que é um ponteiro genérico void*),
// precisamos criar uma struct "pacotinho" para enviar os múltiplos dados que a thread precisa.
typedef struct {
    OrdemCompra ordem_ref;
    char nome_ativo[16];
    double preco;
    int id_recibo;
    StatusOperacao status_resultado;
} ArgCompra;

// A função que será rodada em paralelo por uma nova Thread.
void *thread_comprar(void *arg) {
    ArgCompra *dados = (ArgCompra *)arg;
    
    // Chama a função de comunicação passando os dados de dentro da struct "pacotinho"
    dados->status_resultado = comprar_ativo(&dados->ordem_ref, dados->nome_ativo, dados->preco, &dados->id_recibo);
    return NULL;
}

// ==============================================================================
// === IMPRESSÃO DE RESULTADOS (LOG)                                          ===
// ==============================================================================
// Formata e exibe todos os dados que a ordem acumulou durante a viagem.
void printar_log(OrdemCompra *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK: status_str = "SUCESSO"; break;
        case STATUS_FALHA: status_str = "FALHA"; break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        case STATUS_FALHA_COTACAO: status_str = "FALHA_COTACAO"; break;
        case STATUS_FALHA_RISCO: status_str = "FALHA_RISCO"; break;
        case STATUS_REPROVADO_RISCO: status_str = "REPROVADO_RISCO"; break;
        case STATUS_FALHA_COMPRAS: status_str = "FALHA_COMPRAS"; break;
        default: status_str = "DESCONHECIDO"; break;
    }
    
    // LOCK (Tranca): A partir daqui, nenhuma outra thread pode escrever na tela
    pthread_mutex_lock(&mutex_log);
    
    printf("\n--- LOG #%d ---\n", ordem->id_ordem);
    printf("ativos   : %s | %s\n", ordem->ativo1, ordem->ativo2);

    // Se o valor ainda for -1, significa que falhou antes de pegar os preços. Mostra "--"
    if (ordem->preco1 < 0.0 || ordem->preco2 < 0.0) {
        printf("precos   : -- | --\n");
    } else {
        printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    }

    if (ordem->ttl_ms < 0) {
        printf("ttl_ms   : --\n");
    } else {
        printf("ttl_ms   : %d\n", ordem->ttl_ms);
    }

    if (ordem->score_risco < 0) {
        printf("score    : --\n");
    } else {
        printf("score    : %d (%s)\n", ordem->score_risco,
               ordem->risco_aprovado == 1 ? "APROVADO" : "REPROVADO");
    }

    if (ordem->id_recibo1 <= 0 && ordem->id_recibo2 <= 0) {
        printf("recibos  : --\n");
    } else {
        char recibo1_str[16];
        char recibo2_str[16];

        if (ordem->id_recibo1 <= 0) strcpy(recibo1_str, "--");
        else sprintf(recibo1_str, "#%d", ordem->id_recibo1);

        if (ordem->id_recibo2 <= 0) strcpy(recibo2_str, "--");
        else sprintf(recibo2_str, "#%d", ordem->id_recibo2);

        printf("recibos  : %s | %s\n", recibo1_str, recibo2_str);
    }

    printf("status   : %s\n\n", status_str);
    
    // UNLOCK (Destranca): Libera a tela para que outra thread possa imprimir seu log
    pthread_mutex_unlock(&mutex_log);
}

// ==============================================================================
// === ORQUESTRADOR / PROCESS MANAGER (Coração do Sistema)                    ===
// ==============================================================================
// Cada ordem disparada pelo usuário executa exatamente esta função (uma por thread).
// Ela é a "maestrina" que dita a ordem das coisas: 
// Cotar -> Analisar Risco -> Comprar.
void *processar_ordem(void *arg) {
    // Pega o ID enviado na criação da thread e libera a memória alocada na main
    int id = *((int *)arg);
    free(arg);

    // Passo 1: Inicializa a "Mensagem" (OrdemCompra) vazia.
    // Usamos memset para preencher a memória com zeros e depois colocamos
    // os valores -1 para indicar que os campos ainda não foram preenchidos (sentinela).
    OrdemCompra ordem;
    memset(&ordem, 0, sizeof(OrdemCompra));
    ordem.id_ordem = id;
    ordem.preco1 = -1.0;
    ordem.preco2 = -1.0;
    ordem.ttl_ms = -1;
    ordem.score_risco = -1;
    ordem.risco_aprovado = -1;
    ordem.id_recibo1 = -1;
    ordem.id_recibo2 = -1;

    // Sorteia aleatoriamente duas moedas/ativos diferentes da nossa lista
    int idx1 = rand() % total_ativos;
    int idx2;
    do { idx2 = rand() % total_ativos; } while (idx2 == idx1);
    
    // Copia os nomes sorteados para dentro da estrutura da ordem
    strncpy(ordem.ativo1, ativos[idx1], sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, ativos[idx2], sizeof(ordem.ativo2) - 1);

    printf("ORDEM #%d — iniciada (%s e %s)\n", id, ordem.ativo1, ordem.ativo2);

    // --- ETAPA 1: COTAÇÃO DOS ATIVOS ---
    int res_cotacao = cotar(&ordem); // Delegamos para a função cotar()
    
    if (res_cotacao < 0) { // Se deu erro, anota o status e aborta (return)
        ordem.status = STATUS_FALHA_COTACAO;
        printar_log(&ordem);
        return NULL;
    }
    printf("ORDEM #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    // Agora que as cotações voltaram com sucesso, iniciamos o "relógio" do TTL.
    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    // Toda etapa demorada exige verificar o tempo depois dela. 
    // Vai que demoramos tanto que a validade expirou?
    int valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    // --- ETAPA 2: ANÁLISE DE RISCO ---
    printf("ORDEM #%d — enviando ao risco\n", id);
    
    // Conecta com o serviço de Risco. Este serviço é simples e não precisa de Splitter,
    // então a comunicação acontece direto aqui no Orquestrador.
    int socket_risco = conectar(PORTA_RISCO);
    if (socket_risco < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    // Envia a ordem (agora com os preços junto). 
    write(socket_risco, &ordem, sizeof(OrdemCompra));
    
    // E recebe ela de volta com os campos "score_risco" e "risco_aprovado" preenchidos (Content Enricher)
    int bytes_lidos = read(socket_risco, &ordem, sizeof(OrdemCompra));
    close(socket_risco); // Desliga o "telefone"

    // Verifica se deu problema na rede e o arquivo veio corrompido
    if (bytes_lidos != sizeof(OrdemCompra)) {
        ordem.status = STATUS_FALHA_RISCO;
        printar_log(&ordem);
        return NULL;
    }

    // Verifica a resposta de negócio (Score)
    if (!ordem.risco_aprovado) {
        printf("ORDEM #%d — reprovada pelo risco (score=%d)\n", id, ordem.score_risco);
        ordem.status = STATUS_REPROVADO_RISCO;
        printar_log(&ordem);
        return NULL; // Aborta
    }

    // Como o serviço de risco introduz latência (delay), o tempo limite (TTL) pode 
    // ter estourado enquanto esperávamos a resposta dele. Precisamos checar de novo!
    valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    // --- ETAPA 3: COMPRAS (PARALELISMO) ---
    // Precisamos comprar os DOIS ativos. Se um der certo e outro não, o cliente
    // vai ficar bravo! Então lançamos as duas compras ao mesmo tempo em paralelo.
    
    pthread_t t_compra1, t_compra2; // Declara duas novas threads
    ArgCompra argC1, argC2;         // Declara duas structs com os dados para envio

    // Preenche a struct da Thread 1
    argC1.ordem_ref = ordem;
    strncpy(argC1.nome_ativo, ordem.ativo1, sizeof(argC1.nome_ativo) - 1);
    argC1.preco = ordem.preco1;

    // Preenche a struct da Thread 2
    argC2.ordem_ref = ordem;
    strncpy(argC2.nome_ativo, ordem.ativo2, sizeof(argC2.nome_ativo) - 1);
    argC2.preco = ordem.preco2;

    // Dispara as duas funções para rodar em paralelo. Daqui para baixo, o código
    // principal continua executando instantaneamente, sem esperar.
    pthread_create(&t_compra1, NULL, thread_comprar, &argC1);
    pthread_create(&t_compra2, NULL, thread_comprar, &argC2);

    // O comando pthread_join obriga nosso código principal a "pausar" aqui
    // até que ambas as threads de compra tenham retornado seus resultados.
    // Isso imita um Aggregator simplificado ("Wait for All").
    pthread_join(t_compra1, NULL);
    pthread_join(t_compra2, NULL);

    // --- PADRÃO SAGA (ETAPA DE COMPENSAÇÃO / ROLLBACK) ---
    // O Padrão Saga é usado quando não podemos garantir que tudo funcione ao 
    // mesmo tempo num sistema distribuído. Se algo falhar na metade, 
    // precisamos desfazer o que já foi feito (compensar).

    // Situação A: Ambas as compras deram problema. Não tem o que desfazer.
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha nas duas compras\n", id);
        ordem.status = STATUS_FALHA_COMPRAS;
        printar_log(&ordem);
        return NULL;
    }
    
    // Situação B: A primeira deu certo, mas a segunda falhou!
    // Para não ficarmos só com "metade da compra", simulamos a venda (rollback) 
    // do ativo 1, devolvendo o dinheiro.
    if (argC1.status_resultado == STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo2, ordem.ativo1);
        
        // Verifica se a falha foi porque o TTL estourou bem na hora da compra 2
        ordem.status = (argC2.status_resultado == STATUS_TTL_EXPIRADO) ? STATUS_TTL_EXPIRADO : STATUS_FALHA_COMPRAS;
        printar_log(&ordem);
        return NULL;
    }
    
    // Situação C: A segunda deu certo, mas a primeira falhou. Rollback do ativo 2!
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado == STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo1, ordem.ativo2);
        ordem.status = (argC1.status_resultado == STATUS_TTL_EXPIRADO) ? STATUS_TTL_EXPIRADO : STATUS_FALHA_COMPRAS;
        printar_log(&ordem);
        return NULL;
    }

    // --- ETAPA FINAL: SUCESSO ---
    // Chegamos até aqui? As duas compras deram OK.
    // Captura os recibos que vieram das Threads.
    ordem.id_recibo1 = argC1.id_recibo;
    ordem.id_recibo2 = argC2.id_recibo;

    // Atualiza o status geral da struct
    ordem.status = STATUS_OK;
    printf("ORDEM #%d — CONCLUIDA COM SUCESSO\n", id);
    
    // Salva o log final.
    printar_log(&ordem);
    return NULL;
}

// ==============================================================================
// === FUNÇÃO MAIN (Ponto de Entrada)                                         ===
// ==============================================================================
int main() {
    // Inicializa a semente (seed) do gerador de números aleatórios com a hora atual.
    // Assim, cada execução sorteia moedas e latências diferentes.
    srand(time(NULL));
    
    // Inicializa os cadeados (mutexes). É obrigatório prepará-los antes do uso.
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    int num_ordens;
    printf("=== Sistema de Trading Distribuido ===\n");
    printf("Quantas ordens de compra deseja disparar? ");
    
    // Lê a quantidade do teclado
    scanf("%d", &num_ordens);
    if (num_ordens <= 0) {
        printf("Numero invalido. Encerrando.\n");
        return 1;
    }

    printf("Disparando %d ordens em paralelo...\n\n", num_ordens);

    int i;
    // Cria um vetor (array) que guarda as "rédeas" de todas as threads criadas.
    // malloc aloca essa memória dinamicamente com base em quantas ordens pedimos.
    pthread_t *threads = malloc(num_ordens * sizeof(pthread_t));

    // Loop disparando as threads
    for (i = 0; i < num_ordens; i++) {
        // Aloca o ID separadamente no Heap.
        // CUIDADO: Se passássemos o endereço de '&i' direto para a thread,
        // a thread poderia ler o 'i' enquanto ele já mudou de valor no laço for!
        int *id = malloc(sizeof(int));
        
        // Pega um ID da fila com segurança e incrementa o próximo
        pthread_mutex_lock(&mutex_id);
        *id = proximo_id++;
        pthread_mutex_unlock(&mutex_id);
        
        // Cria a thread. Ela vai executar imediatamente a função "processar_ordem"
        // e nós lhe entregamos a caixinha com o "*id" como parâmetro.
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Após mandar todos trabalharem, a Thread Principal (main) faz um loop
    // dando "join" (esperar terminar) em cada uma das operárias.
    // Sem isso, o programa terminaria imediatamente e mataria todas as threads junto!
    for (i = 0; i < num_ordens; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Batch concluido.\n");

    // Libera a memória que pegamos emprestado do sistema (malloc) e destrói os cadeados
    free(threads);
    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    
    return 0; // Termina com sucesso!
}
