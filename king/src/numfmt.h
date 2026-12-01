/* KING v1 — turning fractional numbers into text exactly like the reference engine does.
 * "Shortest round-trip" digits (the fewest digits that read back as the same double), laid out with
 * the same rules as the reference: fixed notation for 1e-4 <= |x| < 1e16, otherwise exponent form
 * (`1e+16`, `1.5e-05`). QUEEN's own display rules (integral fractions shown as integers, §10.1) are
 * applied on top of this by the VM. */
#ifndef KING_NUMFMT_H
#define KING_NUMFMT_H

#include <stdbool.h>

#include "base.h"

bool fmt_double_repr(double d, StrBuf *out);

#endif
