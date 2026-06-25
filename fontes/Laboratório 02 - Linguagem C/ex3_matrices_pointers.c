#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * EXERCÍCIO 3: PONTEIROS PARA PONTEIROS E MATRIZES DINÂMICAS
 * 
 * Objetivo: Trabalhar com ponteiros para ponteiros, alocação de matrizes dinâmicas
 *           e manipulação de dados bidimensionais.
 * 
 * Tarefas:
 * 1. Implemente allocate_matrix() que aloca uma matriz dinâmica usando ponteiros para ponteiros
 * 2. Implemente fill_matrix() que preenche a matriz com valores calculados
 * 3. Implemente calculate_sum() que calcula a soma de uma linha
 * 4. Implemente find_max() que encontra o valor máximo na matriz
 * 5. Implemente free_matrix() que libera a memória alocada
 * 
 * Dicas:
 * - Uma matriz é um "array de arrays", logo você precisa de um ponteiro para ponteiro
 * - int **matrix aponta para arrays de int*
 * - Lembre-se de liberar em ordem reversa: linhas primeiro, depois a matriz
 */

/*
 * TODO: Aloque uma matriz dinâmica com rows linhas e cols colunas
 * 
 * Passos:
 * 1. Aloque um array de ponteiros com tamanho 'rows' (matriz é um ponteiro para ponteiro)
 * 2. Para cada linha, aloque um array com 'cols' inteiros
 * 3. Verifique erros em cada alocação
 * 4. Retorne o ponteiro para a matriz (int**)
 * 
 * Retorna: ponteiro para ponteiro (matriz), ou NULL se falhar
 */
int** allocate_matrix(int rows, int cols) {
	// Sua implementação aqui
	return NULL;
}

/*
 * TODO: Preencha a matriz com valores calculados
 * 
 * Estratégia: para cada posição (i, j), armazene o valor: (i + 1) * (j + 1)
 * 
 * Exemplo para matriz 3x3:
 *  1  2  3
 *  2  4  6
 *  3  6  9
 */
void fill_matrix(int **matrix, int rows, int cols) {
	// Sua implementação aqui
}

/*
 * TODO: Calcule a soma de uma linha específica
 * 
 * Parâmetros:
 * - matrix: ponteiro para ponteiro (a matriz)
 * - row: qual linha calcular (0 até rows-1)
 * - cols: número de colunas
 * 
 * Retorno: soma de todos os elementos daquela linha
 */
int calculate_sum(int **matrix, int row, int cols) {
	// Sua implementação aqui
	return 0;
}

/*
 * TODO: Encontre o valor máximo em toda a matriz
 * 
 * Dica: percorra cada linha e cada coluna, comparando com um máximo
 */
int find_max(int **matrix, int rows, int cols) {
	// Sua implementação aqui
	return -1;
}

/*
 * TODO: Imprima a matriz formatada
 * 
 * Cada linha em uma linha do output
 * Cada coluna separada por espaço
 */
void print_matrix(int **matrix, int rows, int cols) {
	// Sua implementação aqui
}

/*
 * TODO: Libere TODA a memória alocada pela matriz
 * 
 * Passos (IMPORTANTE: ordem reversa de alocação):
 * 1. Libere cada linha (cada ponteiro dentro da matriz)
 * 2. Libere a matriz em si (o array de ponteiros)
 * 3. Defina o ponteiro para NULL (boa prática)
 * 
 * Dicas:
 * - Receba o endereço do ponteiro: int ***ptr_matrix (ponteiro para ponteiro para ponteiro)
 * - Assim você pode fazer *ptr_matrix = NULL dentro da função
 */
void free_matrix(int ***ptr_matrix, int rows) {
	// Sua implementação aqui
}

/*
 * TODO: Implemente - calcula a soma de todos os elementos da matriz
 */
int calculate_total_sum(int **matrix, int rows, int cols) {
	// Sua implementação aqui
	return 0;
}

// Programa principal para testar
int main() {
	printf("=== Exercício 3: Ponteiros para Ponteiros e Matrizes Dinâmicas ===\n\n");
	
	int rows = 4;
	int cols = 5;
	
	// Teste 1: Alocação e preenchimento
	printf("Teste 1: Alocação e preenchimento de matriz %dx%d\n", rows, cols);
	int **matrix = allocate_matrix(rows, cols);
	
	if (matrix == NULL) {
		printf("Erro ao alocar a matriz!\n");
		return 1;
	}
	
	fill_matrix(matrix, rows, cols);
	
	printf("Matriz alocada e preenchida:\n");
	print_matrix(matrix, rows, cols);
	printf("\n");
	
	// Teste 2: Soma de linha
	printf("Teste 2: Soma de cada linha\n");
	for (int i = 0; i < rows; i++) {
		int sum = calculate_sum(matrix, i, cols);
		printf("Soma da linha %d: %d\n", i, sum);
	}
	printf("\n");
	
	// Teste 3: Soma total
	printf("Teste 3: Soma total da matriz\n");
	int total = calculate_total_sum(matrix, rows, cols);
	printf("Soma total: %d\n\n", total);
	
	// Teste 4: Valor máximo
	printf("Teste 4: Valor máximo\n");
	int max = find_max(matrix, rows, cols);
	printf("Valor máximo: %d\n\n", max);
	
	// Teste 5: Liberar memória
	printf("Teste 5: Liberando memória...\n");
	free_matrix(&matrix, rows);
	printf("Memória liberada com sucesso!\n");
	
	printf("\nPrograma finalizado!\n");
	return 0;
}
