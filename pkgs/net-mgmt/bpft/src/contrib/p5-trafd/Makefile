# $Id: Makefile,v 1.2 2004/04/14 09:35:31 stas_degteff Exp $

MANDIR!=perl -V:man3dir | sed "s~.*'\(.*\)'.*~\1~"
DSTDIR!=perl -V:sitelib | sed "s~.*'\(.*\)'.*~\1~"

MAN=TrafD.3
MOD=TrafD.pm

all: $(MAN)
	@echo "==> TrafD savefile perl module"

install: $(MAN)
	@echo "==> TrafD savefile perl module"
	install -C $(MAN) $(MANDIR)
	install -C $(MOD) $(DSTDIR)

$(MAN): $(MOD)
	pod2man $> > $@

clean:
	@echo "==> TrafD savefile perl module"
	rm -f $(MAN)
