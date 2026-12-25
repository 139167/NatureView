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
		if (blockY < TerrainField.MIN_Y || blockY > TerrainField.MAX_Y) {
			throw new IllegalArgumentException("blockY outside world bounds: " + blockY);
		}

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
			return surfaceMaterial(sample);
		}

		if (blockY >= sample.groundY() - SOIL_DEPTH + 1) {
			return subsoilMaterial(sample);
		}

		return blockY < 0 ? TerrainMaterial.DEEPSLATE : TerrainMaterial.STONE;
	}

	private static TerrainMaterial surfaceMaterial(TerrainSample sample) {
		return switch (sample.kind()) {
			case OCEAN -> sample.groundY() >= 50 ? TerrainMaterial.SAND : TerrainMaterial.GRAVEL;
			case RIVER -> sample.temperatureMilliDegreesCelsius() <= 0
					? TerrainMaterial.GRAVEL
					: TerrainMaterial.SAND;
			case BEACH -> TerrainMaterial.SAND;
			case SNOW_PEAK -> TerrainMaterial.SNOW_BLOCK;
			case MOUNTAIN -> {
				if (sample.groundY() <= sample.snowLineY() - 38) {
					yield TerrainMaterial.GRASS_BLOCK;
				}
				yield sample.groundY() >= sample.snowLineY() - 18
						? TerrainMaterial.GRAVEL
						: TerrainMaterial.STONE;
			}
			case LOWLAND, VALLEY, HIGHLAND -> TerrainMaterial.GRASS_BLOCK;
		};
	}

	private static TerrainMaterial subsoilMaterial(TerrainSample sample) {
		return switch (sample.kind()) {
			case LOWLAND, VALLEY, HIGHLAND -> TerrainMaterial.DIRT;
			case BEACH, RIVER -> TerrainMaterial.SAND;
			case MOUNTAIN -> sample.groundY() <= sample.snowLineY() - 38
					? TerrainMaterial.DIRT
					: TerrainMaterial.STONE;
			case OCEAN, SNOW_PEAK -> TerrainMaterial.STONE;
		};
	}
}
