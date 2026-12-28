# Host tests of the cart reader firmware: make && ./test_reader && ./test_backup && ./test_pads && ./test_usb_pads
CFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter -I../firmware/src
FW = ../firmware/src
all: test_reader test_backup test_pads test_usb_pads mkframe
test_reader: test_reader.c mock_bus.c $(FW)/cart.c $(FW)/link.c
	$(CC) $(CFLAGS) -o $@ $^
test_backup: test_backup.c $(FW)/backup.c $(FW)/cart.c mock_bus.c stub_db.c
	$(CC) $(CFLAGS) -o $@ $^
test_pads: test_pads.c $(FW)/pads.c $(FW)/link.c
	$(CC) $(CFLAGS) -ffunction-sections -Wl,--gc-sections -o $@ $^
test_usb_pads: test_usb_pads.c $(FW)/usb_pads.c $(FW)/pads.c
	$(CC) $(CFLAGS) -o $@ $^
# the real firmware and database against a model cart built from a .nes file: ./mkframe game.nes out.frame
mkframe: mkframe.c mock_bus.c $(FW)/cart.c $(FW)/link.c $(FW)/cartdb.c
	$(CC) $(CFLAGS) -o $@ $^
clean:
	rm -f test_reader test_backup test_pads test_usb_pads mkframe
