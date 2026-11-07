#ifndef DIGEST_H
#define DIGEST_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
	uint32_t state[8];
	uint64_t bytes;
	unsigned char block[64];
	unsigned int used;
	int bits;
} Digest;

void digest_init(Digest *digest, int bits);
void digest_update(Digest *digest, const void *data, size_t size);
void digest_final(Digest *digest, unsigned char *result);
void digest_hex(const unsigned char *digest, size_t size, char *text);

#endif
