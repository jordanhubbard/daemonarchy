AUTOMAKE_OPTIONS = 1.4 

MAINTAINERCLEANFILES = Makefile.in
EXTRA_DIST = art/* *.h

LDFLAGS = -L$(top_srcdir)/src
INCLUDES = -I$(top_srcdir) -I.
CFLAGS = -Wall -ggdb3

bin_PROGRAMS = tetradraw tetraview

tetradraw_SOURCES = block.c editor.c interface.c internal.c load.c multidraw.c \
 network.c options_io.c sauce.c save.c term.c tetradraw.c 


tetradraw_LDADD = -lncurses -lmenu

tetraview_SOURCES = editor.c interface.c internal.c load.c network.c \
	multidraw.c options_io.c block.c sauce.c term.c tetraview.c

tetraview_LDADD = -lncurses -lmenu
