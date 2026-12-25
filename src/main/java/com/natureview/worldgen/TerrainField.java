package com.natureview.worldgen;

/**
 * The first NatureView hero-place terrain field.
 *
 * <p>The initial 2 km square is arranged like a natural amphitheatre: a western
 * sea and coast, rising forested hills, a mountain range with folded ridges,
 * and a river system that climbs from the sea into the range. Temperature and
 * moisture are sampled with the geometry so snow lines, valleys and rain shadow
 * are consequences of the same landscape instead of unrelated decoration.</p>
 *
 * <p>The vanilla height envelope is kept for the first playable slice. This
 * class is deliberately pure Java and Minecraft-free: the same sampler can be
 * tested, rendered offline and later consumed by Fabric world generation.</p>
 */
public final class TerrainField {
	public static final int MIN_Y = -64;
	public static final int MAX_Y = 320;
	public static final int SEA_LEVEL_Y = 63;
	public static final int HERO_REGION_SIZE_BLOCKS = 2_048;
	public static final int HERO_REGION_MIN_BLOCK = -1_024;
	public static final int HERO_REGION_MAX_BLOCK = 1_023;

	private static final int MIN_GROUND_Y = 20;
	private static final int MAX_GROUND_Y = 300;
	private static final double LAPSE_RATE_MILLI_DEGREES_PER_BLOCK = 72.0;

	private final long seed;

	public TerrainField(long seed) {
		this.seed = seed;
	}

	public long seed() {
		return seed;
	}

	public TerrainSample sample(int blockX, int blockZ) {
		double x = blockX;
		double z = blockZ;

		double coastX = -610.0
				+ 150.0 * CoordinateNoise.sample(z / 560.0, 13.7, seed, 101)
				+ 60.0 * CoordinateNoise.sample(z / 190.0, -29.4, seed, 102);
		double inland = x - coastX;
		double coastBlend = smoothstep(-180.0, 260.0, inland);

		double oceanFloor = 39.0
				+ 15.0 * CoordinateNoise.sample(x / 420.0, z / 420.0, seed, 201)
				+ 6.0 * CoordinateNoise.sample(x / 130.0, z / 130.0, seed, 202);
		double inlandReach = smoothstep(0.0, 900.0, inland);
		double hills = fbm(x / 420.0, z / 420.0, seed, 210, 5, 2.03, 0.5);
		double rollingMassifs = ridgedFbm(x / 270.0, z / 230.0, seed, 230, 4);
		double hillAmplitude = 18.0 + 62.0 * inlandReach;
		double landBase = 65.0
				+ 9.0 * CoordinateNoise.sample(x / 300.0, z / 300.0, seed, 203)
				+ hillAmplitude * hills
				+ inlandReach * (23.0 * rollingMassifs - 7.0);
		double ground = lerp(oceanFloor, landBase, coastBlend);

		double rangeCenterX = 285.0
				+ 170.0 * CoordinateNoise.sample(z / 930.0, 4.1, seed, 301)
				+ 60.0 * CoordinateNoise.sample(z / 310.0, -18.0, seed, 302);
		double rangeHalfWidth = 300.0
				+ 65.0 * CoordinateNoise.sample(z / 650.0, 8.5, seed, 303);
		double rangeDistance = Math.abs(x - rangeCenterX) / rangeHalfWidth;
		double mountainMask = 1.0 - smoothstep(0.05, 1.22, rangeDistance);
		double rangeStrength = clamp(
				0.78 + 0.22 * CoordinateNoise.sample(z / 480.0, 21.0, seed, 304),
				0.52,
				1.0);
		double foldedRidges = ridgedFbm(x / 410.0, z / 330.0, seed, 310, 5);
		double fineRidges = ridgedFbm((x + z * 0.27) / 185.0, (z - x * 0.11) / 235.0, seed, 320, 4);
		double ridgeCharacter = smoothstep(0.38, 0.84, foldedRidges * 0.68 + fineRidges * 0.32);
		double mountainLift = mountainMask * rangeStrength * (48.0 + 190.0 * ridgeCharacter);
		ground += mountainLift;

		double riverCenterZ = -115.0
				+ 160.0 * CoordinateNoise.sample(x / 690.0, 2.7, seed, 401)
				+ 52.0 * CoordinateNoise.sample(x / 235.0, -7.3, seed, 402);
		double riverDistance = Math.abs(z - riverCenterZ);
		double upstream = smoothstep(-180.0, 760.0, inland);
		double channelHalfWidth = 9.0 + 20.0 * (1.0 - upstream);
		double valleyHalfWidth = 90.0 + 118.0 * (1.0 - upstream);
		double riverReach = smoothstep(-30.0, 150.0, inland);
		double valleyMask = (1.0 - smoothstep(channelHalfWidth, valleyHalfWidth, riverDistance)) * riverReach;
		double riverSurfaceY = SEA_LEVEL_Y + Math.max(0.0, inland) * 0.055;
		double valleyFloor = riverSurfaceY
				- 4.0
				+ Math.max(0.0, riverDistance - channelHalfWidth) * 0.07;
		ground = lerp(ground, Math.min(ground, valleyFloor), valleyMask);

		int groundY = clamp((int) Math.round(ground), MIN_GROUND_Y, MAX_GROUND_Y);
		int waterSurfaceY = TerrainSample.NO_WATER;
		if (groundY < SEA_LEVEL_Y && coastBlend < 0.98) {
			waterSurfaceY = SEA_LEVEL_Y;
		}

		if (riverReach > 0.1 && riverDistance <= channelHalfWidth && ground < riverSurfaceY) {
			int candidate = (int) Math.round(riverSurfaceY);
			if (candidate > groundY) {
				waterSurfaceY = Math.max(waterSurfaceY, candidate);
			}
		}

		double seaLevelTemperature = 15_500.0
				+ 3_200.0 * CoordinateNoise.sample(x / 900.0, z / 750.0, seed, 501)
				+ 900.0 * CoordinateNoise.sample(x / 240.0, z / 260.0, seed, 502);
		int snowLineY = clamp(
				(int) Math.round(seaLevelTemperature / LAPSE_RATE_MILLI_DEGREES_PER_BLOCK),
				MIN_GROUND_Y,
				MAX_GROUND_Y);
		int temperatureMilli = (int) Math.round(
				seaLevelTemperature - Math.max(0, groundY - SEA_LEVEL_Y) * LAPSE_RATE_MILLI_DEGREES_PER_BLOCK);

		double windwardMoisture = 850_000.0
				+ 120_000.0 * fbm(x / 760.0, z / 620.0, seed, 510, 3, 2.0, 0.5);
		double leewardDistance = x - rangeCenterX;
		double rainShadow = smoothstep(0.0, 470.0, leewardDistance) * 300_000.0;
		int moisture = clamp(
				(int) Math.round(windwardMoisture - rainShadow),
				80_000,
				1_000_000);
		int riverInfluence = clamp((int) Math.round(valleyMask * 1_000_000.0), 0, 1_000_000);

		TerrainKind kind = classify(
				groundY,
				waterSurfaceY,
				snowLineY,
				coastBlend,
				mountainMask,
				valleyMask,
				riverReach);

		return new TerrainSample(
				groundY,
				waterSurfaceY,
				snowLineY,
				temperatureMilli,
				moisture,
				riverInfluence,
				kind);
	}

