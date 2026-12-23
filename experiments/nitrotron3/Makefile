TARGET = nitrotron3-t3k-bass
APP_NAME = NitroTron3 T3K Bass
DSP_INCLUDES = -Iupstream/pedals/nitrotron3 -Iupstream/src/core/blocks -Iupstream/src/core/util
C_INCLUDES = $(DSP_INCLUDES)
include ../app.mk

# Check the checkout on every invocation, even if git preserved file times.
.PHONY: check-source
$(BUILD_DIR)/main.o: generated/dsp.inc
generated/dsp.inc: check-source
	python3 extract.py
