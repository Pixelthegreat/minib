/*
 * Get system endianness
 *
 * Returns 0 for little, 1 for big.
 */
b_getnd() {

	return *"H       " & 255 == 32;
}