	private TerrainKind classify(
			int groundY,
			int waterSurfaceY,
			int snowLineY,
			double coastBlend,
			double mountainMask,
			double valleyMask,
			double riverReach) {
		if (waterSurfaceY != TerrainSample.NO_WATER) {
			if (waterSurfaceY > SEA_LEVEL_Y || valleyMask > 0.05 || riverReach > 0.2) {
				return TerrainKind.RIVER;
			}

			return TerrainKind.OCEAN;
		}

		if (coastBlend < 0.98 && groundY <= SEA_LEVEL_Y + 3) {
			return TerrainKind.BEACH;
		}

		if (groundY >= snowLineY) {
			return TerrainKind.SNOW_PEAK;
		}

		if (mountainMask > 0.22 && groundY >= 112) {
			return TerrainKind.MOUNTAIN;
		}

		if (valleyMask > 0.28) {
			return TerrainKind.VALLEY;
		}

		if (groundY >= 118) {
			return TerrainKind.HIGHLAND;
		}

		return TerrainKind.LOWLAND;
	}

	private double fbm(
			double x,
			double z,
			long noiseSeed,
			int channel,
			int octaves,
			double frequency,
			double persistence) {
		double sum = 0.0;
		double amplitude = 1.0;
		double frequencyScale = 1.0;
		double totalAmplitude = 0.0;

		for (int octave = 0; octave < octaves; octave++) {
			sum += amplitude * CoordinateNoise.sample(
					x * frequencyScale,
					z * frequencyScale,
					noiseSeed,
					channel + octave);
			totalAmplitude += amplitude;
			amplitude *= persistence;
			frequencyScale *= frequency;
		}

		return sum / totalAmplitude;
	}

	private double ridgedFbm(double x, double z, long noiseSeed, int channel, int octaves) {
		double sum = 0.0;
		double amplitude = 1.0;
		double frequencyScale = 1.0;
		double totalAmplitude = 0.0;

		for (int octave = 0; octave < octaves; octave++) {
			double sample = CoordinateNoise.sample(
					x * frequencyScale,
					z * frequencyScale,
					noiseSeed,
					channel + octave);
			double ridge = 1.0 - Math.min(1.0, Math.abs(sample));
			double folded = ridge * (1.4 - 0.4 * ridge);
			sum += amplitude * folded;
			totalAmplitude += amplitude;
			amplitude *= 0.5;
			frequencyScale *= 2.07;
		}

		return sum / totalAmplitude;
	}

	private static double smoothstep(double edge0, double edge1, double value) {
		double t = clamp((value - edge0) / (edge1 - edge0), 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	private static double lerp(double from, double to, double amount) {
		return from + (to - from) * amount;
	}

	private static double clamp(double value, double minimum, double maximum) {
		return Math.max(minimum, Math.min(maximum, value));
	}

	private static int clamp(int value, int minimum, int maximum) {
		return Math.max(minimum, Math.min(maximum, value));
	}
}
