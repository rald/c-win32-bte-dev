# Classic MinGW32 Makefile for BTE Text Editor (GCC 6.3.0, -std=gnu99 -Os -s)

CC      := gcc
WINDRES := windres
TARGET  := bte.exe

CFLAGS  := -std=gnu99 -Os -Wall -Wextra -Wno-unused-parameter -DWIN32_LEAN_AND_MEAN -D_WIN32_IE=0x0500
LDFLAGS := -mwindows -s
LIBS    := -lcomctl32 -lcomdlg32 -luser32 -lgdi32 -lshell32 -lole32

SRC_DIR := src
OBJ_DIR := obj

SRCS := \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/model/document_model.c \
	$(SRC_DIR)/view/editor_view.c \
	$(SRC_DIR)/view/syntax_highlighter.c \
	$(SRC_DIR)/controller/editor_controller.c

OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
RES_OBJ := $(OBJ_DIR)/resources.o

.PHONY: all clean dirs

all: dirs $(TARGET)

dirs:
	@mkdir -p $(OBJ_DIR)/model $(OBJ_DIR)/view $(OBJ_DIR)/controller

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(RES_OBJ): $(SRC_DIR)/resources.rc $(SRC_DIR)/resource.h
	$(WINDRES) -i $(SRC_DIR)/resources.rc -I$(SRC_DIR) -O coff -o $@

$(TARGET): $(OBJS) $(RES_OBJ)
	$(CC) $(LDFLAGS) $^ -o $@ $(LIBS)

clean:
	@rm -rf $(OBJ_DIR) $(TARGET)
