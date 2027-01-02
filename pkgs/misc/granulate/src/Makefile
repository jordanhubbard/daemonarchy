# This makefile should not exist as such.  There should be a configure script.

CC =  gcc
CFLAGS = -O2 -Wall -Wstrict-prototypes 
LDFLAGS =        
OBJS = granulate.o

all : granulate

srp : $(OBJS) 
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

clean :  
	rm -f *.o granulate

$(OBJS) : granulate.c 
	$(CC) -c granulate.c 

