#include "digest.h"

#include <string.h>

static uint32_t rotate(uint32_t x, unsigned int n)
{
	return (x >> n) | (x << (32 - n));
}

static void transform(Digest *d)
{
	static const uint32_t k[64] = {
		0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
		0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
		0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
		0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
		0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
		0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
		0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
		0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
	};
	uint32_t w[80], s[8];
	for (int i = 0; i < 16; ++i)
		w[i] = (uint32_t)d->block[4*i] << 24 | (uint32_t)d->block[4*i+1] << 16 | (uint32_t)d->block[4*i+2] << 8 | d->block[4*i+3];
	memcpy(s, d->state, sizeof(s));
	if (d->bits == 160)
	{
		for (int i = 16; i < 80; ++i)
			w[i] = rotate(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 31);
		for (int i = 0; i < 80; ++i)
		{
			uint32_t f = i < 20 ? (s[1] & s[2]) | (~s[1] & s[3]) : i < 40 || i >= 60 ? s[1] ^ s[2] ^ s[3] : (s[1] & s[2]) | (s[1] & s[3]) | (s[2] & s[3]);
			uint32_t c = i < 20 ? 0x5a827999 : i < 40 ? 0x6ed9eba1 : i < 60 ? 0x8f1bbcdc : 0xca62c1d6;
			uint32_t t = rotate(s[0], 27) + f + s[4] + c + w[i];
			s[4] = s[3]; s[3] = s[2]; s[2] = rotate(s[1], 2); s[1] = s[0]; s[0] = t;
		}
	}
	else
	{
		for (int i = 16; i < 64; ++i)
			w[i] = w[i-16] + (rotate(w[i-15],7) ^ rotate(w[i-15],18) ^ (w[i-15] >> 3)) + w[i-7] + (rotate(w[i-2],17) ^ rotate(w[i-2],19) ^ (w[i-2] >> 10));
		for (int i = 0; i < 64; ++i)
		{
			uint32_t t = s[7] + (rotate(s[4],6) ^ rotate(s[4],11) ^ rotate(s[4],25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
			uint32_t u = (rotate(s[0],2) ^ rotate(s[0],13) ^ rotate(s[0],22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
			s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t; s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t + u;
		}
	}
	for (int i = 0; i < d->bits / 32; ++i)
		d->state[i] += s[i];
}

void digest_init(Digest *d, int bits)
{
	static const uint32_t sha1[8] = {0x67452301,0xefcdab89,0x98badcfe,0x10325476,0xc3d2e1f0};
	static const uint32_t sha256[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
	*d = (Digest){ .bits = bits };
	memcpy(d->state, bits == 160 ? sha1 : sha256, sizeof(d->state));
}

void digest_update(Digest *d, const void *data, size_t size)
{
	const unsigned char *p = data;
	d->bytes += size;
	while (size)
	{
		size_t n = size < 64 - d->used ? size : 64 - d->used;
		memcpy(d->block + d->used, p, n);
		d->used += n; p += n; size -= n;
		if (d->used == 64)
		{
			transform(d);
			d->used = 0;
		}
	}
}

void digest_final(Digest *d, unsigned char *result)
{
	uint64_t length = d->bytes * 8;
	unsigned char pad[72] = {0x80};
	size_t n = d->used < 56 ? 56 - d->used : 120 - d->used;
	for (int i = 0; i < 8; ++i)
		pad[n + i] = length >> (56 - 8*i);
	digest_update(d, pad, n + 8);
	for (int i = 0; i < d->bits / 8; ++i)
		result[i] = d->state[i / 4] >> (24 - 8*(i % 4));
}

void digest_hex(const unsigned char *digest, size_t size, char *text)
{
	const char *hex = "0123456789abcdef";
	for (size_t i = 0; i < size; ++i)
	{
		text[2*i] = hex[digest[i] >> 4];
		text[2*i+1] = hex[digest[i] & 15];
	}
	text[2*size] = 0;
}
