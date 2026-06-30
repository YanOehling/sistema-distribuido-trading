# Makefile — Grupo E — INE5645 UFSC 2026/1
CC = gcc
CFLAGS = -Wall -g
OUTDIR = bin

all: $(OUTDIR) $(OUTDIR)/cotacao $(OUTDIR)/risco $(OUTDIR)/compras $(OUTDIR)/splitter-agg $(OUTDIR)/operacao

$(OUTDIR):
	mkdir -p $(OUTDIR)

$(OUTDIR)/cotacao: cotacao.c config.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/risco: risco.c config.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/compras: compras.c config.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/splitter-agg: splitter-agg.c config.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

$(OUTDIR)/operacao: operacao.c config.h
	$(CC) $(CFLAGS) -lpthread -o $@ $<

clean:
	rm -rf $(OUTDIR)
