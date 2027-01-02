OBJS=cbmbasic.o runtime.o plugin.o console.o

all: cbmbasic

cbmbasic: $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o cbmbasic $(OBJS)

clean:
	rm -f $(OBJS) cbmbasic

