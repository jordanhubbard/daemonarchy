/* setsid(1): run a command in a new session. Omarchy's launchers start applications with it and the base system has none. */
#include <sys/types.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: setsid command [argument ...]\n");
		return (1);
	}
	if (getpgrp() == getpid()) {	/* a group leader cannot start a session */
		switch (fork()) {
		case -1:
			err(1, "fork");
		case 0:
			break;
		default:
			return (0);
		}
	}
	if (setsid() == -1)
		err(1, "setsid");
	execvp(argv[1], argv + 1);
	err(127, "%s", argv[1]);
}
