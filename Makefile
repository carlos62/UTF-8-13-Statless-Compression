CC      = gcc
CFLAGS  = -O3 -Wall -Wextra -Werror -std=c11
LDFLAGS =

LIB_SRC = utfc.c
LIB_OBJ = $(LIB_SRC:.c=.o)

TARGETS = Test Test_hex_dump

.PHONY: all run run_hex clean

all: $(TARGETS)

Test: Test.o $(LIB_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

Test_hex_dump: Test_hex_dump.o $(LIB_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c utfc.h
	$(CC) $(CFLAGS) -c $< -o $@

run: Test
	./Test

run_hex: Test_hex_dump
	./Test_hex_dump

clean:
	rm -f $(TARGETS) *.o
