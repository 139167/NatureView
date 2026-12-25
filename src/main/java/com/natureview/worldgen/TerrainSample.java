package com.natureview.worldgen;

/**
 * A deterministic vertical column of terrain and its local climate context.
 *
 * @param groundY top solid terrain height in world blocks
 * @param waterSurfaceY water surface height, or {@link #NO_WATER}
 * @param snowLineY lowest ground height that can retain snow at this column
 * @param temperatureMilliDegreesCelsius local ground temperature
 * @param moisturePartsPerMillion local moisture in [0, 1,000,000]
 * @param riverInfluencePartsPerMillion strength of valley carving in [0, 1,000,000]
 * @param kind coarse terrain role used by gameplay and diagnostics
 */
public record TerrainSample(
		int groundY,
		int waterSurfaceY,
		int snowLineY,
		int temperatureMilliDegreesCelsius,
		int moisturePartsPerMillion,
		int riverInfluencePartsPerMillion,
		TerrainKind kind) {
	public static final int NO_WATER = Integer.MIN_VALUE;

	public TerrainSample {
		if (groundY < TerrainField.MIN_Y || groundY > TerrainField.MAX_Y) {
			throw new IllegalArgumentException("groundY outside world bounds: " + groundY);
		}

		if (waterSurfaceY != NO_WATER && waterSurfaceY <= groundY) {
			throw new IllegalArgumentException("water must sit above solid ground");
		}

		if (snowLineY < TerrainField.MIN_Y || snowLineY > TerrainField.MAX_Y) {
			throw new IllegalArgumentException("snowLineY outside world bounds: " + snowLineY);
		}

		if (moisturePartsPerMillion < 0 || moisturePartsPerMillion > 1_000_000) {
			throw new IllegalArgumentException("moisture outside [0, 1,000,000]");
		}

		if (riverInfluencePartsPerMillion < 0 || riverInfluencePartsPerMillion > 1_000_000) {
			throw new IllegalArgumentException("river influence outside [0, 1,000,000]");
		}

		if (kind == null) {
			throw new NullPointerException("kind");
		}
	}

	public boolean hasWater() {
		return waterSurfaceY != NO_WATER;
	}

	public int waterDepth() {
		return hasWater() ? waterSurfaceY - groundY : 0;
	}

	public boolean retainsSnow() {
		return groundY >= snowLineY;
	}

	public double temperatureCelsius() {
		return temperatureMilliDegreesCelsius / 1_000.0;
	}

	public double moisture() {
		return moisturePartsPerMillion / 1_000_000.0;
	}
}
