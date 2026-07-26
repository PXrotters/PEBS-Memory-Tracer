CC = gcc
CFLAGS = -O2

all: seq_read rand_write

seq_read: seq_read.c
	$(CC) $(CFLAGS) -o $@ $<

rand_write: rand_write.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f seq_read rand_write