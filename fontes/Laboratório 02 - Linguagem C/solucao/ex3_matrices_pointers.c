#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * SOLUÇÃO DO EXERCÍCIO 3: PONTEIROS PARA PONTEIROS E MATRIZES DINÂMICAS
 * 
 * Esta solução demonstra:
 * - Alocação de matrizes dinâmicas com ponteiros para ponteiros
 * - Acesso e manipulação de elementos bidimensionais
 * - Cálculos com matrizes
 * - Liberação segura de memória
 */

/*
 * Aloca uma matriz dinâmica com rows linhas e cols colunas
 * 
 * Estratégia:
 * 1. Aloca um array de ponteiros (as linhas)
 * 2. Aloca cada linha como um array de inteiros
 * 3. Verifica cada alocação
 */
int** allocate_matrix(int rows, int cols) {
	// Aloca array de ponteiros (ponteiro para ponteiro)
	int **matrix = (int **)malloc(rows * sizeof(int *));
	
	// Verifica se alocação foi bem-sucedida
	if (matrix == NULL) {
		printf("Erro: Falha ao alocar linhas da matriz!\n");
		return NULL;
	}
	
	// Aloca cada linha
	for (int i = 0; i < rows; i++) {
		// Aloca espaço para 'cols' inteiros
		matrix[i] = (int *)malloc(cols * sizeof(int));
		
		// Verifica se alocação foi bem-sucedida
		if (matrix[i] == NULL) {
			printf("Erro: Falha ao alocar linha %d!\n", i);
			
			// Libera as linhas já alocadas
			for (int j = 0; j < i; j++) {
				free(matrix[j]);
			}
			free(matrix);
			return NULL;
		}
	}
	
	return matrix;
}

/*
 * Preenche a matriz com valores calculados
 * Fórmula: matrix[i][j] = (i + 1) * (j + 1)
 */
void fill_matrix(int **matrix, int rows, int cols) {
	// Itera sobre cada linha
	for (int i = 0; i < rows; i++) {
		// Itera sobre cada coluna
		for (int j = 0; j < cols; j++) {
			// Calcula e armazena o valor
			matrix[i][j] = (i + 1) * (j + 1);
		}
	}
}

/*
 * Calcula a soma de uma linha específica da matriz
 */
int calculate_sum(int **matrix, int row, int cols) {
	int sum = 0;
	
	// Itera sobre cada elemento da linha
	for (int j = 0; j < cols; j++) {
		sum += matrix[row][j];
	}
	
	return sum;
}

/*
 * Encontra o valor máximo em toda a matriz
 */
int find_max(int **matrix, int rows, int cols) {
	// Inicializa com o primeiro elemento
	int max = matrix[0][0];
	
	// Itera sobre todas as linhas
	for (int i = 0; i < rows; i++) {
		// Itera sobre todas as colunas
		for (int j = 0; j < cols; j++) {
			// Compara com o máximo atual
			if (matrix[i][j] > max) {
				max = matrix[i][j];
			}
		}
	}
	
	return max;
}

/*
 * Imprime a matriz formatada
 * Cada linha em uma linha do output
 */
void print_matrix(int **matrix, int rows, int cols) {
	for (int i = 0; i < rows; i++) {
		printf("  ");
		
		// Imprime cada elemento da linha
		for (int j = 0; j < cols; j++) {
			printf("%3d", matrix[i][j]);  // Imprime com 3 caracteres de largura
			
			// Adiciona espaço entre colunas (exceto na última)
			if (j < cols - 1) {
				printf(" ");
			}
		}
		
		printf("\n");
	}
}

/*
 * Calcula a soma de todos os elementos da matriz
 */
int calculate_total_sum(int **matrix, int rows, int cols) {
	int total = 0;
	
	// Itera sobre cada linha
	for (int i = 0; i < rows; i++) {
		// Soma cada elemento
		for (int j = 0; j < cols; j++) {
			total += matrix[i][j];
		}
	}
	
	return total;
}

/*
 * Libera TODA a memória alocada pela matriz
 * 
 * Importante: recebe ponteiro para ponteiro para ponteiro (***)
 * para poder fazer matrix = NULL dentro da função
 */
void free_matrix(int ***ptr_matrix, int rows) {
	// Verifica se o ponteiro é válido
	if (*ptr_matrix == NULL) {
		printf("Aviso: matriz já é NULL\n");
		return;
	}
	
	int **matrix = *ptr_matrix;
	
	// Libera cada linha (em ordem reversa, boa prática)
	for (int i = rows - 1; i >= 0; i--) {
		if (matrix[i] != NULL) {
			free(matrix[i]);
			matrix[i] = NULL;
		}
	}
	
	// Libera o array de ponteiros
	free(matrix);
	
	// Define o ponteiro original como NULL
	*ptr_matrix = NULL;
	
	printf("  → Liberação de memória concluída\n");
}

// Programa principal para testar
int main() {
	printf("=== Exercício 3: Ponteiros para Ponteiros e Matrizes Dinâmicas (SOLUÇÃO) ===\n\n");
	
	int rows = 4;
	int cols = 5;
	
	// Teste 1: Alocação e preenchimento
	printf("Teste 1: Alocação e preenchimento de matriz %dx%d\n", rows, cols);
	int **matrix = allocate_matrix(rows, cols);
	
	if (matrix == NULL) {
		printf("Erro ao alocar a matriz!\n");
		return 1;
	}
	
	printf("  → Matriz alocada com sucesso\n");
	
	fill_matrix(matrix, rows, cols);
	printf("  → Matriz preenchida\n");
	
	printf("Conteúdo da matriz:\n");
	print_matrix(matrix, rows, cols);
	printf("\n");
	
	// Teste 2: Soma de linha
	printf("Teste 2: Soma de cada linha\n");
	for (int i = 0; i < rows; i++) {
		int sum = calculate_sum(matrix, i, cols);
		printf("  Soma da linha %d: %d\n", i, sum);
	}
	printf("\n");
	
	// Teste 3: Soma total
	printf("Teste 3: Soma total da matriz\n");
	int total = calculate_total_sum(matrix, rows, cols);
	printf("  Soma total: %d\n\n", total);
	
	// Teste 4: Valor máximo
	printf("Teste 4: Valor máximo\n");
	int max = find_max(matrix, rows, cols);
	printf("  Valor máximo: %d\n\n", max);
	
	// Teste 5: Liberar memória
	printf("Teste 5: Liberando memória...\n");
	free_matrix(&matrix, rows);
	
	// Verifica se matrix é realmente NULL
	if (matrix == NULL) {
		printf("  → Ponteiro matrix agora é NULL (correto!)\n");
	}
	
	printf("\nPrograma finalizado com sucesso!\n");
	return 0;
}
