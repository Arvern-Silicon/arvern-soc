/* Forced into w_file_stdc.c (host/Makefile): its IWAD reads go through
 * dg_host.c's host_fread, which logs them */
#include <stdio.h>
size_t host_fread(void *ptr, size_t size, size_t n, FILE *f);
#define fread host_fread
