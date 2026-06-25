#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

/*
 * SOLUÇÃO DO EXERCÍCIO 4: THREADS COM PONTEIROS PARA FUNÇÕES
 * 
 * Esta solução demonstra:
 * - Uso de ponteiros para funções
 * - Estruturas para passar múltiplos parâmetros entre threads
 * - Execução de diferentes operações em paralelo
 * - Sincronização com mutexes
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
 * Função worker que incrementa o valor
 */
void worker_increment(ThreadData *data) {
	// Incrementa o valor por 10
	data->result = data->value + 10;
}

/*
 * Função worker que multiplica o valor
 */
void worker_multiply(ThreadData *data) {
	// Multiplica o valor por 3
	data->result = data->value * 3;
}

/*
 * Função worker que calcula a potência (quadrado)
 */
void worker_power(ThreadData *data) {
	// Calcula o quadrado do valor
	data->result = data->value * data->value;
}

/*
 * Função executor de thread
 * 
 * Esta função:
 * 1. Recebe um ponteiro para ThreadData
 * 2. Chama a função de trabalho passada como argumento
 * 3. Usa mutex para sincronizar a impressão
 */
void* executor_task(void *arg) {
	// Faz casting do argumento para ThreadData*
	ThreadData *data = (ThreadData *)arg;
	
	// Mensagem de início (protegida por mutex)
	pthread_mutex_lock(&mutex);
	printf("Thread %d iniciada com valor: %d\n", data->id, data->value);
	pthread_mutex_unlock(&mutex);
	
	// Simula um pouco de trabalho
	usleep(100000);  // 100 milissegundos
	
	// Chama a função de trabalho passada como argumento
	if (data->work_function != NULL) {
		data->work_function(data);
	}
	
	// Mensagem de conclusão (protegida por mutex)
	pthread_mutex_lock(&mutex);
	printf("Thread %d finalizada: %d -> %d\n", data->id, data->value, data->result);
	pthread_mutex_unlock(&mutex);
	
	return NULL;
}

// Programa principal
int main() {
	printf("=== Exercício 4: Threads com Ponteiros para Funções (SOLUÇÃO) ===\n\n");
	
	// Inicializa o mutex
	pthread_mutex_init(&mutex, NULL);
	
	pthread_t threads[3];
	ThreadData thread_data[3];
	
	printf("Teste 1: Criando 3 threads com diferentes funções de trabalho\n");
	printf("Thread 1 usará worker_increment (valor + 10)\n");
	printf("Thread 2 usará worker_multiply (valor * 3)\n");
	printf("Thread 3 usará worker_power (valor²)\n\n");
	
	// Configura thread 1 com worker_increment
	thread_data[0].id = 1;
	thread_data[0].value = 10;
	thread_data[0].result = 0;
	thread_data[0].work_function = worker_increment;
	
	// Configura thread 2 com worker_multiply
	thread_data[1].id = 2;
	thread_data[1].value = 7;
	thread_data[1].result = 0;
	thread_data[1].work_function = worker_multiply;
	
	// Configura thread 3 com worker_power
	thread_data[2].id = 3;
	thread_data[2].value = 4;
	thread_data[2].result = 0;
	thread_data[2].work_function = worker_power;
	
	// Cria as threads
	for (int i = 0; i < 3; i++) {
		pthread_create(&threads[i], NULL, executor_task, &thread_data[i]);
	}
	
	// Aguarda todas as threads terminarem
	for (int i = 0; i < 3; i++) {
		pthread_join(threads[i], NULL);
	}
	
	// Imprime resumo dos resultados
	printf("\n--- Resumo dos resultados ---\n");
	for (int i = 0; i < 3; i++) {
		printf("Thread %d: valor inicial = %d, resultado = %d\n",
			thread_data[i].id, thread_data[i].value, thread_data[i].result);
	}
	
	printf("\n--- Extra: Array de funções workers ---\n");
	printf("Criando as 3 threads usando um array de ponteiros para funções\n\n");
	// void (*workers[])(ThreadData *) = { worker_increment, worker_multiply, worker_power };
	
	// Define um array de ponteiros para funções
	void (*workers[])(ThreadData *) = {
		worker_increment,
		worker_multiply,
		worker_power
	};
	
	// Cria novas threads usando o array
	pthread_t threads2[3];
	ThreadData thread_data2[3];
	
	for (int i = 0; i < 3; i++) {
		thread_data2[i].id = 10 + i + 1;
		thread_data2[i].value = (i + 1) * 5;
		thread_data2[i].result = 0;
		thread_data2[i].work_function = workers[i];
		
		pthread_create(&threads2[i], NULL, executor_task, &thread_data2[i]);
	}
	
	// Aguarda as novas threads
	for (int i = 0; i < 3; i++) {
		pthread_join(threads2[i], NULL);
	}
	
	// Imprime resultados do segundo teste
	printf("\n--- Resumo do Teste 2 ---\n");
	for (int i = 0; i < 3; i++) {
		printf("Thread %d: valor inicial = %d, resultado = %d\n",
			thread_data2[i].id, thread_data2[i].value, thread_data2[i].result);
	}
	
	// Destrói o mutex
	pthread_mutex_destroy(&mutex);
	
	printf("\nPrograma finalizado com sucesso!\n");
	return 0;
}
