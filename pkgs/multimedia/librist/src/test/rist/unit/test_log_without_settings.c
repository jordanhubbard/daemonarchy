/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * A context created with no logging settings, in a process that never
 * called rist_logging_set(), must be able to log. */

#include "librist/librist.h"
#include <stdio.h>

int main(void)
{
	struct rist_ctx *sender = NULL;
	struct rist_ctx *receiver = NULL;

	if (rist_sender_create(&sender, RIST_PROFILE_MAIN, 0, NULL) != 0 ||
	    rist_receiver_create(&receiver, RIST_PROFILE_MAIN, NULL) != 0) {
		fprintf(stderr, "FAIL: context creation\n");
		return 1;
	}
	rist_destroy(sender);
	rist_destroy(receiver);
	printf("OK\n");
	return 0;
}
