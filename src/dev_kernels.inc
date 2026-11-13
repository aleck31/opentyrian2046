#include "raster_kernels.h"

static Uint32 kernel_random(Uint32 *seed)
{
	*seed ^= *seed << 13;
	*seed ^= *seed >> 17;
	*seed ^= *seed << 5;
	return *seed;
}

static void kernel_fill(Uint8 *bytes, size_t count, Uint32 *seed)
{
	for (size_t i = 0; i < count; ++i) bytes[i] = kernel_random(seed);
}

static Uint8 kernel_reference(Uint8 source, Uint8 destination, RenderEffect effect, Uint8 hue, Sint8 value)
{
	int brightness = (Uint8)((source & 15) + value);
	if (brightness > 15) brightness = brightness >= 31 ? 0 : 15;
	switch (effect)
	{
	case RENDER_COPY: return source;
	case RENDER_BLEND: return (source & 240) | (((source & 15) + (destination & 15)) / 2);
	case RENDER_HV_UNSAFE: return hue | ((source & 15) + value);
	case RENDER_HV: return hue | brightness;
	case RENDER_HV_BLEND: return hue | (((destination & 15) + brightness) / 2);
	case RENDER_DARK: return (destination & 240) | ((destination & 15) / 2);
	case RENDER_BLACK: return 0;
	case RENDER_FILTER: return hue | (source & 15);
	case RENDER_SHADE: return (source & 240) | brightness;
	}
	abort();
}

static Uint8 wave_value_fixture(bool lava, Uint8 hue, Uint8 original, Uint8 shifted, Uint8 below, Uint8 above)
{
	if (lava) return ((shifted & 15) * 2 + (below & 15) + (above & 15)) / 4 | 112;
	return (original & 48) ? (((original & 15) + (below & 15)) / 2) | (hue << 4) : original;
}

