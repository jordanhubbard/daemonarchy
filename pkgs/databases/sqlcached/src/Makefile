MYCFLAGS= ${CFLAGS} -DSQLITE3
MYLDFLAGS= ${LDFLAGS} -lsqlite3

all: sqlcached sc_client sc_client_bench libsqlcached_client.so libsqlcached_client.a
	

install: sqlcached
	cp sqlcached /usr/local/bin
	cp FreeBSD/sqlcached /usr/local/etc/rc.d

sqlcached: server.o server_protocol.o
	cc -o sqlcached server.o server_protocol.o ${MYLDFLAGS} -lc

server.o: server.c common.h
	cc -o server.o -c server.c ${MYCFLAGS}

server_protocol.o: server_protocol.c common.h
	cc -o server_protocol.o -c server_protocol.c ${MYCFLAGS}

sc_client: client.o sqlcached_client.o
	cc -o sc_client client.o sqlcached_client.o ${MYLDFLAGS} -lreadline -lncurses

client.o: client.c common.h
	cc -o client.o -c client.c ${MYCFLAGS}

sqlcached_client.o: sqlcached_client.c sqlcached_client.h
	cc -fPIC -o sqlcached_client.o -c sqlcached_client.c ${MYCFLAGS}

libsqlcached_client.so: sqlcached_client.o
	ld -shared -o libsqlcached_client.so sqlcached_client.o

libsqlcached_client.a: sqlcached_client.o
	ar qs libsqlcached_client.a sqlcached_client.o

sc_client_bench: client_bench.o common.h sqlcached_client.o
	cc -o sc_client_bench client_bench.o sqlcached_client.o ${MYLDFLAGS}

client_bench.o: client_bench.c common.h sqlcached_client.h
	cc -o client_bench.o -c client_bench.c ${MYCFLAGS}

sqlite_bench: sqlite_bench.c
	cc -o sqlite_bench sqlite_bench.c ${MYCFLAGS} ${MYLDFLAGS} -lsqlite

sqlite3_bench: sqlite3_bench.c
	cc -o sqlite3_bench sqlite3_bench.c ${MYCFLAGS} ${MYLDFLAGS} -lsqlite3

clean:
	rm -f *.o *.gmon sqlcached sc_client sc_client_bench sqlite_bench sqlite3_bench libsqlcached_client.so libsqlcached_client.a
	rm -f clients/*.pyc

