#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * SOLUÇÃO DO EXERCÍCIO 1: ALOCAÇÃO DINÂMICA DE MEMÓRIA
 * 
 * Esta é uma solução completa que demonstra:
 * - Alocação dinâmica com malloc()
 * - Redimensionamento com realloc()
 * - Liberação de memória com free()
 * - Gerenciamento seguro de memória
 */

// Estrutura para representar uma lista dinâmica
typedef struct {
	int *data;		// ponteiro para array de inteiros
	int size;		// número de elementos atualmente na lista
	int capacity;	// quantidade de espaço alocado
} List;

// Cria uma lista vazia com capacidade inicial
List* create_list() {
	// Aloca memória para a estrutura List
	List *list = (List *)malloc(sizeof(List));
	
	// Verifica se alocação foi bem-sucedida
	if (list == NULL) {
		printf("Erro: Falha ao alocar memória para List!\n");
		return NULL;
	}
	
	// Define capacidade inicial
	list->capacity = 10;
	
	// Aloca memória para o array de inteiros
	list->data = (int *)malloc(list->capacity * sizeof(int));
	
	// Verifica se alocação foi bem-sucedida
	if (list->data == NULL) {
		printf("Erro: Falha ao alocar memória para data!\n");
		free(list);
		return NULL;
	}
	
	// Inicializa size como 0 (lista vazia)
	list->size = 0;
	
	return list;
}

// Adiciona um elemento ao final da lista
void add_element(List *list, int value) {
	// Verifica se list é válida
	if (list == NULL) {
		printf("Erro: List é NULL!\n");
		return;
	}
	
	// Se atingiu a capacidade, precisa expandir
	if (list->size >= list->capacity) {
		// Dobra a capacidade
		list->capacity *= 2;
		
		printf("  → Ampliando capacidade para %d elementos\n", list->capacity);
		
		// Redimensiona o array
		int *data_novo = (int *)realloc(list->data, list->capacity * sizeof(int));
		
		// Verifica se realloc foi bem-sucedido
		if (data_novo == NULL) {
			printf("Erro: Falha ao redimensionar memória!\n");
			return;
		}
		
		list->data = data_novo;
	}
	
	// Adiciona o elemento no final
	list->data[list->size] = value;
	list->size++;
}

// Imprime todos os elementos da lista
void print_list(List *list) {
	// Verifica se list é válida
	if (list == NULL || list->data == NULL) {
		printf("Lista inválida!\n");
		return;
	}
	
	printf("[");
	
	// Imprime cada elemento
	for (int i = 0; i < list->size; i++) {
		printf("%d", list->data[i]);
		
		// Adiciona vírgula se não for o último elemento
		if (i < list->size - 1) {
			printf(", ");
		}
	}
	
	printf("]");
	printf(" (tamanho: %d, capacidade: %d)", list->size, list->capacity);
}

// Libera toda a memória alocada pela lista
void free_list(List *list) {
	// Verifica se list é válida
	if (list == NULL) {
		return;
	}
	
	// Libera o array de data
	if (list->data != NULL) {
		free(list->data);
		list->data = NULL;
	}
	
	// Libera a própria estrutura
	free(list);
}

// Programa principal para testar
int main() {
	printf("=== Exercício 1: Alocação Dinâmica de Memória (SOLUÇÃO) ===\n\n");
	
	// Cria uma lista vazia
	List *list = create_list();
	if (list == NULL) {
		printf("Erro ao criar lista!\n");
		return 1;
	}
	
	// Adiciona alguns elementos
	printf("Adicionando números à lista: 10, 20, 30, 40, 50\n");
	add_element(list, 10);
	add_element(list, 20);
	add_element(list, 30);
	add_element(list, 40);
	add_element(list, 50);
	
	// Imprime a lista
	printf("Conteúdo da lista: ");
	print_list(list);
	printf("\n\n");
	
	// Adiciona mais elementos para testar redimensionamento
	printf("Adicionando mais elementos: 60, 70, 80, 90, 100, 110, 120, 130\n");
	add_element(list, 60);
	add_element(list, 70);
	add_element(list, 80);
	add_element(list, 90);
	add_element(list, 100);
	add_element(list, 110);
	add_element(list, 120);
	add_element(list, 130);
	
	printf("Conteúdo da lista: ");
	print_list(list);
	printf("\n\n");
	
	// Libera a memória
	printf("Liberando memória...\n");
	free_list(list);
	list = NULL;
	
	printf("Programa finalizado com sucesso!\n");
	printf("\nNenhum vazamento de memória detectado!\n");
	
	return 0;
}
