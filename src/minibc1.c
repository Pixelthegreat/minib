#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

static const char *s_input_path;
static const char *s_output_path;
static char s_path[1024];

#define MAX_LOCALS 32
static uint64_t s_locals[MAX_LOCALS];
static size_t s_local_count;

static size_t s_iota = 0;

/* print error */
static FILE *s_read_fp;
static FILE *s_write_fp;
static long s_line = 1;

static void print_error(long line, const char *format, ...) {

	if (line > 0)
		fprintf(
			stderr,
			"\e[31mError:%s:%ld:\e[39m ",
			s_path, line
		);
	else
		fprintf(stderr, "\e[31mError:\e[39m ");
	va_list args;
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);

	fputc('\n', stderr);
}

/* get token */
enum {
	TOKEN_NONE = 0,
	TOKEN_NUMBER,
	TOKEN_IDENTIFIER,
	TOKEN_DIRECTIVE,
	TOKEN_STRING,
	TOKEN_CHARACTER,
	TOKEN_SYMBOL,
	TOKEN_EOF,

	TOKEN_COUNT,
};
#define TOKEN_SIZE 256
static int s_cc = 1;
static char s_token[TOKEN_SIZE];
static int s_token_type;

static const char *s_number =
	"0123456789";
static const char *s_identifier =
	"abcdefghijklmnopqrstuvwxyz"
	"ABCDEFGHIJKLMNOPQRSTUVWXYZ"
	"0123456789_";

static void advance(void) {

	if (!s_cc) return;

	s_cc = fgetc(s_read_fp);

	if (s_cc == '\n') s_line++;
	else if (s_cc == EOF) s_cc = 0;
}

static int get_token(void) {

	memset(s_token, 0, TOKEN_SIZE);

	if (s_token_type == TOKEN_EOF)
		return 0;

	s_token_type = 0;
	while (!s_token_type) {

		/* whitespace */
		while (s_cc && strchr(" \r\t\n", s_cc))
			advance();

		if (!s_cc)
			s_token_type = TOKEN_EOF;

		/* comment or "/" */
		else if (s_cc == '/') {

			advance();
			if (s_cc == '/') {

				advance();
				while (!strchr("\n", s_cc))
					advance();
			}
			else if (s_cc == '*') {

				advance();
				while (1) {

					int cc = s_cc;
					advance();

					if (cc == '*' && s_cc == '/') {

						advance();
						break;
					}
				}
			}
			else {
				s_token[0] = '/';
				s_token_type = TOKEN_SYMBOL;
			}
		}

		/* number */
		else if (strchr(s_number, s_cc)) {

			size_t size = 0;
			while (s_cc && strchr(s_number, s_cc)) {

				if (size < TOKEN_SIZE-1)
					s_token[size++] = s_cc;
				advance();
			}
			s_token_type = TOKEN_NUMBER;
		}

		/* identifier */
		else if (strchr(s_identifier, s_cc)) {

			size_t size = 0;
			while (s_cc && strchr(s_identifier, s_cc)) {

				if (size < TOKEN_SIZE-1)
					s_token[size++] = s_cc;
				advance();
			}
			s_token_type = TOKEN_IDENTIFIER;
		}

		/* directive */
		else if (s_cc == '#') {

			advance();

			char buffer[sizeof(s_path)];

			size_t count = 0;
			while (!strchr(" \t\r\n", s_cc)) {

				if (count < sizeof(buffer)-1)
					buffer[count++] = s_cc;
				advance();
			}
			buffer[count] = 0;

			if (!!strcmp(buffer, "line")) {

				print_error(
					s_line,
					"Unrecognized directive '%s'",
					buffer
				);
				return -1;
			}
			while (s_cc && strchr(" \t\r", s_cc))
				advance();

			long line = 0;
			while (s_cc && strchr("0123456789", s_cc)) {

				line = line * 10 + (long)(s_cc - '0');
				advance();
			}
			while (s_cc && strchr(" \t\r", s_cc))
				advance();

			count = 0;
			while (!strchr("\n", s_cc)) {

				if (count < sizeof(buffer)-1)
					buffer[count++] = s_cc;
				advance();
			}
			buffer[count] = 0;

			strcpy(s_path, buffer);
			s_line = line;
		}

		/* string */
		else if (s_cc == '"') {

			advance();

			size_t size = 0;
			while (!strchr("\"\n", s_cc)) {

				int cc = s_cc;
				advance();

				if (cc == '\\') {

					if (!s_cc) {

						print_error(
							s_line,
							"Expected escape character"
						);
						return -1;
					}
					cc = s_cc;
					advance();

					switch (cc) {
						case 'n': cc = '\n'; break;
						case 'r': cc = '\r'; break;
						case 't': cc = '\t'; break;
						case 'e': cc = '\x1b'; break;
					}
				}
				if (size < TOKEN_SIZE-1)
					s_token[size++] = cc;
			}
			if (s_cc != '"') {

				print_error(
					s_line,
					"Expected '\"'"
				);
				return -1;
			}
			advance();
			s_token_type = TOKEN_STRING;
		}

		/* character literal */
		else if (s_cc == '\'') {

			advance();

			if (strchr("'", s_cc)) {

				print_error(
					s_line,
					"Expected character"
				);
				return -1;
			}
			int cc = s_cc;
			advance();

			if (cc == '\\') {

				cc = s_cc;
				advance();

				switch (cc) {
					case 'n': cc = '\n'; break;
					case 'r': cc = '\r'; break;
					case 't': cc = '\t'; break;
					case 'e': cc = '\x1b'; break;
				}
			}
			if (s_cc != '\'') {

				print_error(
					s_line,
					"Expected `'`"
				);
				return -1;
			}
			advance();

			s_token[0] = (char)cc;
			s_token_type = TOKEN_CHARACTER;
		}

		/* "=", "<", ">", "==", "<<" or ">>" */
		else if (strchr("=<>", s_cc)) {

			int cc = s_cc;
			advance();

			s_token[0] = cc;
			if (s_cc == cc) {

				s_token[1] = cc;
				advance();
			}
			s_token_type = TOKEN_SYMBOL;
		}

		/* single character */
		else if (strchr("+-*/%|&^!,?()[]{};:", s_cc)) {

			s_token[0] = s_cc;
			s_token_type = TOKEN_SYMBOL;
			advance();
		}

		/* error */
		else {
			print_error(
				s_line,
				"Unrecognized character '%c'",
				s_cc
			);
			return -1;
		}
	}
	return 0;
}

