#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*
 * EXERCÍCIO 2: PONTEIROS E ARITMÉTICA DE PONTEIROS
 * 
 * Objetivo: Trabalhar com ponteiros, aritmética de ponteiros e manipulação de strings.
 * 
 * Tarefas:
 * 1. Implemente count_characters() que conta caracteres em uma string usando ponteiros
 * 2. Implemente reverse_string() que inverte uma string sem usar funções prontas
 * 3. Implemente convert_uppercase() que converte uma string para maiúscula
 * 4. Implemente find_substring() que procura uma substring
 * 
 * Dicas:
 * - Use aritmética de ponteiros em vez de índices de array
 * - Lembre-se que strings terminam com '\0'
 * - Ponteiros podem ser comparados com operadores relacionais
 */

/*
 * TODO: Implemente contando cada caractere da string usando aritmética de ponteiros
 * Não use strlen() ou loops com índices - use apenas ponteiros
 */
int count_characters(const char *str) {
	// Sua implementação aqui
	return 0;
}

/*
 * TODO: Inverta a string no local (in-place)
 * Use dois ponteiros: um no início e outro no final
 * Não use arrays ou variáveis de índice
 */
void reverse_string(char *str) {
	// Sua implementação aqui
}

/*
 * TODO: Converta todos os caracteres para maiúscula
 * Use aritmética de ponteiros para percorrer a string
 */
void convert_uppercase(char *str) {
	// Sua implementação aqui
}

/*
 * TODO: Procure por uma substring e retorne um ponteiro para ela
 * Retorne NULL se não encontrar
 * Implemente manualmente sem usar strstr()
 */
char* find_substring(const char *str, const char *substr) {
	// Sua implementação aqui
	return NULL;
}

/*
 * TODO: Implemente - conta caracteres alfabéticos em uma string
 */
int count_alphabetic(const char *str) {
	// Sua implementação aqui
	return 0;
}

// Programa principal para testar
int main() {
	printf("=== Exercício 2: Ponteiros e Aritmética de Ponteiros ===\n\n");
	
	// Teste 1: Contar caracteres
	char text1[] = "Olá Mundo";
	printf("Teste 1: Contar caracteres\n");
	printf("String: \"%s\"\n", text1);
	printf("Total de caracteres: %d\n", count_characters(text1));
	printf("Caracteres alfabéticos: %d\n\n", count_alphabetic(text1));
	
	// Teste 2: Inverter string
	char text2[] = "C program";
	printf("Teste 2: Inverter string\n");
	printf("Original: \"%s\"\n", text2);
	reverse_string(text2);
	printf("Invertida: \"%s\"\n\n", text2);
	
	// Teste 3: Converter para maiúscula
	char text3[] = "programe em c";
	printf("Teste 3: Converter para maiúscula\n");
	printf("Original: \"%s\"\n", text3);
	convert_uppercase(text3);
	printf("Maiúscula: \"%s\"\n\n", text3);
	
	// Teste 4: Encontrar substring
	char text4[] = "O ponteiro é fundamental em C";
	printf("Teste 4: Encontrar substring\n");
	printf("String: \"%s\"\n", text4);
	
	char *pos = find_substring(text4, "mental");
	if (pos != NULL) {
		printf("Encontrou 'mental' em: \"%s\"\n", pos);
	} else {
		printf("Substring 'mental' não encontrada\n");
	}
	
	pos = find_substring(text4, "xyz");
	if (pos != NULL) {
		printf("Encontrou 'xyz' em: \"%s\"\n", pos);
	} else {
		printf("Substring 'xyz' não encontrada\n");
	}
	
	printf("\nPrograma finalizado com sucesso!\n");
	return 0;
}
