#include "std/sys.b"

/*
 * Index a string
 */
b_strndx(s, i) {

	auto v;
	v = *(s + i);
	return b_getnd()? v >> 56: v & 255;
}
