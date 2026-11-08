// Network fixtures use the production UDP handshake and state queues with explicit localhost ports.
void dev_harness_network_options(void)
{
#ifdef WITH_NETWORK
	const char *value = getenv("OPENTYRIAN_NET_OPPONENT_PORT");
	if (!value) return;
	char *end;
	errno = 0;
	unsigned long port = strtoul(value, &end, 10);
	if (errno || !*value || *end || !port || port > UINT16_MAX || port == network_player_port || !isNetworkGame)
		input_fail("invalid network opponent port");
	network_opponent_port = (Uint16)port;
#endif
}

bool dev_harness_start_network_session(void)
{
#ifdef WITH_NETWORK
	if (!session.loaded) return false;
	if (strcmp(session.mode, "two-player") || strcmp(session.menu, "none") || session.seed != 32402394)
		input_fail("network session requires two-player mode, no menu and production seed 32402394");
	// Legacy handshake string writes use the packet length as capacity.
#ifdef WITH_SDL2NET
	packet_out_temp->len = packet_out_temp->maxlen;
#endif
	if (network_connect()) input_fail("network session handshake failed");
	network_state_reset();
	dev_harness_start_session();
	has_mouse = false;
	fprintf(stderr, "dev network: connected player=%u local=%u remote=%u peer=%s\n", thisPlayerNum,
	       network_player_port, network_opponent_port, network_opponent_name);
	return true;
#else
	return false;
#endif
}
