#include "std/print.b"

main() {
	auto i, a;
	i = 1;
	while (i < 101) {
		a = 0;
		if (i % 3 == 0) {
			b_printf("Fizz");
			a = 1;
		}
		if (i % 5 == 0) {
			b_printf("Buzz");
			a = 1;
		}
		if (!a) b_printf("%u", i);
		putchar('\n');

		i = i + 1;
	}
}
