# Host tests of the pure logic: gcc and make, nothing else.
#
#   make -C firmware-zephyr/tests/host
#
# Built with the sanitizers: an overflow or an undefined behaviour fails a test
# even when the numbers come out right.

CC ?= gcc
CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Wshadow -Wstrict-prototypes -Werror \
	-fsanitize=address,undefined -fno-sanitize-recover=all
LIB := ../../lib
SRC := ../../src
BUILD := build

TESTS := test_gesture test_band test_light test_lipo test_link test_session test_vad test_note \
	test_store test_store_1mb test_tlog test_take test_recall test_clicks test_stuck test_counts test_daily

.PHONY: test clean

test: $(addprefix $(BUILD)/,$(TESTS))
	@for t in $(TESTS); do ./$(BUILD)/$$t || exit 1; done

$(BUILD)/test_gesture: test_gesture.c harness.h $(LIB)/gesture.c $(LIB)/gesture.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -o $@ test_gesture.c $(LIB)/gesture.c

$(BUILD)/test_link: test_link.c harness.h $(LIB)/link_proto.c $(LIB)/link_proto.h \
		../vectors/link_v1.txt | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -o $@ test_link.c $(LIB)/link_proto.c

$(BUILD)/test_session: test_session.c harness.h $(SRC)/session.c $(SRC)/session.h \
		$(LIB)/link_proto.c $(LIB)/link_proto.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_session.c $(SRC)/session.c \
		$(LIB)/link_proto.c

$(BUILD)/test_band: test_band.c harness.h $(SRC)/band.c $(SRC)/band.h $(LIB)/gesture.c \
		$(LIB)/gesture.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_band.c $(SRC)/band.c $(LIB)/gesture.c

$(BUILD)/test_light: test_light.c harness.h $(SRC)/light.c $(SRC)/light.h $(LIB)/link_proto.h \
		$(SRC)/lipo.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_light.c $(SRC)/light.c

$(BUILD)/test_lipo: test_lipo.c harness.h $(SRC)/lipo.c $(SRC)/lipo.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_lipo.c $(SRC)/lipo.c

$(BUILD)/test_vad: test_vad.c harness.h $(LIB)/vad.c $(LIB)/vad.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -o $@ test_vad.c $(LIB)/vad.c -lm

$(BUILD)/test_note: test_note.c harness.h $(LIB)/note.c $(LIB)/note.h ../vectors/note_v2.txt \
		| $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -o $@ test_note.c $(LIB)/note.c

$(BUILD)/test_store: test_store.c harness.h $(SRC)/store.c $(SRC)/store.h $(LIB)/note.c \
		$(LIB)/note.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_store.c $(SRC)/store.c $(LIB)/note.c

# The same store on the flash of the watch, half the size
$(BUILD)/test_store_1mb: test_store.c harness.h $(SRC)/store.c $(SRC)/store.h $(LIB)/note.c \
		$(LIB)/note.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -DSTORE_SECTORS=256U -o $@ test_store.c $(SRC)/store.c $(LIB)/note.c

$(BUILD)/test_tlog: test_tlog.c harness.h $(SRC)/tlog.c $(SRC)/tlog.h $(SRC)/store.h \
		$(LIB)/note.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_tlog.c $(SRC)/tlog.c

$(BUILD)/test_take: test_take.c harness.h $(SRC)/take.c $(SRC)/take.h $(LIB)/note.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(LIB) -I$(SRC) -o $@ test_take.c $(SRC)/take.c

$(BUILD)/test_recall: test_recall.c harness.h $(SRC)/recall.c $(SRC)/recall.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_recall.c $(SRC)/recall.c

$(BUILD)/test_clicks: test_clicks.c harness.h $(SRC)/clicks.c $(SRC)/clicks.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_clicks.c $(SRC)/clicks.c

$(BUILD)/test_stuck: test_stuck.c harness.h $(SRC)/stuck.c $(SRC)/stuck.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_stuck.c $(SRC)/stuck.c

$(BUILD)/test_counts: test_counts.c harness.h $(SRC)/counts.c $(SRC)/counts.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_counts.c $(SRC)/counts.c

$(BUILD)/test_daily: test_daily.c harness.h $(SRC)/daily.c $(SRC)/daily.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_daily.c $(SRC)/daily.c

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
