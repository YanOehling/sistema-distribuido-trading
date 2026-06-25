#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * EXERCÍCIO 1: ALOCAÇÃO DINÂMICA DE MEMÓRIA
 * 
 * Objetivo: Implementar um sistema simples de gerenciamento de uma lista dinâmica.
 * 
 * Tarefas:
 * 1. Implemente a função criar_lista() que aloca memória para uma lista vazia
 * 2. Implemente adicionar_elemento() para adicionar números à lista
 * 3. Implemente imprimir_lista() para exibir todos os números
 * 4. Implemente liberar_lista() para liberar toda a memória alocada
 * 
 * Dicas:
 * - Use malloc() para alocar memória dinamicamente
 * - Use realloc() para redimensionar a lista quando necessário
 * - Sempre libere a memória com free() cuando terminar
 * - Verifique se malloc/realloc retornam NULL para detectar erros
 */

// Estrutura para representar uma lista dinâmica
typedef struct {
	int *data;		// ponteiro para array de inteiros
	int size;		// número de elementos atualmente na lista
	int capacity;	// quantidade de espaço alocado
} List;

/*
 * TODO: Implemente as seguintes funções
 */

// Cria uma lista vazia com capacidade inicial
// TODO: Aloque memória para a struct List
// TODO: Aloque memória inicial para *data (sugestão: capacidade inicial = 10)
// TODO: Inicialize size = 0
List* create_list() {
	// Sua implementação aqui
	return NULL;
}

// Adiciona um elemento ao final da lista
// Se a capacidade for excedida, use realloc() para expandir
void add_element(List *list, int value) {
	// Sua implementação aqui
}

// Imprime todos os elementos da lista
void print_list(List *list) {
	// Sua implementação aqui
}

// Libera toda a memória alocada pela lista
void free_list(List *list) {
	// Sua implementação aqui
}

// Programa principal para testar
int main() {
	printf("=== Exercício 1: Alocação Dinâmica de Memória ===\n\n");
	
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
	printf("\n");
	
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
	printf("\n");
	
	// Libera a memória
	printf("Liberando memória...\n");
	free_list(list);
	
	printf("Programa finalizado com sucesso!\n");
	return 0;
}