/* match token */
static bool match(int type, const char *value) {

	return s_token_type == type && !strcmp(s_token, value);
}

#define MATCH_IDENTIFIER(p_value) match(TOKEN_IDENTIFIER, (p_value))

#define MATCH_SYMBOL(p_value) match(TOKEN_SYMBOL, (p_value))

/* parse binary operation */
static int parse_binop(
	int (*left_func)(void),
	int (*right_func)(void),
	const char **tokens
) {
	if (left_func() < 0)
		return -1;
	size_t left_iota = s_iota;

	if (s_token_type != TOKEN_SYMBOL)
		return 0;
	for (; *tokens; tokens++) {

		if (!MATCH_SYMBOL(*tokens))
			continue;
		if (get_token() < 0)
			return -1;
		else if (right_func() < 0)
			return -1;
		size_t right_iota = s_iota;

		const char *operation = "add";
		if (!strcmp(*tokens, "|"))
			operation = "or";
		else if (!strcmp(*tokens, "^"))
			operation = "xor";
		else if (!strcmp(*tokens, "&"))
			operation = "and";
		else if (!strcmp(*tokens, "=="))
			operation = "ceql";
		else if (!strcmp(*tokens, "<"))
			operation = "cultl";
		else if (!strcmp(*tokens, ">"))
			operation = "cugtl";
		else if (!strcmp(*tokens, "<<"))
			operation = "shl";
		else if (!strcmp(*tokens, ">>"))
			operation = "shr";
		else if (!strcmp(*tokens, "-"))
			operation = "sub";
		else if (!strcmp(*tokens, "*"))
			operation = "mul";
		else if (!strcmp(*tokens, "/"))
			operation = "udiv";
		else if (!strcmp(*tokens, "%"))
			operation = "urem";

		fprintf(
			s_write_fp,
			"%%.t%zu =l %s %%.t%zu, %%.t%zu\n",
			++s_iota,
			operation,
			left_iota,
			right_iota
		);
		return 0;
	}
	return 0;
}

