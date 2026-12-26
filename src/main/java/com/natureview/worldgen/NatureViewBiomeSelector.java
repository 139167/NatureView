package com.natureview.worldgen;

/**
 * Chooses a biome role from the same sampled state that shapes the terrain.
 */
public final class NatureViewBiomeSelector {
	private static final int FOREST_MOISTURE = 700_000;
	private static final int PLAINS_MOISTURE = 380_000;
	private static final int VALLEY_FOREST_MOISTURE = 650_000;
	private static final int HIGHLAND_TAIGA_MOISTURE = 620_000;

	private NatureViewBiomeSelector() {
	}

	public static NatureViewBiomeRole roleFor(TerrainSample sample) {
		if (sample.hasWater()) {
			if (sample.kind() == TerrainKind.RIVER) {
				return sample.temperatureMilliDegreesCelsius() <= 0
						? NatureViewBiomeRole.FROZEN_RIVER
						: NatureViewBiomeRole.RIVER;
			}

			return sample.temperatureMilliDegreesCelsius() <= 0
					? NatureViewBiomeRole.FROZEN_OCEAN
					: NatureViewBiomeRole.OCEAN;
		}

		return switch (sample.kind()) {
			case OCEAN, RIVER -> throw new IllegalStateException("water kind without water");
			case BEACH -> sample.temperatureMilliDegreesCelsius() <= 0
					? NatureViewBiomeRole.SNOWY_BEACH
					: NatureViewBiomeRole.BEACH;
			case SNOW_PEAK -> sample.temperatureMilliDegreesCelsius() <= -5_000
					? NatureViewBiomeRole.FROZEN_PEAKS
					: NatureViewBiomeRole.SNOWY_SLOPES;
			case MOUNTAIN -> sample.groundY() >= sample.snowLineY() - 18
					? NatureViewBiomeRole.SNOWY_SLOPES
					: NatureViewBiomeRole.STONY_PEAKS;
			case VALLEY -> sample.moisturePartsPerMillion() >= VALLEY_FOREST_MOISTURE
					? NatureViewBiomeRole.FOREST
					: NatureViewBiomeRole.MEADOW;
			case HIGHLAND -> sample.moisturePartsPerMillion() >= HIGHLAND_TAIGA_MOISTURE
					? NatureViewBiomeRole.TAIGA
					: NatureViewBiomeRole.MEADOW;
			case DRY_PLATEAU -> NatureViewBiomeRole.BADLANDS;
			case LOWLAND -> selectLowland(sample);
		};
	}

	private static NatureViewBiomeRole selectLowland(TerrainSample sample) {
		if (sample.temperatureMilliDegreesCelsius() < 5_000) {
			return NatureViewBiomeRole.TAIGA;
		}

		if (sample.moisturePartsPerMillion() >= FOREST_MOISTURE) {
			return NatureViewBiomeRole.FOREST;
		}

		if (sample.moisturePartsPerMillion() >= PLAINS_MOISTURE) {
			return NatureViewBiomeRole.PLAINS;
		}

		return NatureViewBiomeRole.PLAINS;
	}
}
