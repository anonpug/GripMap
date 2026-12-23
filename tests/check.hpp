// SPDX-License-Identifier: MPL-2.0
#ifndef GRIP_TESTS_CHECK_HPP
#define GRIP_TESTS_CHECK_HPP
#include <stdio.h>
#include <stdlib.h>
static unsigned checks_made = 0;
#define CHECK(x)                                                      \
  do {                                                                \
    ++checks_made;                                                    \
    if (!(x)) {                                                       \
      fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x); \
      exit(1);                                                        \
    }                                                                 \
  } while (0)
#endif
