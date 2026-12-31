#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

static const char *s_input_path = NULL;
static const char *s_output_path = NULL;

#define MAX_INCLUDE_PATHS 32

static const char *s_include_paths[MAX_INCLUDE_PATHS];
static size_t s_include_path_count;

/* print error */
static FILE *s_read_fp = NULL;
static FILE *s_write_fp = NULL;
static long s_line = 1;

static void print_error(long line, const char *format, ...) {

	if (line > 0)
		fprintf(
			stderr,
			"\e[31mError:%s:%ld:\e[39m ",
			s_input_path, line
		);
	else
		fprintf(stderr, "\e[31mError:\e[39m ");
	va_list args;
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);

	fputc('\n', stderr);
}

/* advance file position */
static int s_cc = 1;
static bool s_beginning = false;

static void advance(void) {

	if (!s_cc) return;

	if (s_cc == '\n')
		s_beginning = true;
	else if (!strchr(" \t\r", s_cc))
		s_beginning = false;

	s_cc = fgetc(s_read_fp);

	if (s_cc == '\n') s_line++;
	else if (s_cc == EOF) s_cc = 0;
}

/* read file */
static int read_path(const char *path);

static int read_file(void) {

	while (s_cc) {

		if (s_cc == '#' && s_beginning) {

			advance();

			/* get directive name */
			char buffer[1024];
			size_t count = 0;

			while (!strchr(" \t\r\n", s_cc)) {

				if (count < sizeof(buffer)-1)
					buffer[count++] = s_cc;
				advance();
			}
			buffer[count] = 0;

			if (!!strcmp(buffer, "include")) {

				print_error(
					s_line,
					"Unrecognized directive '%s'",
					buffer
				);
				return -1;
			}

			/* #include directive */
			while (s_cc && strchr(" \t\r", s_cc))
				advance();

			if (s_cc != '"') {

				print_error(
					s_line,
					"Expected '\"'"
				);
				return -1;
			}
			advance();

			count = 0;
			while (!strchr("\"\n", s_cc)) {

				if (count < sizeof(buffer)-1)
					buffer[count++] = s_cc;
				advance();
			}
			buffer[count] = 0;

			if (s_cc != '"') {

				print_error(
					s_line,
					"Expected '\"'"
				);
				return -1;
			}
			while (!strchr("\n", s_cc))
				advance();

			/* read file */
			if (read_path(buffer) < 0)
				return -1;
		}
		else {
			fputc(s_cc, s_write_fp);
			advance();
		}
	}
	return 0;
}

/* read file at path */
#define MAX_FILES 128
#define FILE_PATH_SIZE 1024

static char s_files[MAX_FILES * FILE_PATH_SIZE];
static size_t s_file_count;

static int read_path(const char *path) {

	for (size_t i = 0; i < s_file_count; i++) {

		if (!strcmp(s_files + i * FILE_PATH_SIZE, path))
			return 0;
	}
	if (s_file_count >= MAX_FILES) {

		print_error(0, "Too many included files");
		return -1;
	}
	strcpy(s_files + s_file_count++ * FILE_PATH_SIZE, path);

	/* open file */
	FILE *fp = fopen(path, "rb");
	if (!fp) {

		char buffer[1024];
		for (size_t i = 0; i < s_include_path_count; i++) {

			snprintf(
				buffer,
				sizeof(buffer),
				"%s/%s",
				s_include_paths[i],
				path
			);
			fp = fopen(buffer, "rb");
			if (fp) break;
		}
	}
	if (!fp) {

		print_error(
			0, "Can't open file '%s': %s",
			path, strerror(errno)
		);
		return -1;
	}
	fprintf(
		s_write_fp,
		"#line 1 %s\n",
		path
	);

	/* parse file */
	const char *old_path = s_input_path;
	FILE *old_fp = s_read_fp;
	long old_line = s_line;
	int old_cc = s_cc;
	bool old_beginning = s_beginning;

	s_input_path = path;
	s_read_fp = fp;
	s_line = 1;
	s_cc = 1;

	advance();
	s_beginning = true;

	int result = read_file();

	s_input_path = old_path;
	s_read_fp = old_fp;
	s_line = old_line;
	s_cc = old_cc;
	s_beginning = old_beginning;

	if (s_input_path)
		fprintf(
			s_write_fp,
			"#line %ld %s\n",
			s_line-1, s_input_path
		);
	fclose(fp);
	return result;
}

/* run application */
static int run(int argc, const char **argv) {

	if (argc != 3) {

		fprintf(stderr, "Usage: %s <input> <output>\n", argv[0]);
		return 1;
	}
	s_output_path = argv[2];

	s_include_paths[0] = getenv("MINIB_PATH");
	if (s_include_paths[0] && *s_include_paths[0])
		s_include_path_count++;

	/* open output file */
	s_write_fp = fopen(s_output_path, "wb");
	if (!s_write_fp) {

		print_error(
			0, "Can't open file '%s': %s",
			s_output_path, strerror(errno)
		);
		return 1;
	}
	if (read_path(argv[1]) < 0)
		return -1;
	return 0;
}

/* clean up resources */
static void cleanup(void) {

	if (s_write_fp) fclose(s_write_fp);
	if (s_read_fp) fclose(s_read_fp);
}

int main(int argc, const char **argv) {

	int code = run(argc, argv);
	cleanup();
	return code;
}
