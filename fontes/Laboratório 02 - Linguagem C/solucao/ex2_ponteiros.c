#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*
 * SOLUÇÃO DO EXERCÍCIO 2: PONTEIROS E ARITMÉTICA DE PONTEIROS
 * 
 * Esta solução demonstra:
 * - Aritmética de ponteiros em vez de índices
 * - Manipulação de strings com ponteiros
 * - Processamento de dados usando apenas aritmética de ponteiros
 */

// Conta caracteres usando aritmética de ponteiros
int count_characters(const char *str) {
	int count = 0;
	
	// Usa ponteiro para percorrer a string
	// Continua até encontrar o terminador '\0'
	while (*str != '\0') {
		count++;
		str++;  // Avança para o próximo caractere
	}
	
	return count;
}

// Inverte a string usando dois ponteiros
void reverse_string(char *str) {
	// Inicializa ponteiros no início e no final
	char *start = str;
	char *end = str;
	
	// Move 'end' para o último caractere (antes do '\0')
	while (*end != '\0') {
		end++;
	}
	end--;  // Volta um passo para sair do '\0'
	
	// Troca caracteres do início com o final
	// Continua enquanto start < end
	while (start < end) {
		// Troca os caracteres
		char temp = *start;
		*start = *end;
		*end = temp;
		
		// Move os ponteiros para o próximo par
		start++;
		end--;
	}
}

// Converte para maiúscula usando ponteiros
void convert_uppercase(char *str) {
	// Percorre cada caractere da string
	while (*str != '\0') {
		// Converte minúscula para maiúscula
		if (*str >= 'a' && *str <= 'z') {
			*str = *str - 'a' + 'A';
		}
		str++;  // Avança para o próximo caractere
	}
}

// Procura por uma substring e retorna um ponteiro para ela
char* find_substring(const char *str, const char *substr) {
	// Caso especial: substring vazia sempre "encontrada"
	if (*substr == '\0') {
		return (char *)str;
	}
	
	// Percorre cada posição da string principal
	while (*str != '\0') {
		// Tenta fazer match a partir desta posição
		const char *s1 = str;
		const char *s2 = substr;
		
		// Compara caractere por caractere
		while (*s1 != '\0' && *s2 != '\0' && *s1 == *s2) {
			s1++;
			s2++;
		}
		
		// Se chegou ao final da substring, encontrou!
		if (*s2 == '\0') {
			return (char *)str;
		}
		
		// Avança para a próxima posição
		str++;
	}
	
	// Não encontrou
	return NULL;
}

// Conta caracteres alfabéticos na string
int count_alphabetic(const char *str) {
	int count = 0;
	
	// Percorre a string
	while (*str != '\0') {
		// Verifica se é um caractere alfabético
		if ((*str >= 'a' && *str <= 'z') || (*str >= 'A' && *str <= 'Z')) {
			count++;
		}
		str++;
	}
	
	return count;
}

// Programa principal para testar
int main() {
	printf("=== Exercício 2: Ponteiros e Aritmética de Ponteiros (SOLUÇÃO) ===\n\n");
	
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
	
	// Teste adicional: substring no início
	pos = find_substring(text4, "O pont");
	if (pos != NULL) {
		printf("Encontrou 'O pont' em: \"%s\"\n", pos);
	} else {
		printf("Substring 'O pont' não encontrada\n");
	}
	
	printf("\nTodos os testes concluídos com sucesso!\n");
	printf("Observe que todas as funções usam aritmética de ponteiros.\n");
	
	return 0;
}
