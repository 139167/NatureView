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
	private static final int MAX_GROUND_Y = 312;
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

		double coastX = coastXAt(z);
		double inland = x - coastX;
		double coastBlend = smoothstep(-190.0, 230.0, inland);

		double oceanFloor = 34.0
				+ 17.0 * CoordinateNoise.sample(x / 430.0, z / 430.0, seed, 201)
				+ 7.0 * CoordinateNoise.sample(x / 125.0, z / 125.0, seed, 202);
		double inlandReach = smoothstep(0.0, 1_000.0, inland);
		double hills = fbm(x / 440.0, z / 400.0, seed, 210, 5, 2.03, 0.52);
		double rollingMassifs = ridgedFbm(x / 285.0, z / 240.0, seed, 230, 4);
		double hillAmplitude = 22.0 + 82.0 * inlandReach;
		double landBase = 64.0
				+ 13.0 * CoordinateNoise.sample(x / 330.0, z / 310.0, seed, 203)
				+ hillAmplitude * hills
				+ inlandReach * (31.0 * rollingMassifs - 11.0);
		double ground = lerp(oceanFloor, landBase, coastBlend);

		double rangeCenterX = rangeCenterX(z);
		double rangeHalfWidth = rangeHalfWidth(z);
		double rangeDistance = Math.abs(x - rangeCenterX) / rangeHalfWidth;
		double mountainMask = 1.0 - smoothstep(0.12, 1.28, rangeDistance);
		double rangeStrength = rangeStrength(z);
		double warpX = 110.0 * CoordinateNoise.sample(x / 760.0, z / 760.0, seed, 311)
				+ 38.0 * CoordinateNoise.sample(x / 260.0, z / 260.0, seed, 312);
		double warpZ = 105.0 * CoordinateNoise.sample(x / 720.0, z / 720.0, seed, 313)
				+ 34.0 * CoordinateNoise.sample(x / 245.0, z / 245.0, seed, 314);
		double warpedX = x + warpX;
		double warpedZ = z + warpZ;
		double foldedRidges = ridgedFbm(warpedX / 520.0, warpedZ / 390.0, seed, 315, 6);
		double mountainSpurs = ridgedFbm(
				(warpedX * 0.82 + warpedZ * 0.57) / 260.0,
				(-warpedX * 0.57 + warpedZ * 0.82) / 330.0,
				seed,
				325,
				5);
		double fineRidges = ridgedFbm(warpedX / 105.0, warpedZ / 100.0, seed, 335, 4);
		double ridgeCharacter = smoothstep(
				0.50,
				0.93,
				foldedRidges * 0.46 + mountainSpurs * 0.36 + fineRidges * 0.18);
		double summitSignal = smoothstep(
				0.62,
				0.96,
				ridgeCharacter * (0.68 + 0.32 * fineRidges));
		double cirqueSignal = fbm(warpedX / 310.0, warpedZ / 280.0, seed, 345, 3, 2.0, 0.5);
		double cirqueCut = smoothstep(0.30, 0.72, cirqueSignal)
				* mountainMask
				* mountainMask
				* rangeStrength;
		double fractureSignal = Math.abs(fbm(warpedX / 170.0, warpedZ / 145.0, seed, 350, 3, 2.0, 0.5));
		double ravineCut = (1.0 - smoothstep(0.0, 0.22, fractureSignal))
				* mountainMask
				* mountainMask
				* rangeStrength
				* (0.35 + 0.65 * (1.0 - ridgeCharacter));
		double massifVariation = fbm(warpedX / 820.0, warpedZ / 700.0, seed, 340, 3, 2.0, 0.5);
		double massifScale = 0.82 + 0.18 * (massifVariation + 1.0) * 0.5;
		double mountainLift =
				mountainMask * rangeStrength * massifScale * (24.0 + 225.0 * ridgeCharacter)
						+ mountainMask * rangeStrength * summitSignal * 62.0;
		ground += mountainLift;
		ground -= cirqueCut * 31.0 + ravineCut * 26.0;

		double spurReach = 1.0 - smoothstep(0.58, 1.72, rangeDistance);
		ground += spurReach * rangeStrength * (14.0 + 44.0 * mountainSpurs);

		// Downwind of the range, descending dry air feeds a red-bed plateau
		// province. Rare large drainage lines incise mesas into canyon country.
		double leewardReach = smoothstep(rangeCenterX + 90.0, rangeCenterX + 540.0, x);
		double dryMesaNoise = fbm(x / 500.0, z / 440.0, seed, 360, 4, 2.0, 0.52);
		double dryMesa = smoothstep(-0.10, 0.32, dryMesaNoise);
		double dryFracture = Math.abs(fbm(x / 230.0, z / 190.0, seed, 365, 3, 2.0, 0.5));
		double dryCanyon = 1.0 - smoothstep(0.025, 0.15, dryFracture);
		ground += leewardReach * (24.0 + 52.0 * dryMesa);
		ground -= leewardReach * dryCanyon * (30.0 + 22.0 * dryMesa);
		double dryPlateauMask = leewardReach;

		double riverCenterZ = mainRiverCenterZ(x);
		double riverDistance = Math.abs(z - riverCenterZ);
		double upstream = smoothstep(-150.0, 900.0, inland);
		double channelHalfWidth = 10.0 + 24.0 * (1.0 - upstream);
		double valleyHalfWidth = 100.0 + 150.0 * (1.0 - upstream);
		double riverReach = smoothstep(-30.0, 150.0, inland);
		double valleyMask = (1.0 - smoothstep(channelHalfWidth, valleyHalfWidth, riverDistance)) * riverReach;
		double riverSurfaceY = riverSurfaceY(x, z);
		double valleyFloor = riverSurfaceY
				- 5.0
				+ Math.max(0.0, riverDistance - channelHalfWidth) * 0.16;
		ground = lerp(ground, Math.min(ground, valleyFloor), valleyMask);

		double joinX = 185.0;
		double joinZ = mainRiverCenterZ(joinX);
		double tributaryCenterX = joinX
				+ 0.16 * (z - joinZ)
				+ 105.0 * CoordinateNoise.sample(z / 360.0, 17.1, seed, 410)
				+ 42.0 * CoordinateNoise.sample(z / 130.0, -8.5, seed, 411);
		double tributaryDistance = Math.abs(x - tributaryCenterX);
		double tributaryActive = 1.0 - smoothstep(joinZ - 60.0, joinZ + 45.0, z);
		double tributaryProgress = smoothstep(joinZ - 850.0, joinZ, z);
		double tributaryChannel = 7.0 + 11.0 * tributaryProgress;
		double tributaryValley = 70.0 + 85.0 * tributaryProgress;
		double tributaryMask =
				(1.0 - smoothstep(tributaryChannel, tributaryValley, tributaryDistance))
						* tributaryActive
						* riverReach;
		double tributarySurfaceY = riverSurfaceY(joinX, joinZ)
				+ 2.0 * Math.floor(Math.max(0.0, joinZ - z) / 42.0);
		double tributaryFloor = tributarySurfaceY
				- 4.0
				+ Math.max(0.0, tributaryDistance - tributaryChannel) * 0.15;
		ground = lerp(ground, Math.min(ground, tributaryFloor), tributaryMask);
		valleyMask = Math.max(valleyMask, tributaryMask);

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

		if (tributaryActive > 0.1
				&& tributaryDistance <= tributaryChannel
				&& ground < tributarySurfaceY) {
			int candidate = (int) Math.round(tributarySurfaceY);
			if (candidate > groundY) {
				waterSurfaceY = Math.max(waterSurfaceY, candidate);
			}
		}

		double oceanMoisture = 885_000.0
				+ 120_000.0 * fbm(x / 760.0, z / 620.0, seed, 510, 3, 2.0, 0.5);
		double windSlope = (((CoordinateNoise.hash(seed, 0, 0, 601) & 0xFFFFL) / 65_535.0) - 0.5) * 0.55;
		double windEast = 1.0 / Math.sqrt(1.0 + windSlope * windSlope);
		double windNorth = windSlope * windEast;
		double upwindBarrier = Math.max(
				Math.max(
						orographicPotentialAt(x - windEast * 120.0, z - windNorth * 120.0),
						orographicPotentialAt(x - windEast * 420.0, z - windNorth * 420.0)),
				orographicPotentialAt(x - windEast * 780.0, z - windNorth * 780.0));
		double barrierChange = mountainMask * rangeStrength - upwindBarrier;
		double orographicRain = Math.max(0.0, barrierChange) * 270_000.0;
		double rainShadow = Math.max(0.0, -barrierChange) * 350_000.0;
		int moisture = clamp(
				(int) Math.round(oceanMoisture + orographicRain - rainShadow),
				120_000,
				1_000_000);

		double seaLevelTemperature = 15_500.0
				+ 3_200.0 * CoordinateNoise.sample(x / 900.0, z / 750.0, seed, 501)
				+ 900.0 * CoordinateNoise.sample(x / 240.0, z / 260.0, seed, 502);
		double maritimeSnowShift = (moisture - 450_000.0) * 24.0 / 550_000.0;
		int snowLineY = clamp(
				(int) Math.round(
						seaLevelTemperature / LAPSE_RATE_MILLI_DEGREES_PER_BLOCK - maritimeSnowShift),
				MIN_GROUND_Y,
				MAX_GROUND_Y);
		int temperatureMilli = (int) Math.round(
				seaLevelTemperature - Math.max(0, groundY - SEA_LEVEL_Y) * LAPSE_RATE_MILLI_DEGREES_PER_BLOCK);
		int riverInfluence = clamp((int) Math.round(valleyMask * 1_000_000.0), 0, 1_000_000);

		TerrainKind kind = classify(
				groundY,
				waterSurfaceY,
				snowLineY,
				coastBlend,
				mountainMask,
				valleyMask,
				riverReach,
				dryPlateauMask,
				moisture);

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
			double riverReach,
			double dryPlateauMask,
			int moisture) {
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

		if (mountainMask > 0.18 && groundY >= 108) {
			return TerrainKind.MOUNTAIN;
		}

		if (dryPlateauMask > 0.35 && moisture < 700_000 && groundY >= 72) {
			return TerrainKind.DRY_PLATEAU;
		}

		if (valleyMask > 0.28) {
			return TerrainKind.VALLEY;
		}

		if (groundY >= 118) {
			return TerrainKind.HIGHLAND;
		}

		return TerrainKind.LOWLAND;
	}

	private double coastXAt(double z) {
		return -675.0
				+ 185.0 * CoordinateNoise.sample(z / 600.0, 13.7, seed, 101)
				+ 68.0 * CoordinateNoise.sample(z / 210.0, -29.4, seed, 102);
	}

	private double mainRiverCenterZ(double x) {
		return -95.0
				+ 240.0 * CoordinateNoise.sample(x / 610.0, 12.3, seed, 401)
				+ 105.0 * CoordinateNoise.sample(x / 225.0, -9.1, seed, 402)
				+ 32.0 * CoordinateNoise.sample(x / 82.0, 3.6, seed, 403);
	}

	private double rangeCenterX(double z) {
		return 150.0
				+ 0.32 * z
				+ 150.0 * CoordinateNoise.sample(z / 980.0, 4.1, seed, 301)
				+ 55.0 * CoordinateNoise.sample(z / 320.0, -18.0, seed, 302);
	}

	private double rangeHalfWidth(double z) {
		return 345.0 + 72.0 * CoordinateNoise.sample(z / 680.0, 8.5, seed, 303);
	}

	private double rangeStrength(double z) {
		return clamp(
				0.78 + 0.22 * CoordinateNoise.sample(z / 460.0, 21.0, seed, 304),
				0.50,
				1.0);
	}

	private double orographicPotentialAt(double x, double z) {
		double distance = Math.abs(x - rangeCenterX(z)) / rangeHalfWidth(z);
		return (1.0 - smoothstep(0.12, 1.28, distance)) * rangeStrength(z);
	}

	/**
	 * Discrete reaches turn an otherwise continuous slope into pools separated
	 * by occasional short falls instead of a staircase every few blocks.
	 */
	private double riverSurfaceY(double x, double z) {
		double inlandDistance = Math.max(0.0, x - coastXAt(z));
		return SEA_LEVEL_Y + 2.0 * Math.floor(inlandDistance / 64.0);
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
