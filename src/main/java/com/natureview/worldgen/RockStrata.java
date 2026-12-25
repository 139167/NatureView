package com.natureview.worldgen;

/**
 * Deterministic geological variation so cliffs expose colored strata and
 * intrusions instead of one uninterrupted gray stone wall.
 */
public final class RockStrata {
	private RockStrata() {
	}

	public static RockType typeAt(long seed, int blockX, int blockY, int blockZ) {
		double bedding = 0.55 * CoordinateNoise.sample(
				blockX / 210.0,
				blockY / 42.0,
				seed,
				701)
				+ 0.45 * CoordinateNoise.sample(
						blockZ / 185.0,
						blockY / 38.0,
						seed,
						702);
		double inclusions = 0.60 * CoordinateNoise.sample(
				blockX / 66.0 + blockY / 130.0,
				blockZ / 74.0 - blockY / 110.0,
				seed,
				703)
				+ 0.40 * CoordinateNoise.sample(
						(blockX + blockZ) / 95.0 + blockY / 170.0,
						(blockZ - blockX) / 88.0,
						seed,
						704);
		double rockSignal = 0.65 * bedding + 0.35 * inclusions;

		if (rockSignal < -0.42) {
			return RockType.GRANITE;
		}
		if (rockSignal > 0.43) {
			return RockType.TUFF;
		}
		if (inclusions > 0.30) {
			return RockType.ANDESITE;
		}
		if (inclusions < -0.30) {
			return RockType.DIORITE;
		}
		return RockType.STONE;
	}
}
