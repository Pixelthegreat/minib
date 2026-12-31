#include "std/print.b"

main() {
	auto c[7], i;

	c[0] = "\e[31m"; /* Red */
	c[1] = "\e[32m"; /* Green */
	c[2] = "\e[33m"; /* Yellow */
	c[3] = "\e[34m"; /* Blue */
	c[4] = "\e[35m"; /* Purple */
	c[5] = "\e[36m"; /* Cyan */
	c[6] = "\e[37m"; /* White */

	while (i < 7) {
		b_printf("%sHello, world!\e[39m\n", c[i]);
		sleep(1);
		i = i + 1;
	}
}
