#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

/*
 * EXERCÍCIO 4: THREADS COM PONTEIROS PARA FUNÇÕES
 * 
 * Objetivo: Trabalhar com ponteiros para funções, estruturas de dados compartilhadas
 *           entre threads e execução de diferentes operações em paralelo.
 * 
 * Tarefas:
 * 1. Implemente duas funções de trabalho: worker_increment() e worker_multiply()
 * 2. Defina a estrutura ThreadData que contém parâmetros para a thread
 * 3. Crie uma função genérica que aceita um ponteiro para função
 * 4. Implemente a função executor_task() que executa a função passada como argumento
 * 5. Crie threads passando diferentes funções como argumentos
 * 
 * Conceitos-chave:
 * - Ponteiro para função: tipo_retorno (*nome_ponteiro)(tipos_parametros)
 * - Estrutura para passar múltiplos parâmetros para thread
 * - Sincronização de dados compartilhados
 * 
 * Dicas:
 * - Uma função worker pode simplesmente fazer cálculos e armazenar resultado em ThreadData
 * - O ponteiro para função permite que a mesma thread execute diferentes operações
 * - Compile com: gcc -O2 -Wall -pthread -o ex4 ex4_threads_function_pointers.c
 */

// Estrutura para passar parâmetros para a thread
typedef struct ThreadData ThreadData;

struct ThreadData {
	int id;                    // Identificador da thread
	int value;                 // Valor de entrada para o cálculo
	int result;                // Resultado do cálculo
	void (*work_function)(ThreadData *);  // Ponteiro para função de trabalho
};

// Mutex para proteção de dados compartilhados
pthread_mutex_t mutex;

/*
 * TODO: Implemente uma função worker que incrementa
 * 
 * Assinatura: void worker_increment(ThreadData *data)
 * 
 * O que fazer:
 * 1. Incrementa data->value por 10
 * 2. Armazena o resultado em data->result
 * 3. Imprime mensagem informando o resultado
 * 
 * Exemplo: se value=5, result deverá ser 15
 */
void worker_increment(ThreadData *data) {
	// Sua implementação aqui
}

/*
 * TODO: Implemente uma função worker que multiplica
 * 
 * Assinatura: void worker_multiply(ThreadData *data)
 * 
 * O que fazer:
 * 1. Multiplica data->value por 3
 * 2. Armazena o resultado em data->result
 * 3. Imprime mensagem informando o resultado
 * 
 * Exemplo: se value=4, result deverá ser 12
 */
void worker_multiply(ThreadData *data) {
	// Sua implementação aqui
}

/*
 * TODO: Implemente uma função worker que calcula potência
 * 
 * Assinatura: void worker_power(ThreadData *data)
 * 
 * O que fazer:
 * 1. Calcula data->value elevado à potência 2 (quadrado)
 * 2. Armazena o resultado em data->result
 * 3. Imprime mensagem informando o resultado
 * 
 * Exemplo: se value=5, result deverá ser 25
 */
void worker_power(ThreadData *data) {
	// Sua implementação aqui
}

/*
 * TODO: Implemente a função executora de thread
 * 
 * Assinatura: void* executor_task(void *arg)
 * 
 * O que fazer:
 * 1. Faz casting de arg para ThreadData*
 * 2. Imprime mensagem de início da thread
 * 3. Chama a função de trabalho passada em data->work_function(data)
 * 4. Usa mutex para proteger impressões de status
 * 5. Imprime o resultado final
 * 6. Retorna NULL
 */
void* executor_task(void *arg) {
	// Sua implementação aqui
	return NULL;
}

// Programa principal
int main() {
	printf("=== Exercício 4: Threads com Ponteiros para Funções ===\n\n");
	
	// TODO: Inicialize o mutex
	// pthread_mutex_init(&mutex, NULL);
	
	pthread_t threads[3];
	ThreadData thread_data[3];
	
	printf("Teste 1: Criando 3 threads com diferentes funções de trabalho\n");
	printf("Thread 1 usará worker_increment\n");
	printf("Thread 2 usará worker_multiply\n");
	printf("Thread 3 usará worker_power\n\n");
	
	/*
	 * TODO: Configure as threads:
	 * 
	 * Para thread 0
	 *   - ID: 1
	 *   - Value: 10
	 *   - Funcao: worker_increment
	 * 
	 * Para thread 1
	 *   - ID: 2
	 *   - Value: 7
	 *   - Funcao: worker_multiply
	 * 
	 * Para thread 2
	 *   - ID: 3
	 *   - Value: 4
	 *   - Funcao: worker_power
	 */
	
	// TODO: Inicie as threads e aguarde todas terminarem com pthread_join
	
	// Imprime resumo dos resultados
	printf("\n--- Resumo dos resultados ---\n");
	for (int i = 0; i < 3; i++) {
		printf("Thread %d: valor inicial = %d, resultado = %d\n",
			thread_data[i].id, thread_data[i].value, thread_data[i].result);
	}
		
	/*
	 * TODO (Desafio Extra): 
	 * Crie as três threads utilizando um array de ponteiros para funções,
	 * depois crie 3 novas threads usando este array
	 */	
	
	printf("Programa finalizado com sucesso!\n");
	return 0;
}
