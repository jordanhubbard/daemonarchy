all: sqlcached.html sqlcached.1
	@echo All is well

sqlcached.html: sqlcached.txt
	asciidoc sqlcached.txt

sqlcached.1: sqlcached.txt
	a2x -f manpage sqlcached.txt

clean:
	rm -f sqlcached.1 sqlcached.html sqlcached.xml


