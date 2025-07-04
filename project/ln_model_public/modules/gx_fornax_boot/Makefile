# DEBUG := -DDEBUG
DEBUG := -DDEBUG

OUTPUT = bootx

UART_PROTOCOL_VERSION := "\"V1.1.0\""

VERSION := -DUART_PROTOCOL_VERSION=$(UART_PROTOCOL_VERSION)
C_FLAGS := -Wall -O2 -g -Wno-unused-result

SRC := $(wildcard *.c)
SRC += $(wildcard ./uart/*.c)
SRC += $(wildcard ./porting/*.c)
SRC += $(wildcard ./common/*.c)

INCLUDE += -I ./include -I ./porting/libusb

LIB := -L -lpthread

OBJ := $(SRC:.c=.o)

all: $(OUTPUT)

$(OUTPUT): $(OBJ)
	@echo "Linking..."
	@echo "gcc $(C_FLAGS) $(INCLUDE) $(OBJ) $(LIB) $(DEBUG) $(VERSION) -o $(OUTPUT)"
	@gcc $(C_FLAGS) $(INCLUDE) $(OBJ) $(LIB) $(DEBUG) $(VERSION) -o $(OUTPUT)
	@echo "Size:"
	@size $(OUTPUT)
	@echo "Output: $(OUTPUT)"

%.o: %.c
	@echo "gcc $(C_FLAGS) $(INCLUDE) -c $< -o $@"
	@gcc $(C_FLAGS) $(INCLUDE) -c $< -o $@

clean:
	rm -f $(OUTPUT) $(OBJ)
