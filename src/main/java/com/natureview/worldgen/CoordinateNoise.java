package com.natureview.worldgen;

/**
 * Allocation-free, seed-addressed value noise for world-scale fields.
 *
 * <p>Only integer hashing and a small fixed sequence of IEEE-754 arithmetic
 * operations are used. The same coordinate and seeds therefore sample the same
 * value on every supported JVM.</p>
 */
final class CoordinateNoise {
	private static final double SIGNED_UNIT_SCALE = 2.0 / 0xFFFFFF;

	private CoordinateNoise() {
	}

	static double sample(double x, double z, long seed, int channel) {
		long x0 = (long) Math.floor(x);
		long z0 = (long) Math.floor(z);
		double fx = x - x0;
		double fz = z - z0;
		double u = fade(fx);
		double v = fade(fz);

		double southwest = lattice(x0, z0, seed, channel);
		double southeast = lattice(x0 + 1, z0, seed, channel);
		double northwest = lattice(x0, z0 + 1, seed, channel);
		double northeast = lattice(x0 + 1, z0 + 1, seed, channel);
		double south = lerp(southwest, southeast, u);
		double north = lerp(northwest, northeast, u);
		return lerp(south, north, v);
	}

	static long hash(long seed, long x, long z, int channel) {
		return mix64(seed
				^ (x * 0x9E3779B97F4A7C15L)
				^ (z * 0xC2B2AE3D27D4EB4FL)
				^ ((long) channel * 0x165667B19E3779F9L));
	}

	/**
	 * @return a uniformly distributed fixed-point fraction in [0, 1,000,000)
	 */
	static int fraction(long seed, long x, long z, int channel) {
		long highBits = (hash(seed, x, z, channel) >>> 40) & 0xFFFFFFL;
		return (int) (highBits * 1_000_000L / 0x1000000L);
	}

	private static double lattice(long x, long z, long seed, int channel) {
		long mixed = seed
				^ (x * 0x9E3779B97F4A7C15L)
				^ (z * 0xC2B2AE3D27D4EB4FL)
				^ ((long) channel * 0x165667B19E3779F9L);
		long hash = mix64(mixed);
		int mantissa = (int) ((hash >>> 40) & 0xFFFFFFL);
		return mantissa * SIGNED_UNIT_SCALE - 1.0;
	}

	private static double fade(double value) {
		return value * value * value * (value * (value * 6.0 - 15.0) + 10.0);
	}

	private static double lerp(double from, double to, double amount) {
		return from + (to - from) * amount;
	}

	private static long mix64(long value) {
		long mixed = value;
		mixed = (mixed ^ (mixed >>> 30)) * 0xBF58476D1CE4E5B9L;
		mixed = (mixed ^ (mixed >>> 27)) * 0x94D049BB133111EBL;
		return mixed ^ (mixed >>> 31);
	}
}
