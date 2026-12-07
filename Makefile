CC = mpicc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
NP ?= 4

berkeley: berkeley_mpi.c
	$(CC) $(CFLAGS) -o berkeley berkeley_mpi.c -lm

run: berkeley
	mpirun --oversubscribe -np $(NP) ./berkeley $(ARGS)

test: berkeley
	bash testar.sh

clean:
	rm -f berkeley

.PHONY: run test clean
