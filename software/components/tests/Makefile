CXX ?= g++
CXXFLAGS := -std=c++14 -g -Wall -I.. -I../../filesystem -I../../infra -I../../system -I../../io/usb/tests
OUTPUT_DIR := output
CBM_NAME_TEXT_TEST := $(OUTPUT_DIR)/cbmNameTextTest

.PHONY: all cbm-name-text unpack clean

all: cbm-name-text unpack

cbm-name-text:
	mkdir -p $(OUTPUT_DIR)
	$(CXX) $(CXXFLAGS) cbm_name_text_test.cpp ../../io/usb/tests/host_test_main.cpp ../pattern.cc ../mystring.cc -o $(CBM_NAME_TEXT_TEST) && $(CBM_NAME_TEXT_TEST)

# unpack.c against tools/pack_blob.py: the ROMs the firmware packs, plus data
# that makes zlib use stored blocks (random), fixed codes (short) and long runs
UNPACK_TEST := $(OUTPUT_DIR)/unpackTest
UNPACK_DATA := ../../../roms/basic.bin ../../../roms/chars.bin ../../ModPlayer_16k/module.bin

unpack:
	mkdir -p $(OUTPUT_DIR)
	cc -std=gnu99 -g -Wall -fsanitize=address,undefined -I.. unpack_test.c ../unpack.c -o $(UNPACK_TEST)
	head -c 5000 /dev/urandom > $(OUTPUT_DIR)/random.bin
	printf 'Hello, hello, hello!' > $(OUTPUT_DIR)/short.bin
	head -c 70000 /dev/zero > $(OUTPUT_DIR)/zeros.bin
	set -e; args=""; for f in $(UNPACK_DATA) $(OUTPUT_DIR)/random.bin $(OUTPUT_DIR)/short.bin $(OUTPUT_DIR)/zeros.bin; do \
		p=$(OUTPUT_DIR)/$$(basename $$f).pk; python3 ../../../tools/pack_blob.py $$f $$p; args="$$args $$f $$p"; done; \
		$(UNPACK_TEST) $$args

clean:
	rm -rf $(OUTPUT_DIR)
