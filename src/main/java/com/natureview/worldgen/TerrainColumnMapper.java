package com.natureview.worldgen;

/**
 * Converts a sampled terrain column into the vertical block-material sequence.
 *
 * <p>This remains Minecraft-free so world rules can be tested quickly and
 * deterministically before Fabric maps them onto concrete block states.</p>
 */
public final class TerrainColumnMapper {
	private static final int BEDROCK_LAYERS = 5;
	private static final int SOIL_DEPTH = 3;

	private TerrainColumnMapper() {
	}

	public static TerrainMaterial materialAt(TerrainSample sample, int blockY) {
		return materialAt(sample, blockY, 0);
	}

	public static TerrainMaterial materialAt(
			TerrainSample sample,
			int blockY,
			int slopePermille) {
		if (blockY < TerrainField.MIN_Y || blockY > TerrainField.MAX_Y) {
			throw new IllegalArgumentException("blockY outside world bounds: " + blockY);
		}

		if (slopePermille < 0) {
			throw new IllegalArgumentException("slope must not be negative: " + slopePermille);
		}

		TerrainMaterial surface = surfaceMaterial(sample, slopePermille);
		if (blockY > sample.groundY()) {
			if (sample.hasWater() && blockY <= sample.waterSurfaceY()) {
				if (blockY == sample.waterSurfaceY() && sample.temperatureMilliDegreesCelsius() <= 0) {
					return TerrainMaterial.ICE;
				}

				return TerrainMaterial.WATER;
			}

			return TerrainMaterial.AIR;
		}

		if (blockY <= TerrainField.MIN_Y + BEDROCK_LAYERS - 1) {
			return TerrainMaterial.BEDROCK;
		}

		if (blockY == sample.groundY()) {
			return surface;
		}

		if (blockY >= sample.groundY() - SOIL_DEPTH + 1) {
			return subsoilMaterial(surface);
		}

		return blockY < 0 ? TerrainMaterial.DEEPSLATE : TerrainMaterial.STONE;
	}

	private static TerrainMaterial surfaceMaterial(TerrainSample sample, int slopePermille) {
		return switch (sample.kind()) {
			case OCEAN -> sample.groundY() >= 50 ? TerrainMaterial.SAND : TerrainMaterial.GRAVEL;
			case RIVER -> sample.temperatureMilliDegreesCelsius() <= 0
					? TerrainMaterial.GRAVEL
					: TerrainMaterial.SAND;
			case BEACH -> TerrainMaterial.SAND;
			case DRY_PLATEAU -> TerrainMaterial.RED_SAND;
			case SNOW_PEAK -> slopePermille >= 1_500
					? TerrainMaterial.STONE
					: TerrainMaterial.SNOW_BLOCK;
			case MOUNTAIN -> {
				if (slopePermille >= 1_150) {
					yield TerrainMaterial.STONE;
				}
				if (sample.groundY() <= sample.snowLineY() - 38 && slopePermille <= 750) {
					yield TerrainMaterial.GRASS_BLOCK;
				}
				yield sample.groundY() >= sample.snowLineY() - 18
						? TerrainMaterial.GRAVEL
						: TerrainMaterial.STONE;
			}
			case LOWLAND, VALLEY, HIGHLAND -> {
				if (slopePermille >= 1_350) {
					yield TerrainMaterial.STONE;
				}
				if (slopePermille >= 950) {
					yield TerrainMaterial.GRAVEL;
				}
				yield TerrainMaterial.GRASS_BLOCK;
			}
		};
	}

	private static TerrainMaterial subsoilMaterial(TerrainMaterial surface) {
		return switch (surface) {
			case GRASS_BLOCK -> TerrainMaterial.DIRT;
			case SAND -> TerrainMaterial.SAND;
			case RED_SAND -> TerrainMaterial.STONE;
			default -> TerrainMaterial.STONE;
		};
	}
}
