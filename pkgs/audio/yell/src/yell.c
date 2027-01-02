/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2002-2026, Emanuel Haupt
 * See the LICENSE file for the full license text.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <dev/speaker/speaker.h>
#include <string.h>
#include "yell.h"

void play(char *playstring)
{
        int handle;

        handle=open(DEV_SPEAKER, O_WRONLY);

        if (handle >= 0)
        {
                write(handle, playstring, strlen(playstring));
		close(handle);
        }
}

int main(void)
{
	play(PLAYTUNE);
	
	return EXIT_SUCCESS;
}
