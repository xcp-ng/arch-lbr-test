#pragma once

#include "albr_private.h"

#define AASSERT_GOTO(x, label)                      \
	do {                                        \
		if (!(x)) {                         \
			acpr_err("Fail: %s\n", #x); \
			goto label;                 \
		}                                   \
	} while (0)

#define AASSERT(x) AASSERT_GOTO(x, aassert_fail)

typedef void (*albr_test)(void);

const albr_test albr_get_tests(int testno);
size_t albr_max_tests(void);