static int parse_expr(void);

/* parse factor */
static char s_variable_name[TOKEN_SIZE];
static bool s_variable_global = false;

static size_t s_dereference_iota = 0;

#define MAX_STRINGS 128
#define STRING_SIZE 1024
static char s_strings[MAX_STRINGS*STRING_SIZE];
static size_t s_string_count = 0;

static int parse_post(void);

static int parse_factor(void) {

	/* number */
	if (s_token_type == TOKEN_NUMBER) {

		fprintf(
			s_write_fp,
			"%%.t%zu =l copy %s\n",
			++s_iota,
			s_token
		);
		if (get_token() < 0)
			return -1;
	}

	/* character */
	else if (s_token_type == TOKEN_CHARACTER) {

		fprintf(
			s_write_fp,
			"%%.t%zu =l copy %hhu\n",
			++s_iota,
			s_token[0]
		);
		if (get_token() < 0)
			return -1;
	}

	/* string */
	else if (s_token_type == TOKEN_STRING) {

		if (s_string_count >= MAX_STRINGS) {

			print_error(
				s_line,
				"Too many strings"
			);
			return -1;
		}
		size_t str_iota = s_string_count++;
		char *buffer = s_strings + str_iota * STRING_SIZE;

		strcpy(buffer, s_token);
		if (get_token() < 0)
			return -1;

		fprintf(
			s_write_fp,
			"%%.t%zu =l copy $.str%zu\n",
			++s_iota, str_iota
		);
	}

	/* variable */
	else if (s_token_type == TOKEN_IDENTIFIER) {

		s_variable_global = true;
		for (size_t i = 0; i < s_local_count; i++) {

			if (*(uint64_t *)s_token != s_locals[i])
				continue;
			s_variable_global = false;
			break;
		}
		strcpy(s_variable_name, s_token);

		if (get_token() < 0)
			return -1;
		size_t var_iota = ++s_iota;

		/* procedure call */
		if (MATCH_SYMBOL("(")) {

			if (get_token() < 0)
				return -1;
			fprintf(
				s_write_fp,
				"%%.t%zu =l copy $%s\n",
				var_iota,
				s_variable_name
			);
			size_t argument_iotas[MAX_LOCALS];
			size_t argument_count = 0;

			if (!MATCH_SYMBOL(")")) {

				while (!argument_count || MATCH_SYMBOL(",")) {

					if (argument_count && get_token() < 0)
						return -1;
					else if (parse_expr() < 0)
						return -1;
					else if (argument_count >= MAX_LOCALS) {

						print_error(
							s_line,
							"Too many arguments"
						);
						return -1;
					}
					argument_iotas[argument_count++] = s_iota;
				}
			}
			if (!MATCH_SYMBOL(")")) {

				print_error(
					s_line,
					"Expected ')'"
				);
				return -1;
			}
			else if (get_token() < 0)
				return -1;

			fprintf(
				s_write_fp,
				"%%.t%zu =l call %%.t%zu(",
				++s_iota, var_iota
			);
			for (size_t i = 0; i < argument_count; i++) {

				if (i) fputs(", ", s_write_fp);
				fprintf(
					s_write_fp,
					"l %%.t%zu",
					argument_iotas[i]
				);
			}
			fputs(")\n", s_write_fp);
		}

		/* global variable */
		else if (s_variable_global)
			fprintf(
				s_write_fp,
				"%%.t%zu =l loadl $%s\n",
				var_iota,
				s_variable_name
			);

		/* local variable */
		else fprintf(
			s_write_fp,
			"%%.t%zu =l loadl %%%s\n",
			var_iota,
			s_variable_name
		);
	}

	/* dereference */
	else if (MATCH_SYMBOL("*")) {

		if (get_token() < 0)
			return -1;

		else if (parse_post() < 0)
			return -1;
		s_dereference_iota = s_iota;

		fprintf(
			s_write_fp,
			"%%.t%zu =l loadl %%.t%zu\n",
			++s_iota, s_dereference_iota
		);
	}

	/* not */
	else if (MATCH_SYMBOL("!")) {

		if (get_token() < 0)
			return -1;

		else if (parse_post() < 0)
			return -1;

		size_t factor_iota = s_iota;
		size_t zero_iota = ++s_iota;
		fprintf(
			s_write_fp,
			"%%.t%zu =l copy 0\n"
			"%%.t%zu =l ceql %%.t%zu, %%.t%zu\n",
			zero_iota,
			++s_iota, factor_iota, zero_iota
		);
	}

	/* grouping */
	else if (MATCH_SYMBOL("(")) {

		if (get_token() < 0)
			return -1;

		else if (parse_expr() < 0)
			return -1;

		else if (!MATCH_SYMBOL(")")) {

			print_error(
				s_line,
				"Expected ')'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
	}

	/* error */
	else {
		print_error(
			s_line,
			"Unexpected token '%s'",
			s_token
		);
		return -1;
	}
	return 0;
}

/* parse postfix operator */
static int parse_post(void) {

	if (parse_factor() < 0)
		return -1;

	else if (!MATCH_SYMBOL("["))
		return 0;

	else if (get_token() < 0)
		return -1;

	size_t pointer_iota = s_iota;

	if (parse_expr() < 0)
		return -1;
	size_t index_iota = s_iota;

	if (!MATCH_SYMBOL("]")) {

		print_error(
			s_line,
			"Expected ']'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	size_t eight_iota = ++s_iota;
	size_t mult_iota = ++s_iota;
	fprintf(
		s_write_fp,
		"%%.t%zu =l copy 8\n"
		"%%.t%zu =l mul %%.t%zu, %%.t%zu\n"
		"%%.t%zu =l add %%.t%zu, %%.t%zu\n",
		eight_iota,
		mult_iota, index_iota, eight_iota,
		++s_iota, pointer_iota, mult_iota
	);
	s_dereference_iota = s_iota;

	fprintf(
		s_write_fp,
		"%%.t%zu =l loadl %%.t%zu\n",
		++s_iota, s_dereference_iota
	);
	return 0;
}

/* parse expression */
static int parse_term(void) {

	static const char *s_term_tokens[] = {
		"*", "/", "%", NULL,
	};
	return parse_binop(
		parse_post,
		parse_term,
		s_term_tokens
	);
}

static int parse_arith(void) {

	static const char *s_arith_tokens[] = {
		"+", "-", NULL,
	};
	return parse_binop(
		parse_term,
		parse_arith,
		s_arith_tokens
	);
}

static int parse_shift(void) {

	static const char *s_shift_tokens[] = {
		"<<", ">>", NULL,
	};
	return parse_binop(
		parse_arith,
		parse_shift,
		s_shift_tokens
	);
}

static int parse_order(void) {

	static const char *s_order_tokens[] = {
		"<", ">", NULL,
	};
	return parse_binop(
		parse_shift,
		parse_order,
		s_order_tokens
	);
}

static int parse_compare(void) {

	static const char *s_compare_tokens[] = {
		"==", NULL,
	};
	return parse_binop(
		parse_order,
		parse_compare,
		s_compare_tokens
	);
}

static int parse_and(void) {

	static const char *s_and_tokens[] = {
		"&", NULL,
	};
	return parse_binop(
		parse_compare,
		parse_and,
		s_and_tokens
	);
}

static int parse_xor(void) {

	static const char *s_xor_tokens[] = {
		"^", NULL,
	};
	return parse_binop(
		parse_and,
		parse_xor,
		s_xor_tokens
	);
}

static int parse_or(void) {

	static const char *s_or_tokens[] = {
		"|", NULL,
	};
	return parse_binop(
		parse_xor,
		parse_or,
		s_or_tokens
	);
}

static int parse_ternary(void) {

	if (parse_or() < 0)
		return -1;
	size_t left_iota = s_iota;

	if (MATCH_SYMBOL("?")) {

		if (get_token() < 0)
			return -1;

		size_t branch_iota = ++s_iota;
		size_t btrue_iota = ++s_iota;
		size_t bfalse_iota = ++s_iota;
		size_t end_iota = ++s_iota;
		size_t result_iota = ++s_iota;

		fprintf(
			s_write_fp,
			"@branch.%zu\n"
			"jnz %%.t%zu, @branch.%zu, @branch.%zu\n"
			"@branch.%zu\n",
			branch_iota,
			left_iota, btrue_iota, bfalse_iota,
			btrue_iota
		);
		if (parse_expr() < 0)
			return -1;
		size_t true_iota = s_iota;

		fprintf(
			s_write_fp,
			"%%.t%zu =l copy %%.t%zu\n"
			"@branch.%zu.next\n"
			"jmp @branch.%zu\n"
			"@branch.%zu\n",
			result_iota, true_iota,
			btrue_iota,
			end_iota,
			bfalse_iota
		);
		if (!MATCH_SYMBOL(":")) {

			print_error(
				s_line,
				"Expected ':'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
		else if (parse_expr() < 0)
			return -1;
		size_t false_iota = s_iota;

		size_t value_iota = ++s_iota;
		fprintf(
			s_write_fp,
			"%%.t%zu =l copy %%.t%zu\n"
			"@branch.%zu\n"
			"%%.t%zu =l copy %%.t%zu\n",
			result_iota, false_iota,
			end_iota,
			value_iota, result_iota
		);
	}
	return 0;
}

static int parse_expr(void) {

	s_variable_name[0] = 0;
	s_dereference_iota = 0;

	if (parse_ternary() < 0)
		return -1;
	else if (MATCH_SYMBOL("=")) {

		if (get_token() < 0)
			return -1;

		/* assign to pointed value */
		else if (s_dereference_iota) {

			size_t iota = s_dereference_iota;

			if (parse_expr() < 0)
				return -1;
			fprintf(
				s_write_fp,
				"storel %%.t%zu, %%.t%zu\n",
				s_iota, iota
			);
		}

		/* assign to variable */
		else if (*s_variable_name) {

			char name[TOKEN_SIZE];
			strcpy(name, s_variable_name);

			bool is_global = s_variable_global;

			if (parse_expr() < 0)
				return -1;
			else if (is_global)
				fprintf(
					s_write_fp,
					"storel %%.t%zu, $%s\n",
					s_iota, name
				);
			else
				fprintf(
					s_write_fp,
					"storel %%.t%zu, %%%s\n",
					s_iota, name
				);
		}

		/* error */
		else {
			print_error(
				s_line,
				"Left expression not assignable"
			);
			return -1;
		}
	}
	return 0;
}

/* parse statement */
static size_t s_loop_start = 0;
static size_t s_loop_end = 0;

static int parse_statement(void) {

	/* local variable */
	if (MATCH_IDENTIFIER("auto")) {

		if (get_token() < 0)
			return -1;

		size_t count = 0;
		while (!count || MATCH_SYMBOL(",")) {

			if (count++ && get_token() < 0)
				return -1;

			else if (s_token_type != TOKEN_IDENTIFIER) {

				print_error(
					s_line,
					"Expected local variable name"
				);
				return -1;
			}
			else if (s_local_count >= MAX_LOCALS) {

				print_error(
					s_line,
					"Too many local variables"
				);
				return -1;
			}

			/* can't redeclare variable */
			for (size_t i = 0; i < s_local_count; i++) {

				if (s_locals[i] == *(uint64_t *)s_token) {

					print_error(
						s_line,
						"Redeclaration of "
						"local variable '%s'",
						s_token
					);
					return -1;
				}
			}
			s_locals[s_local_count++] = *(uint64_t *)s_token;

			char name[TOKEN_SIZE];
			strcpy(name, s_token);

			if (get_token() < 0)
				return -1;

			fprintf(
				s_write_fp,
				"%%%s.data =l alloc8 ",
				name
			);

			/* array */
			if (MATCH_SYMBOL("[")) {

				if (get_token() < 0)
					return -1;
				else if (s_token_type != TOKEN_NUMBER) {

					print_error(
						s_line,
						"Expected array size"
					);
					return -1;
				}
				size_t size = (size_t)atoi(s_token) * 8;

				fprintf(
					s_write_fp,
					"%zu\n"
					"%%.t%zu =l call $memset("
					"l %%%s.data, w 0, l %zu)\n"
					"%%%s =l alloc8 8\n"
					"storel %%%s.data, %%%s\n",
					size,
					++s_iota, name, size,
					name,
					name, name
				);
				if (get_token() < 0)
					return -1;

				else if (!MATCH_SYMBOL("]")) {

					print_error(
						s_line,
						"Expected ']'"
					);
					return -1;
				}
				else if (get_token() < 0)
					return -1;
			}

			/* value */
			else {
				size_t iota = ++s_iota;
				fprintf(
					s_write_fp,
					"8\n"
					"%%%s =l copy %%%s.data\n"
					"%%.t%zu =l copy 0\n"
					"storel %%.t%zu, %%%s\n",
					name, name,
					iota,
					iota, name
				);
			}
		}
		if (!MATCH_SYMBOL(";")) {

			print_error(
				s_line,
				"Expected ';'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
	}

	/* block */
	else if (MATCH_SYMBOL("{")) {

		if (get_token() < 0)
			return -1;

		while (s_token_type != TOKEN_EOF && !MATCH_SYMBOL("}")) {

			if (parse_statement() < 0)
				return -1;
		}
		if (!MATCH_SYMBOL("}")) {

			print_error(
				s_line,
				"Expected '}'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
	}

	/* "if" statement */
	else if (MATCH_IDENTIFIER("if")) {

		if (get_token() < 0)
			return -1;

		else if (!MATCH_SYMBOL("(")) {

			print_error(
				s_line,
				"Expected '('"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		else if (parse_expr() < 0)
			return -1;

		else if (!MATCH_SYMBOL(")")) {

			print_error(
				s_line,
				"Expected ')'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		size_t condition_iota = s_iota;
		size_t branch_iota = ++s_iota;
		size_t true_iota = ++s_iota;
		size_t false_iota = ++s_iota;
		size_t end_iota = ++s_iota;

		fprintf(
			s_write_fp,
			"@branch.%zu\n"
			"jnz %%.t%zu, @branch.%zu, @branch.%zu\n"
			"@branch.%zu\n",
			branch_iota,
			condition_iota, true_iota, false_iota,
			true_iota
		);
		if (MATCH_SYMBOL(";")) {

			if (get_token() < 0)
				return -1;
		}
		else if (parse_statement() < 0)
			return -1;

		fprintf(
			s_write_fp,
			"@branch.%zu.next\n"
			"jmp @branch.%zu\n"
			"@branch.%zu\n",
			true_iota,
			end_iota,
			false_iota
		);

		/* "else" clause */
		if (MATCH_IDENTIFIER("else")) {

			if (get_token() < 0)
				return -1;

			else if (parse_statement() < 0)
				return -1;
		}
		fprintf(
			s_write_fp,
			"@branch.%zu\n",
			end_iota
		);
	}

	/* "while" statement */
	else if (MATCH_IDENTIFIER("while")) {

		if (get_token() < 0)
			return -1;

		else if (!MATCH_SYMBOL("(")) {

			print_error(
				s_line,
				"Expected '('"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		size_t old_loop_start = s_loop_start;
		size_t old_loop_end = s_loop_end;

		s_loop_start = ++s_iota;
		s_loop_end = ++s_iota;

		fprintf(
			s_write_fp,
			"@branch.%zu\n",
			s_loop_start
		);
		if (parse_expr() < 0)
			return -1;
		size_t condition_iota = s_iota;

		fprintf(
			s_write_fp,
			"jnz %%.t%zu, @branch.%zu.next, @branch.%zu\n"
			"@branch.%zu.next\n",
			condition_iota, s_loop_start, s_loop_end,
			s_loop_start
		);
		if (!MATCH_SYMBOL(")")) {

			print_error(
				s_line,
				"Expected ')'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		/* body */
		if (MATCH_SYMBOL(";")) {

			if (get_token() < 0)
				return -1;
		}
		else if (parse_statement() < 0)
			return -1;

		fprintf(
			s_write_fp,
			"jmp @branch.%zu\n"
			"@branch.%zu\n",
			s_loop_start,
			s_loop_end
		);
		s_loop_start = old_loop_start;
		s_loop_end = old_loop_end;
	}

	/* "continue" statement */
	else if (MATCH_IDENTIFIER("continue")) {

		if (get_token() < 0)
			return -1;

		else if (!s_loop_start) {

			print_error(
				s_line,
				"Attempt to continue outside of loop"
			);
			return -1;
		}
		else if (!MATCH_SYMBOL(";")) {

			print_error(
				s_line,
				"Expected ';'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		fprintf(
			s_write_fp,
			"@branch.%zu\n"
			"jmp @branch.%zu\n",
			++s_iota,
			s_loop_start
		);
	}

	/* "break" statement */
	else if (MATCH_IDENTIFIER("break")) {

		if (get_token() < 0)
			return -1;

		else if (!s_loop_end) {

			print_error(
				s_line,
				"Attempt to break outside of loop"
			);
			return -1;
		}
		else if (!MATCH_SYMBOL(";")) {

			print_error(
				s_line,
				"Expected ';'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;

		fprintf(
			s_write_fp,
			"@branch.%zu\n"
			"jmp @branch.%zu\n",
			++s_iota,
			s_loop_end
		);
	}

	/* "return" statement */
	else if (MATCH_IDENTIFIER("return")) {

		if (get_token() < 0)
			return -1;

		else if (parse_expr() < 0)
			return -1;

		else if (!MATCH_SYMBOL(";")) {

			print_error(
				s_line,
				"Expected ';'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
		size_t iota = s_iota;

		fprintf(
			s_write_fp,
			"@return.%zu\n"
			"ret %%.t%zu\n",
			iota,
			iota
		);
	}
	else {
		if (parse_expr() < 0)
			return -1;
		else if (!MATCH_SYMBOL(";")) {

			print_error(
				s_line,
				"Expected ';'"
			);
			return -1;
		}
		else if (get_token() < 0)
			return -1;
	}
	return 0;
}

/* parse procedure */
static int parse_procedure(const char *name) {

	s_local_count = 0;
	s_iota = 0;

	if (!MATCH_SYMBOL("(")) {

		print_error(
			s_line,
			"Expected '('"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	fprintf(
		s_write_fp,
		"export function l $%s(",
		name
	);

	/* parameters */
	if (!MATCH_SYMBOL(")")) {

		while (!s_local_count || MATCH_SYMBOL(",")) {

			if (s_local_count && get_token() < 0)
				return -1;

			else if (s_token_type != TOKEN_IDENTIFIER) {

				print_error(
					s_line,
					"Expected parameter name"
				);
				return -1;
			}
			else if (s_local_count >= MAX_LOCALS) {

				print_error(
					s_line,
					"Too many parameters"
				);
				return -1;
			}
			if (s_local_count)
				fputs(", ", s_write_fp);
			fprintf(
				s_write_fp,
				"l %%%s.data",
				s_token
			);
			s_locals[s_local_count++] = *(uint64_t *)s_token;

			if (get_token() < 0)
				return -1;
		}
	}
	if (!MATCH_SYMBOL(")")) {

		print_error(
			s_line,
			"Expected ')'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	fputs(") {\n@start\n", s_write_fp);

	/* create local variables */
	for (size_t i = 0; i < s_local_count; i++) {

		const char *name = (const char *)(s_locals+i);
		fprintf(
			s_write_fp,
			"%%%s =l alloc8 8\n"
			"storel %%%s.data, %%%s\n",
			name,
			name, name
		);
	}

	/* body */
	if (!MATCH_SYMBOL("{")) {

		print_error(
			s_line,
			"Expected '{'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	while (s_token_type != TOKEN_EOF && !MATCH_SYMBOL("}")) {

		if (parse_statement() < 0)
			return -1;
	}
	if (!MATCH_SYMBOL("}")) {

		print_error(
			s_line,
			"Expected '}'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	fputs("@return\nret 0\n}\n", s_write_fp);
	return 0;
}

/* parse array declaration */
static int parse_array(const char *name) {

	if (!MATCH_SYMBOL("[")) {

		print_error(
			s_line,
			"Expected '['"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	else if (s_token_type != TOKEN_NUMBER) {

		print_error(
			s_line,
			"Expected number"
		);
		return -1;
	}
	size_t size = (size_t)atoi(s_token) * 8;
	fprintf(
		s_write_fp,
		"data $%s.data = { z %zu }\n"
		"data $%s = { l $%s.data }\n",
		name, size,
		name, name
	);
	if (get_token() < 0)
		return -1;

	else if (!MATCH_SYMBOL("]")) {

		print_error(
			s_line,
			"Expected ']'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	else if (!MATCH_SYMBOL(";")) {

		print_error(
			s_line,
			"Expected ';'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	return 0;
}

/* parse global variable declaration */
static int parse_global(const char *name) {

	if (s_token_type != TOKEN_NUMBER) {

		print_error(
			s_line,
			"Expected number"
		);
		return -1;
	}
	fprintf(
		s_write_fp,
		"data $%s = { l %s }\n",
		name, s_token
	);
	if (get_token() < 0)
		return -1;

	else if (!MATCH_SYMBOL(";")) {

		print_error(
			s_line,
			"Expected ';'"
		);
		return -1;
	}
	else if (get_token() < 0)
		return -1;

	return 0;
}

/* parse input file */
static int parse(void) {

	if (get_token() < 0)
		return -1;
	while (true) {

		if (s_token_type == TOKEN_EOF)
			break;
		else if (s_token_type != TOKEN_IDENTIFIER) {

			print_error(
				s_line,
				"Expected identifier"
			);
			return -1;
		}
		char name[TOKEN_SIZE];
		strcpy(name, s_token);

		if (get_token() < 0)
			return -1;

		/* procedure */
		else if (MATCH_SYMBOL("(")) {

			if (parse_procedure(name) < 0)
				return -1;
		}

		/* array */
		else if (MATCH_SYMBOL("[")) {

			if (parse_array(name) < 0)
				return -1;
		}

		/* global */
		else if (s_token_type == TOKEN_NUMBER) {

			if (parse_global(name) < 0)
				return -1;
		}

		/* error */
		else {
			print_error(
				s_line,
				"Expected '(', '[' or number"
			);
			return -1;
		}
	}
	return 0;
}

/* run application */
static int run(int argc, const char **argv) {

	if (argc != 3) {

		fprintf(stderr, "Usage: %s <input> <output>\n", argv[0]);
		return 1;
	}
	s_input_path = argv[1];
	s_output_path = argv[2];

	snprintf(
		s_path,
		sizeof(s_path),
		"%s", s_input_path
	);

	/* open input and output files */
	s_read_fp = fopen(s_input_path, "rb");
	if (!s_read_fp) {

		print_error(
			0, "Can't open file '%s': %s",
			s_input_path, strerror(errno)
		);
		return 1;
	}
	s_write_fp = fopen(s_output_path, "wb");
	if (!s_write_fp) {

		print_error(
			0, "Can't open file '%s': %s",
			s_output_path, strerror(errno)
		);
		return 1;
	}

	/* parse and compile input file */
	advance();
	if (parse() < 0)
		return 1;

	/* write string data */
	for (size_t i = 0; i < s_string_count; i++) {

		const char *value = s_strings + i * STRING_SIZE;

		fprintf(
			s_write_fp,
			"data $.str%zu = { b \"",
			i
		);
		for (; *value; value++) {

			if (*value == '\n')
				fputs("\\n", s_write_fp);
			else fputc(*value, s_write_fp);
		}
		fputs("\", z 8 }\n", s_write_fp);
	}
	return 0;
}

/* clean up resources */
static void cleanup(void) {

	if (s_write_fp && s_write_fp != stdout)
		fclose(s_write_fp);

	if (s_read_fp) fclose(s_read_fp);
}

int main(int argc, const char **argv) {

	int code = run(argc, argv);
	cleanup();
	return code;
}
