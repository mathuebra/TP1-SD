CC = gcc
CFLAGS = -O2 -Wall -Wextra -pedantic -std=c11 -pthread

all: pipe_prod_cons pc_semaforos

pipe_prod_cons: pipe_prod_cons.c
	$(CC) $(CFLAGS) pipe_prod_cons.c -o pipe_prod_cons

pc_semaforos: pc_semaforos.c
	$(CC) $(CFLAGS) pc_semaforos.c -o pc_semaforos

clean:
	rm -f pipe_prod_cons pc_semaforos
	rm -rf resultados resultados_teste

.PHONY: all clean
