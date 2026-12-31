#include "std/string.b"

/*
 * Print unsigned integer
 */
b_printn(fp, n) {

	auto b[64], c;

	if (!n) {
		fputc('0', fp);
		return 0;
	}
	while (n) {
		b[c] = (n % 10) + '0';
		n = n / 10;
		c = c + 1;
	}
	while (c) {
		c = c - 1;
		fputc(b[c], fp);
	}
}

/*
 * Print formatted string
 */
b_vfprintf(fp, fmt, args) {

	auto i, c;
	while (c = b_strndx(fmt, 0)) {
		fmt = fmt + 1;
		if (c == '%') {
			c = b_strndx(fmt, 0);
			if (!c) return 0;
			fmt = fmt + 1;

			if (c == 'u') {

				b_printn(fp, args[i]);
				i = i + 1;
			}
			else if (c == 's') {

				fputs(args[i], fp);
				i = i + 1;
			}
			else fputc(c, fp);
		}
		else fputc(c, fp);
	}
}

b_printf(fmt, a, b, c, d, e, f) {

	auto args[6];

	args[0] = a;
	args[1] = b;
	args[2] = c;
	args[3] = d;
	args[4] = e;
	args[5] = f;

	b_vfprintf(stdout, fmt, args);
}
