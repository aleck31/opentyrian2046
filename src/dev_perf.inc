// Buffered development traces preserve every measured tick and scheduler burst.
static FILE *perf_trace;
static Uint64 perf_started, perf_duration_ns, perf_ticks, perf_bursts, perf_frames;
static bool perf_cheat;

static void perf_close(void)
{
	if (perf_trace) fclose(perf_trace);
	perf_trace = NULL;
}

static void perf_init(void)
{
	const char *path = getenv("OPENTYRIAN_PERF_TRACE");
	if (!path) return;
	const char *duration = getenv("OPENTYRIAN_PERF_SECONDS");
	char *end;
	double seconds = duration ? strtod(duration, &end) : 0;
	if (!duration || *end || !(seconds > 0 && seconds <= 3600) || fast)
		input_fail("performance trace requires paced seconds in (0, 3600]");
	perf_duration_ns = (Uint64)(seconds * 1000000000.0);
	perf_trace = fopen(path, "wb");
	if (!perf_trace) input_fail("cannot open performance trace");
	setvbuf(perf_trace, NULL, _IOFBF, 65536);
	fprintf(perf_trace, "OTYRPERF1 %u\n", (unsigned)(sizeof(void *) * 8));
	fflush(perf_trace);
	atexit(perf_close);
#if defined(ANDROID) || defined(__ANDROID__)
	char *stdio_path = malloc(strlen(path) + 7);
	if (!stdio_path) input_fail("cannot allocate performance log path");
	sprintf(stdio_path, "%s.stdio", path);
	if (!freopen(stdio_path, "a", stdout) || !freopen(stdio_path, "a", stderr))
		input_fail("cannot open performance startup log");
	setvbuf(stdout, NULL, _IONBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);
	free(stdio_path);
#endif
	perf_cheat = getenv("OPENTYRIAN_PERF_CHEAT") && atoi(getenv("OPENTYRIAN_PERF_CHEAT"));
	SDL_Log("performance runtime: %u-bit pointers", (unsigned)(sizeof(void *) * 8));
}

bool dev_harness_perf_active(void)
{
	return perf_trace != NULL;
}

void dev_harness_perf_configure(void)
{
	if (!perf_trace) return;
	const char *art = getenv("OPENTYRIAN_PERF_ART");
	if (art && strcmp(art, "hd") && strcmp(art, "classic")) input_fail("invalid performance art");
	hd_art_enabled = !art || !strcmp(art, "hd");
	if (!session.loaded) processorType = 4;
	gameSpeed = 4;
	JE_initProcessorType();
	JE_setNewGameSpeed();
}

static void perf_tick_begin(void)
{
	if (perf_trace && perf_cheat)
		for (unsigned i = 0; i < COUNTOF(player); ++i)
			player[i].invulnerable_ticks = 60000;
}

void dev_harness_profile_tick(const double phases[4])
{
	if (!perf_trace) return;
	Uint64 now = SDL_GetTicksNS();
	if (!perf_started)
	{
		perf_started = now;
		fprintf(perf_trace, "C %s %u %u %u\n", hd_art_enabled ? "hd" : "classic", processorType, gameSpeed, fastPlay);
	}
	unsigned enemies = 0, player_shots = 0, enemy_shots = 0;
	for (unsigned i = 0; i < COUNTOF(enemyAvail); ++i) enemies += enemyAvail[i] != 1;
	for (unsigned i = 0; i < COUNTOF(shotAvail); ++i) player_shots += shotAvail[i] != 0;
	for (unsigned i = 0; i < COUNTOF(enemyShotAvail); ++i) enemy_shots += enemyShotAvail[i] == 0;
	unsigned effects = (smoothies[0] && processorType > 2 ? 1 : 0) |
	                   (smoothies[1] && processorType > 2 ? 2 : 0) | (superWild ? 4 : 0);
	fprintf(perf_trace, "T %llu %llu %.6f %.6f %.6f %.6f %u %u %u %u\n",
	        (unsigned long long)tick_number, (unsigned long long)now,
	        phases[0], phases[1], phases[2], phases[3], enemies, player_shots, enemy_shots, effects);
	++perf_ticks;
}

static void perf_frame(const SDL_Surface *surface)
{
	if (!perf_trace) return;
	fprintf(perf_trace, "F %llu %lld %d %d\n", (unsigned long long)SDL_GetTicksNS(),
	        in_tick ? (long long)tick_number : -1LL, surface->w, surface->h);
	++perf_frames;
}

void dev_harness_profile_burst(unsigned int ticks, Uint64 dropped_ns)
{
	if (!perf_trace) return;
	Uint64 now = SDL_GetTicksNS();
	fprintf(perf_trace, "B %llu %u %llu\n", (unsigned long long)now, ticks, (unsigned long long)dropped_ns);
	++perf_bursts;
	if (perf_started && now - perf_started >= perf_duration_ns)
	{
		fprintf(perf_trace, "E %llu %llu %llu time-limit\n", (unsigned long long)perf_ticks,
		        (unsigned long long)perf_bursts, (unsigned long long)perf_frames);
		perf_close();
		exit(EXIT_SUCCESS);
	}
}
