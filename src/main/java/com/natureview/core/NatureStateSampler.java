package com.natureview.core;

/**
 * Seed- and tick-addressed provisional weather sampler.
 *
 * <p>M1 models smooth, reproducible environmental drivers rather than claiming
 * to simulate atmospheric physics. Keeping the sampler purely arithmetic means
 * sampling the same tick always produces the same state, regardless of how the
 * server reached that tick.</p>
 */
final class NatureStateSampler {
	private static final int UNIT = NaturalFields.PARTS_PER_MILLION;

	private NatureStateSampler() {
	}

	static NatureState sample(long seed, long tick) {
		long windEast = (
				(long) signedValueNoise(seed, tick, 11, 86_400) * 16_000
						+ (long) signedValueNoise(seed, tick, 12, 26_000) * 9_000
						+ (long) signedValueNoise(seed, tick, 13, 2_400) * 5_000)
				/ UNIT;
		long windNorth = (
				(long) signedValueNoise(seed, tick, 21, 103_000) * 16_000
						+ (long) signedValueNoise(seed, tick, 22, 37_000) * 9_000
						+ (long) signedValueNoise(seed, tick, 23, 3_100) * 5_000)
				/ UNIT;

		long cloudCover = 480_000L
				+ (
				(long) signedValueNoise(seed, tick, 31, 72_000) * 260_000
						+ (long) signedValueNoise(seed, tick, 32, 19_000) * 160_000
						+ (long) signedValueNoise(seed, tick, 33, 4_200) * 70_000)
				/ UNIT;
		cloudCover = clamp(cloudCover, 0, UNIT);

		long precipitation = 0;
		long rainExcess = cloudCover - 600_000L;
		if (rainExcess > 0) {
			precipitation = rainExcess * 60_000L / 400_000L;
		}

		long temperature = 11_000L
				+ (
				(long) signedValueNoise(seed, tick, 41, 288_000) * 12_000
						+ (long) signedValueNoise(seed, tick, 42, 48_000) * 5_000)
				/ UNIT;

		long warmDryness = Math.max(0, temperature - 20_000L) * 4L;
		long soilMoisture = 220_000L + cloudCover * 300_000L / UNIT + precipitation * 6L - warmDryness;
		soilMoisture = clamp(soilMoisture, 0, UNIT);

		return new NatureState(
				seed,
				tick,
				new NaturalFields(
						(int) windEast,
						(int) windNorth,
						(int) cloudCover,
						(int) precipitation,
						(int) temperature,
						(int) soilMoisture));
	}

	/**
	 * Value noise smoothly interpolated between seed-addressed samples.
	 *
	 * @return a signed value in [-1,000,000, 1,000,000]
	 */
	private static int signedValueNoise(long seed, long tick, int channel, int periodTicks) {
		long bucket = Math.floorDiv(tick, periodTicks);
		long offset = Math.floorMod(tick, periodTicks);
		int from = signedSample(seed, bucket, channel);
		int to = signedSample(seed, bucket + 1, channel);

		long linearWeight = offset * UNIT / periodTicks;
		long smoothWeight = linearWeight
				* linearWeight
				* (3L * UNIT - 2L * linearWeight)
				/ (1L * UNIT * UNIT);
		long interpolated = from + (long) (to - from) * smoothWeight / UNIT;
		return (int) interpolated;
	}

	private static int signedSample(long seed, long bucket, int channel) {
		long key = seed
				^ mix64(bucket)
				^ mix64((long) channel * 0x9E3779B97F4A7C15L);
		long unsignedUnit = (mix64(key) >>> 32) & 0xFFFF_FFFFL;
		long scaled = (unsignedUnit * (2L * UNIT)) >>> 32;
		return (int) scaled - UNIT;
	}

	private static long mix64(long value) {
		long mixed = value;
		mixed = (mixed ^ (mixed >>> 30)) * 0xBF58476D1CE4E5B9L;
		mixed = (mixed ^ (mixed >>> 27)) * 0x94D049BB133111EBL;
		return mixed ^ (mixed >>> 31);
	}

	private static long clamp(long value, long minimum, long maximum) {
		return Math.max(minimum, Math.min(maximum, value));
	}
}
