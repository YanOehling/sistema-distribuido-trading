# Makefile — Grupo E — INE5645 UFSC 2026/1
CC = gcc
CFLAGS = -Wall -g
OUTDIR = compilados

all: $(OUTDIR) $(OUTDIR)/cotacao $(OUTDIR)/risco $(OUTDIR)/compras $(OUTDIR)/operacao

$(OUTDIR):
	mkdir -p $(OUTDIR)

$(OUTDIR)/cotacao: cotacao.c protocolo.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/risco: risco.c protocolo.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/compras: compras.c protocolo.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/operacao: operacao.c protocolo.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

clean:
	rm -rf $(OUTDIR)
