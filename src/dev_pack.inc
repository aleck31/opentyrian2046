// OPENTYRIAN_RASTER_TEST=pack: pack validation on damaged copies of the open pack, and raw-entry streams against a
// real file holding the same bytes.

static void pack_case_fail(const char *what, const char *detail)
{
	SDL_Log("pack fixture: %s: %s", what, detail ? detail : "accepted");
	abort();
}

static Uint32 pack_load32(const Uint8 *p)
{
	return p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24;
}

static void pack_store32(Uint8 *p, Uint32 value)
{
	for (int i = 0; i < 4; ++i)
		p[i] = value >> (8 * i);
}

static void pack_reseal(Uint8 *data)
{
	pack_store32(data + 20, pack_crc32(data + 64, 48 * (size_t)pack_load32(data + 12)));
}

static unsigned int pack_structure_cases(void)
{
	const char *path = pack_locate();
	FILE *file = path ? fopen(path, "rb") : NULL;
	if (!file) pack_case_fail("open", "cannot read the pack");
	fseek(file, 0, SEEK_END);
	const size_t size = ftell(file);
	Uint8 *original = malloc(size), *data = malloc(size);
	if (!original || !data || fseek(file, 0, SEEK_SET) || fread(original, 1, size, file) != size) abort();
	fclose(file);
	const Uint32 count = pack_load32(original + 12);
	if (count < 2) pack_case_fail("open", "fewer than two entries");
	Uint8 *first = data + 64, *second = data + 64 + 48, *last = data + 64 + 48 * (count - 1);
	enum { MAGIC, VERSION, SIZE, TRUNCATED, TABLE_CRC, UNSORTED, OVERLAP, MISALIGNED, OUTSIDE, NAME, KIND, ENTRY_CRC, CASES };
	static const char *const expected[CASES] = {
		"bad magic", "unsupported format version", "file size differs from header", "file size differs from header",
		"table CRC mismatch", "entries not sorted by name", "misaligned or overlapping entry",
		"misaligned or overlapping entry", "entry outside the file", "invalid entry name", "invalid entry kind",
		"entry CRC mismatch",
	};
	memcpy(data, original, size);
	const char *reason = pack_validate(data, size, true);
	if (reason) pack_case_fail("intact pack", reason);
	for (unsigned int c = 0; c < CASES; ++c)
	{
		memcpy(data, original, size);
		size_t length = size;
		switch (c)
		{
		case MAGIC: data[0] ^= 1; break;
		case VERSION: data[8] = 2; break;
		case SIZE: data[24] ^= 16; break;
		case TRUNCATED: length = size - 1; break;
		case TABLE_CRC: first[32] ^= 1; break;
		case UNSORTED:
		{
			Uint8 swap[48];
			memcpy(swap, first, 48); memcpy(first, second, 48); memcpy(second, swap, 48);
			pack_reseal(data);
			break;
		}
		case OVERLAP: memcpy(second + 36, first + 36, 4); pack_reseal(data); break;
		case MISALIGNED: pack_store32(first + 36, pack_load32(first + 36) + 1); pack_reseal(data); break;
		case OUTSIDE: pack_store32(last + 40, pack_load32(last + 40) + 1); pack_reseal(data); break;
		case NAME: first[0] = ' '; pack_reseal(data); break;
		case KIND: pack_store32(first + 32, 3); pack_reseal(data); break;
		case ENTRY_CRC:
			data[pack_load32(first + 36)] ^= 1;
			if ((reason = pack_validate(data, length, false))) pack_case_fail("damaged payload before first use", reason);
			break;
		}
		reason = pack_validate(data, length, true);
		if (!reason || strcmp(reason, expected[c])) pack_case_fail(expected[c], reason);
	}
	free(data);
	free(original);
	if (pack_find("sources", PACK_IMAGES) || pack_find("no-such-entry", PACK_RAW) || pack_fopen("no-such-entry") ||
	    pack_has("0123456789012345678901234567890123") || !pack_has("sources"))
		pack_case_fail("lookup", "wrong result");
	return CASES + 2;
}

// The same operations on a pack stream and a real file must give the same results and bytes.
static unsigned int pack_stream_checks(const char *name)
{
	size_t size;
	const PackEntry *entry = pack_find(name, PACK_RAW);
	if (!entry) pack_case_fail(name, "missing");
	const Uint8 *bytes = pack_bytes(entry, &size);
	FILE *real = dir_fopen(get_user_directory(), "pack-stream.bin", "wb");
	if (!real || fwrite(bytes, 1, size, real) != size || fclose(real)) pack_case_fail(name, "cannot write the real copy");
	FILE *streams[2] = { pack_fopen(name), dir_fopen(get_user_directory(), "pack-stream.bin", "rb") };
	if (!streams[0] || !streams[1]) pack_case_fail(name, "cannot open");
	long results[2][32];
	Uint8 read[2][1024];
	unsigned int n = 0;
	for (int s = 0; s < 2; ++s)
	{
		FILE *f = streams[s];
		long *r = results[s];
		unsigned int i = 0;
		memset(read[s], 0xaa, sizeof(read[s]));
		r[i++] = ftell_eof(f);
		r[i++] = eftell(f);
		r[i++] = (long)fread(read[s], 1, 100, f);
		r[i++] = efseek(f, 10, SEEK_SET);
		r[i++] = (long)fread(read[s] + 100, 1, 7, f);
		r[i++] = efseek(f, 3, SEEK_CUR);
		r[i++] = eftell(f);
		r[i++] = efseek(f, -5, SEEK_END);
		r[i++] = eftell(f);
		r[i++] = (long)fread(read[s] + 107, 1, 10, f);
		r[i++] = feof(f) != 0;
		r[i++] = (long)fread(read[s] + 117, 1, 1, f);
		r[i++] = fgetc(f);
		r[i++] = feof(f) != 0;
		r[i++] = efseek(f, 0, SEEK_END);
		r[i++] = eftell(f);
		r[i++] = feof(f) != 0;
		r[i++] = efseek(f, (long)size, SEEK_SET);
		r[i++] = (long)fread(read[s] + 118, 1, 4, f);
		r[i++] = efseek(f, size >= 769 ? -769 : -(long)size, SEEK_END);
		r[i++] = eftell(f);
		r[i++] = (long)fread(read[s] + 122, 1, 769, f);
		r[i++] = efseek(f, 0, SEEK_SET);
		r[i++] = fgetc(f);
		r[i++] = eftell(f);
		n = i;
	}
	for (unsigned int i = 0; i < n; ++i)
		if (results[0][i] != results[1][i])
		{
			char detail[96];
			snprintf(detail, sizeof(detail), "operation %u: stream %ld, file %ld", i, results[0][i], results[1][i]);
			pack_case_fail(name, detail);
		}
	if (memcmp(read[0], read[1], sizeof(read[0])) || results[0][0] != (long)size)
		pack_case_fail(name, "bytes differ");
	fclose(streams[0]);
	fclose(streams[1]);
	return n;
}

static void fixture_pack(void)
{
	const unsigned int cases = pack_structure_cases();
	unsigned int checks = 0;
	const char *names[] = { "demo.4", "palette.dat", "tyrian.pic", "sources" };
	for (unsigned int i = 0; i < COUNTOF(names); ++i)
		checks += pack_stream_checks(names[i]);
	SDL_Log("pack: %u structure cases and %u stream checks on %u entries pass", cases, checks, (unsigned int)COUNTOF(names));
	exit(EXIT_SUCCESS);
}
