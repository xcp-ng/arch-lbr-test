#pragma once

#include "albr_private.h"

#define AASSERT_GOTO(x, label)                                               \
	do {                                                                 \
		if (!(x)) {                                                  \
			acpr_err("Fail %s:%.4d %s\n", __FILE_NAME__, __LINE__, \
				 #x);                                        \
			goto label;                                          \
		}                                                            \
	} while (0)

#define AASSERT(x) AASSERT_GOTO(x, aassert_fail)

#define AASSERT_OP_GOTO(fmt, op, val, x, label)                                \
	do {                                                                   \
		__auto_type _val = (val);                                      \
		__auto_type _x = (x);                                          \
		if (!((_val)op(_x))) {                                         \
			acpr_err("Fail %s:%.4d %s (%" fmt " != %" fmt ")\n",     \
				 __FILE_NAME__, __LINE__, #val " " #op " " #x, \
				 _val, _x);                                    \
			goto label;                                            \
		}                                                              \
	} while (0)

#define AASSERT_EQ(fmt, val, x) AASSERT_OP_GOTO(fmt, ==, val, x, aassert_fail)
#define AASSERT_NE(fmt, val, x) AASSERT_OP_GOTO(fmt, !=, val, x, aassert_fail)

typedef void (*albr_test)(void);

const albr_test albr_get_tests(int testno);
size_t albr_max_tests(void);
