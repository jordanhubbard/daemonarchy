CC=cc
COPT=-O3

BINDIR=/usr/local/bin

SRCS=yell.c
OBJS=yell

default:
	@echo "use 'make install' or 'make deinstall'" 

install:
	@echo "installing YeLL! ..."
	@$(CC) $(COPT) -o $(OBJS) $(SRCS)
	@mv $(OBJS) $(BINDIR)
	@chown root $(BINDIR)/$(OBJS)
	@chmod 4110 $(BINDIR)/$(OBJS)
	@echo "type 'yell' to yell somebody" 

deinstall:
	@echo "deinstalling YeLL! ..."
	@rm -f $(BINDIR)/$(OBJS)
