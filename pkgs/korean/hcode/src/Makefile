PRG = a.out
INC = hcode.h h2Bcode.h h3Bcode.h h4Bcode.h
SRC = hcode.c conv.c in.c out.c mail.c
OBJ = $(SRC:.c=.o)

CFLAGS ?= -O
#CFLAGS = -g 
BINDIR = $HOME/bin

all: hcode

hcode : $(OBJ) $(INC) $(SRC)
	$(CC) -o hcode $(CFLAGS) $(OBJ)
hcode.o : hcode.c hcode.h
conv.o : conv.c hcode.h h2Bcode.h h4Bcode.h
in.o : in.c hcode.h h3Bcode.h
out.o : out.c hcode.h h3Bcode.h
mail.o : mail.c

clean:
	rm -f $(OBJ)
