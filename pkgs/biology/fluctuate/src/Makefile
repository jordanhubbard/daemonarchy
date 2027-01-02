LIBS    = -lm
BINDIR  = ./bin

fluctuate : fluctuate.o fluc_modellike.o getdata.o plot.o wrap.o \
    coal_modellike.o
	$(CC) $(CFLAGS) fluctuate.o fluc_modellike.o getdata.o plot.o wrap.o \
    coal_modellike.o $(LIBS) -o fluctuate

clean :
	rm fluctuate.o fluc_modellike.o coal_modellike.o getdata.o plot.o wrap.o

fluctuate.o : fluctuate.c
	$(CC) $(CFLAGS) -c fluctuate.c

fluc_modellike.o : fluc_modellike.c
	$(CC) $(CFLAGS) -c fluc_modellike.c

coal_modellike.o : coal_modellike.c
	$(CC) $(CFLAGS) -c coal_modellike.c

getdata.o : getdata.c
	$(CC) $(CFLAGS) -c getdata.c

plot.o : plot.c
	$(CC) $(CFLAGS) -c plot.c

wrap.o : wrap.c
	$(CC) $(CFLAGS) -c wrap.c
