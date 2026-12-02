CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O2
CPPFLAGS = -I../../include -I../../src/dsp -I../../src/engine -DAVAS_ENABLE_SOUND
OUT = ../../build/host
DSP = $(wildcard ../../src/dsp/*.c)
SINK = ../../src/engine/sink.c ../../src/engine/sound_sink.c
CASES = $(wildcard package_*.c)
RUN = $(OUT)/host-tests

.PHONY: test foundation
test: $(RUN)
	$(RUN) $(CASE)

foundation: $(RUN)
	$(RUN) foundation

$(RUN): runner.c test.h $(CASES) $(DSP) $(SINK) $(wildcard ../../src/dsp/*.h ../../include/*.h ../../src/engine/*.h)
	mkdir -p $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread runner.c $(CASES) $(DSP) $(SINK) -lm -o $@
