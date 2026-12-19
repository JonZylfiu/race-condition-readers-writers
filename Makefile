CC     = gcc
CFLAGS = -Wall -Wextra -O2
LDLIBS = -pthread

race_condition: race_condition.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

run: race_condition
	./race_condition te_dyja

race: race_condition
	./race_condition race

zgjidhje: race_condition
	./race_condition zgjidhje

clean:
	rm -f race_condition

.PHONY: run race zgjidhje clean