static void fixture_kernels(void)
{
	FILE *report = fopen(getenv("OPENTYRIAN_KERNEL_TEST"), "wb");
	if (!report) abort();
	raster_init();
	fprintf(report, "OTYRKERNEL1 %d\n", raster_has_neon());
	if (!raster_has_neon()) { fclose(report); exit(EXIT_FAILURE); }
	Uint32 seed = 0x2046cafe;
	const Uint64 rng_before = mt_state_hash();
	Uint64 cases[7] = {0}, bytes[7] = {0}, mismatches = 0;
	Uint8 a[4096], b[4096], expected[4096], src[2048], mask[2048], below[2048], above[2048];
	const Sint8 values[] = {-128, -99, -32, -31, -16, -15, -1, 0, 1, 14, 15, 16, 30, 31, 127};
	const char *names[] = {"masked", "nearest2x", "wave8", "filter", "wave-scenes", "darken", "darken-scenes"};
	for (unsigned family = 0; family < 4; ++family)
		for (unsigned trial = 0; trial < 10000; ++trial)
		{
			kernel_fill(a, sizeof(a), &seed);
			kernel_fill(src, sizeof(src), &seed);
			kernel_fill(mask, sizeof(mask), &seed);
			kernel_fill(below, sizeof(below), &seed);
			kernel_fill(above, sizeof(above), &seed);
			for (size_t i = 0; i < sizeof(mask); i += 3) mask[i] = 0;
			for (size_t i = 0; i < sizeof(src); i += 17) src[i] = 0;
			memcpy(b, a, sizeof(a));
			memcpy(expected, a, sizeof(a));
			const size_t offset = 16 + kernel_random(&seed) % 16;
			const size_t count = trial < 33 ? trial : kernel_random(&seed) % 514;
			const RenderEffect effect = trial % (RENDER_SHADE + 1);
			const Uint8 hue = kernel_random(&seed);
			const Sint8 value = values[trial % COUNTOF(values)];
			if (family == 0)
			{
				for (size_t i = 0; i < count; ++i)
					if (mask[offset+i]) expected[offset+i] = kernel_reference(src[offset+i], expected[offset+i], effect, hue, value);
				raster_masked_row_scalar(a+offset, src+offset, mask+offset, count, effect, hue, value);
				raster_masked_row_neon(b+offset, src+offset, mask+offset, count, effect, hue, value);
			}
			else if (family == 1)
			{
				const size_t pitch = 1100 + kernel_random(&seed) % 32;
				for (size_t i = 0; i < count; ++i)
					if (mask[offset+i*2])
					{
						const Uint8 color = kernel_reference(src[offset+i*2], 0, effect, hue, value);
						expected[offset+i*2] = expected[offset+i*2+1] = color;
						expected[offset+pitch+i*2] = expected[offset+pitch+i*2+1] = color;
					}
				raster_nearest2x_row_scalar(a+offset, a+offset+pitch, src+offset, mask+offset, count, effect, hue, value);
				raster_nearest2x_row_neon(b+offset, b+offset+pitch, src+offset, mask+offset, count, effect, hue, value);
			}
			else if (family == 2)
			{
				const int stride = trial % 2 + 1;
				const bool lava = trial & 2, has_above = trial & 4, alias = trial & 8;
				const int shift = -(int)(trial % 8);
				for (int i = 7; i >= 0; --i)
				{
					const size_t x = offset + i * stride;
					const Uint8 original = alias ? expected[x] : src[x], shifted = alias ? expected[x + shift * stride] : src[x];
					expected[x] = wave_value_fixture(lava, hue, original, shifted, below[x], has_above ? above[x] : 0);
				}
				raster_wave8_scalar(a+offset, alias ? a+offset : src+offset, alias ? a+offset+shift*stride : src+offset,
				                    below+offset, has_above ? above+offset : NULL, stride, lava, hue);
				raster_wave8_neon(b+offset, alias ? b+offset : src+offset, alias ? b+offset+shift*stride : src+offset,
				                  below+offset, has_above ? above+offset : NULL, stride, lava, hue);
			}
			else
			{
				const Sint8 col = values[(trial / 15) % COUNTOF(values)];
				const bool filtration = trial & 1, transparency = trial & 2;
				for (size_t i = 0; i < count; ++i)
				{
					Uint8 *pixel = expected+offset+i;
					if (col != -99 && filtration) *pixel = ((Uint8)col << 4) | (*pixel & 15);
					if (value != -99 && transparency)
					{
						unsigned int brightness = (*pixel & 15) + value;
						*pixel = (*pixel & 240) | (brightness >= 31 ? 0 : MIN(brightness, 15));
					}
				}
				raster_filter_row_scalar(a+offset, count, col, value, filtration, transparency);
				raster_filter_row_neon(b+offset, count, col, value, filtration, transparency);
			}
			mismatches += memcmp(a,b,sizeof(a)) != 0 || memcmp(a,expected,sizeof(a)) != 0;
			++cases[family]; bytes[family] += sizeof(a);
		}
	for (unsigned trial=0; trial<2000; ++trial)
	{
		kernel_fill(a,sizeof(a),&seed); kernel_fill(below,sizeof(below),&seed); kernel_fill(above,sizeof(above),&seed);
		memcpy(b,a,sizeof(a)); memcpy(expected,a,sizeof(a));
		const int stride=trial%2+1, shift=trial%7+1, offset=16+kernel_random(&seed)%16;
		for (int i=7; i>=0; --i)
		{
			const int x=offset+i*stride;
			expected[x]=((expected[x+shift*stride]&15)*2+(below[x]&15)+(above[x]&15))/4|112;
		}
		raster_lava_inplace8_scalar(a+offset,below+offset,above+offset,stride,shift);
		raster_lava_inplace8_neon(b+offset,below+offset,above+offset,stride,shift);
		mismatches+=memcmp(a,b,sizeof(a))!=0 || memcmp(a,expected,sizeof(a))!=0;
		++cases[2]; bytes[2]+=sizeof(a);
	}
	for (unsigned trial=0; trial<4000; ++trial)
	{
		kernel_fill(a,sizeof(a),&seed); kernel_fill(src,sizeof(src),&seed);
		kernel_fill(below,sizeof(below),&seed); kernel_fill(above,sizeof(above),&seed);
		memcpy(b,a,sizeof(a)); memcpy(expected,a,sizeof(a));
		const int offset=32+kernel_random(&seed)%16, shift=trial%7+1;
		const bool inplace=trial>=2000, alias=trial&1, lava=inplace || (trial&2), has_above=trial&4;
		const Uint8 hue=kernel_random(&seed);
		for (int i=15; i>=0; --i)
		{
			const int x=offset+i;
			const Uint8 original=(inplace || alias) ? expected[x] : src[x];
			const Uint8 shifted=inplace ? expected[x+2*shift] : alias ? expected[x-2*shift] : src[x];
			expected[x]=wave_value_fixture(lava,hue,original,shifted,below[x],has_above ? above[x] : 0);
		}
		if (inplace)
		{
			raster_lava_inplace_pairs8_scalar(a+offset,below+offset,has_above ? above+offset : NULL,shift);
			raster_lava_inplace_pairs8_neon(b+offset,below+offset,has_above ? above+offset : NULL,shift);
		}
		else
		{
			raster_wave_pairs8_scalar(a+offset,alias ? a+offset : src+offset,alias ? a+offset-2*shift : src+offset,
			                          below+offset,has_above ? above+offset : NULL,lava,hue);
			raster_wave_pairs8_neon(b+offset,alias ? b+offset : src+offset,alias ? b+offset-2*shift : src+offset,
			                        below+offset,has_above ? above+offset : NULL,lava,hue);
		}
		mismatches+=memcmp(a,b,sizeof(a))!=0 || memcmp(a,expected,sizeof(a))!=0;
		++cases[2]; bytes[2]+=sizeof(a);
	}
	for (int shift=0; shift<=7; ++shift)
	{
		const size_t size=16+2*shift;
		Uint8 *scalar=malloc(size), *vector=malloc(size), *lo=malloc(16), *hi=malloc(16);
		if (!scalar || !vector || !lo || !hi) abort();
		kernel_fill(scalar,size,&seed); kernel_fill(lo,16,&seed); kernel_fill(hi,16,&seed); memcpy(vector,scalar,size);
		if (shift)
		{
			raster_lava_inplace_pairs8_scalar(scalar,lo,hi,shift);
			raster_lava_inplace_pairs8_neon(vector,lo,hi,shift);
		}
		else
		{
			raster_wave_pairs8_scalar(scalar,lo,lo,lo,hi,true,7);
			raster_wave_pairs8_neon(vector,lo,lo,lo,hi,true,7);
		}
		mismatches+=memcmp(scalar,vector,size)!=0; ++cases[2]; bytes[2]+=size;
		free(scalar); free(vector); free(lo); free(hi);
	}
	const size_t tail_counts[] = {7,8,9,15,16,17,24,31,32,33};
	for (unsigned family=0; family<4; ++family)
		for (unsigned n=0; n<COUNTOF(tail_counts); ++n)
		{
			const size_t count=tail_counts[n], size=count*(family==1 ? 2 : 1);
			Uint8 *source=malloc(size), *coverage=malloc(size), *scalar=malloc(size), *vector=malloc(size);
			Uint8 *row_scalar=malloc(size), *row_vector=malloc(size);
			if (!source || !coverage || !scalar || !vector || !row_scalar || !row_vector) abort();
			kernel_fill(source,size,&seed); kernel_fill(coverage,size,&seed); kernel_fill(scalar,size,&seed);
			kernel_fill(row_scalar,size,&seed); memcpy(vector,scalar,size); memcpy(row_vector,row_scalar,size);
			if (family==0 || family==3)
			{
				const RenderEffect effect=family==0 ? RENDER_BLEND : RENDER_COPY;
				raster_masked_row_scalar(scalar,source,coverage,count,effect,0,-1);
				raster_masked_row_neon(vector,source,coverage,count,effect,0,-1);
			}
			else if (family==1)
			{
				raster_nearest2x_row_scalar(scalar,row_scalar,source,coverage,count,RENDER_COPY,0,0);
				raster_nearest2x_row_neon(vector,row_vector,source,coverage,count,RENDER_COPY,0,0);
			}
			else
			{
				raster_filter_row_scalar(scalar,count,7,-1,true,true);
				raster_filter_row_neon(vector,count,7,-1,true,true);
			}
			mismatches+=memcmp(scalar,vector,size)!=0 || memcmp(row_scalar,row_vector,size)!=0;
			const unsigned ledger=family==2 ? 3 : (family==3 ? 0 : family);
			++cases[ledger]; bytes[ledger]+=size*2;
			free(source); free(coverage); free(scalar); free(vector); free(row_scalar); free(row_vector);
		}
	for (int stride=1; stride<=2; ++stride)
	{
		const size_t size=8*stride;
		Uint8 *source=malloc(size), *scalar=malloc(size), *vector=malloc(size);
		if (!source || !scalar || !vector) abort();
		kernel_fill(source,size,&seed); kernel_fill(scalar,size,&seed); memcpy(vector,scalar,size);
		raster_wave8_scalar(scalar,source,source,source,source,stride,true,7);
		raster_wave8_neon(vector,source,source,source,source,stride,true,7);
		mismatches+=memcmp(scalar,vector,size)!=0; ++cases[2]; bytes[2]+=size;
		free(source); free(scalar); free(vector);
	}
	for (int stride=1; stride<=2; ++stride)
		for (int shift=1; shift<=7; ++shift)
		{
			const size_t size=(8+shift)*stride, input=8*stride;
			Uint8 *scalar=malloc(size), *vector=malloc(size), *lo=malloc(input), *hi=malloc(input);
			if (!scalar || !vector || !lo || !hi) abort();
			kernel_fill(scalar,size,&seed); kernel_fill(lo,input,&seed); kernel_fill(hi,input,&seed); memcpy(vector,scalar,size);
			raster_lava_inplace8_scalar(scalar,lo,hi,stride,shift);
			raster_lava_inplace8_neon(vector,lo,hi,stride,shift);
			mismatches+=memcmp(scalar,vector,size)!=0; ++cases[2]; bytes[2]+=size;
			free(scalar); free(vector); free(lo); free(hi);
		}
	for (unsigned effect = 0; effect <= RENDER_SHADE; ++effect)
		for (unsigned value = 0; value < COUNTOF(values); ++value)
			for (unsigned destination = 0; destination < 256; ++destination)
			{
				for (unsigned source = 0; source < 256; ++source)
				{
					src[source] = source; mask[source] = 255;
					a[source] = b[source] = destination;
					expected[source] = kernel_reference(source,destination,effect,0xa5,values[value]);
				}
				raster_masked_row_scalar(a,src,mask,256,effect,0xa5,values[value]);
				raster_masked_row_neon(b,src,mask,256,effect,0xa5,values[value]);
				mismatches += memcmp(a,b,256) != 0 || memcmp(a,expected,256) != 0;
				++cases[0]; bytes[0] += 256;
			}
	for (unsigned scale = 1; scale <= 2; ++scale)
		for (unsigned camera = 0; camera < 2; ++camera)
			for (unsigned lava = 0; lava < 2; ++lava)
				for (unsigned alias = 0; alias < 2; ++alias)
				{
					SDL_Surface *scalar = render_create_target(camera ? 400 : 320, camera ? 232 : 200, scale);
					SDL_Surface *vector = render_create_target(camera ? 400 : 320, camera ? 232 : 200, scale);
					SDL_Surface *source = render_create_target(camera ? 400 : 320, camera ? 232 : 200, scale);
					SDL_Surface *surfaces[] = {scalar,vector,source};
					for (unsigned n = 0; n < COUNTOF(surfaces); ++n)
					{
						RenderTarget *target = render_target_ref(surfaces[n]);
						target->camera = camera;
						target->origin = (SDL_Point){camera ? -40 : 0,camera ? -20 : 0};
					}
					const size_t size = scalar->pitch * scalar->h;
					kernel_fill(scalar->pixels,size,&seed);
					memcpy(vector->pixels,scalar->pixels,size);
					kernel_fill(source->pixels,size,&seed);
					for (unsigned frame = 0; frame < 3; ++frame)
					{
						const Uint8 hue = kernel_random(&seed);
						backgrnd_test_wave(scalar,alias ? scalar : source,lava,hue,false);
						backgrnd_test_wave(vector,alias ? vector : source,lava,hue,true);
						mismatches += memcmp(scalar->pixels,vector->pixels,size) != 0;
						++cases[4]; bytes[4] += size;
					}
					for (unsigned n = 0; n < COUNTOF(surfaces); ++n) SDL_DestroySurface(surfaces[n]);
				}
	for (unsigned trial=0; trial<10000; ++trial)
	{
		kernel_fill(a,sizeof(a),&seed); kernel_fill(above,sizeof(above),&seed);
		memcpy(b,a,sizeof(a)); memcpy(expected,a,sizeof(a));
		const int scale=trial%2+1, offset=64+kernel_random(&seed)%16;
		const size_t count=trial<33 ? trial : kernel_random(&seed)%514;
		const int phase=(int)(kernel_random(&seed)&131071)-65536;
		const bool has_above=trial&2;
		for (size_t i=0; i<count*scale; ++i)
		{
			Uint8 *pixel=expected+offset+i;
			const int noise=(((phase-(int)(i/scale))>>2)+pixel[-2*scale]+(has_above ? above[offset+i] : 0))&15;
			*pixel=(((15*(*pixel&15)+noise)>>4)|(*pixel&240));
		}
		raster_darken_row_scalar(a+offset,has_above ? above+offset : NULL,count,scale,phase);
		raster_darken_row_neon(b+offset,has_above ? above+offset : NULL,count,scale,phase);
		mismatches+=memcmp(a,b,sizeof(a))!=0 || memcmp(a,expected,sizeof(a))!=0;
		++cases[5]; bytes[5]+=sizeof(a);
	}
	for (int scale=1; scale<=2; ++scale)
		for (unsigned n=0; n<COUNTOF(tail_counts); ++n)
		{
			const size_t count=tail_counts[n], prefix=2*scale, size=prefix+count*scale;
			Uint8 *scalar=malloc(size), *vector=malloc(size), *hi=malloc(count*scale);
			if (!scalar || !vector || !hi) abort();
			kernel_fill(scalar,size,&seed); kernel_fill(hi,count*scale,&seed); memcpy(vector,scalar,size);
			raster_darken_row_scalar(scalar+prefix,hi,count,scale,-65535);
			raster_darken_row_neon(vector+prefix,hi,count,scale,-65535);
			mismatches+=memcmp(scalar,vector,size)!=0; ++cases[5]; bytes[5]+=size;
			free(scalar); free(vector); free(hi);
		}
	const SDL_Rect darken_worlds[]={{0,0,320,200},{-12,-32,344,248},{-40,-20,400,232}};
	const JE_word neats[]={0,1,32768,65535};
	for (unsigned scale=1; scale<=2; ++scale)
		for (unsigned world=0; world<COUNTOF(darken_worlds); ++world)
			for (unsigned n=0; n<COUNTOF(neats); ++n)
			{
				const SDL_Rect rect=darken_worlds[world];
				SDL_Surface *scalar=render_create_target(rect.w,rect.h,scale), *vector=render_create_target(rect.w,rect.h,scale);
				SDL_Surface *surfaces[]={scalar,vector};
				for (unsigned k=0; k<COUNTOF(surfaces); ++k)
				{
					RenderTarget *target=render_target_ref(surfaces[k]);
					target->camera=world!=0; target->origin=(SDL_Point){rect.x,rect.y};
				}
				const size_t size=scalar->pitch*scalar->h;
				kernel_fill(scalar->pixels,size,&seed); memcpy(vector->pixels,scalar->pixels,size);
				for (unsigned frame=0; frame<3; ++frame)
				{
					backgrnd_test_darken(scalar,neats[n],false);
					backgrnd_test_darken(vector,neats[n],true);
					mismatches+=memcmp(scalar->pixels,vector->pixels,size)!=0;
					++cases[6]; bytes[6]+=size;
				}
				for (unsigned k=0; k<COUNTOF(surfaces); ++k) SDL_DestroySurface(surfaces[k]);
			}
	mismatches += mt_state_hash() != rng_before;
	Uint64 total_cases=0,total_bytes=0;
	for (unsigned i=0; i<COUNTOF(names); ++i)
	{
		fprintf(report,"K %s %llu %llu\n",names[i],(unsigned long long)cases[i],(unsigned long long)bytes[i]);
		total_cases+=cases[i]; total_bytes+=bytes[i];
	}
	fprintf(report,"E %llu %llu %llu\n",(unsigned long long)total_cases,(unsigned long long)total_bytes,(unsigned long long)mismatches);
	fclose(report);
	printf("kernel equivalence: %llu cases, %llu backing bytes, %llu mismatches\n",(unsigned long long)total_cases,(unsigned long long)total_bytes,(unsigned long long)mismatches);
	exit(mismatches ? EXIT_FAILURE : EXIT_SUCCESS);
}
