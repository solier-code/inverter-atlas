#ifndef ATLAS_STUDY_CLI_H
#define ATLAS_STUDY_CLI_H

/* Headless entry points shared by the Linux and Windows front-ends.
 * atlas_decision_cli expects argv as "<prog> --decision <nine inputs>".
 * atlas_self_test checks the HTML resources in resource_dir and the native
 * decisions. Both return a process exit code (0 success). */
int atlas_decision_cli(int argc, char **argv);
int atlas_self_test(const char *resource_dir);

/* Format the 832-then-833 decision for nine inputs as a JSON array into out
 * (needs ~256 bytes). Returns 1 on success, 0 if the inputs are out of range
 * or the buffer is too small. Shared by the GUIs and the --decision path. */
#include <stddef.h>
int atlas_format_decision(const long *inputs, char *out, size_t n);

#endif
