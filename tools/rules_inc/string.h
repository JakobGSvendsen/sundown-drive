/* chip rules check: the few libc names the code uses (libc.c provides them on the FM-1) */
#pragma once
void *memset(void *d, int c, unsigned long n);
void *memcpy(void *d, const void *s, unsigned long n);
int memcmp(const void *a, const void *b, unsigned long n);
int strcmp(const char *a, const char *b);
