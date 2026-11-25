# Smart Campus Parking System - Makefile
CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g -Iinclude -Ilib
LDFLAGS = -lws2_32

SRC     = src/main.c src/server.c src/parking.c src/utils.c src/persistence.c src/queue.c lib/mongoose.c
OBJ     = $(SRC:.c=.o)
TARGET  = parking_server.exe

TEST_SRC = tests/test_parking.c src/parking.c src/utils.c src/persistence.c
TEST_EXE = test_parking.exe

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

test: $(TEST_EXE)
	./$(TEST_EXE)

$(TEST_EXE): $(TEST_SRC)
	$(CC) $(CFLAGS) $^ -o $@

clean:
	-del /Q src\*.o lib\*.o $(TARGET) $(TEST_EXE) $(CONCURRENCY_TEST_EXE) 2>nul

.PHONY: all test clean

# Phase 4 concurrency stress test (100 callers competing for one slot)
CONCURRENCY_TEST_EXE = test_concurrency.exe
concurrency-test:
	$(CC) $(CFLAGS) -D_XOPEN_SOURCE=700 tests/test_concurrency.c src/parking.c src/utils.c -o $(CONCURRENCY_TEST_EXE) -pthread
	./$(CONCURRENCY_TEST_EXE)
