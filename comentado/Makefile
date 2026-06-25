# Makefile — comentado
# Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

CC = gcc
CFLAGS = -Wall -g

all: cotacao risco compras operacao

cotacao:  cotacao.c  protocolo.h
	$(CC) $(CFLAGS) -o $@ $<

risco:    risco.c    protocolo.h
	$(CC) $(CFLAGS) -o $@ $<

compras:  compras.c  protocolo.h
	$(CC) $(CFLAGS) -o $@ $<

operacao: operacao.c protocolo.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

clean:
	rm -f cotacao risco compras operacao
