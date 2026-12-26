package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.EnumMap;
import java.util.Map;

import org.junit.jupiter.api.Test;

class TerrainFieldTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void canonicalTerrainColumnsRemainStable() {
		TerrainField field = new TerrainField(SEED);

		assertEquals(
				new TerrainSample(
						36,
						63,
						197,
						15_397,
						841_742,
						0,
						TerrainKind.OCEAN),
				field.sample(-900, 0));
		assertEquals(
				new TerrainSample(
						117,
						TerrainSample.NO_WATER,
						194,
						11_699,
						970_383,
						0,
						TerrainKind.MOUNTAIN),
				field.sample(-608, -1_024));
	}

	@Test
	void sameSeedAndCoordinatesProduceTheSameColumn() {
		TerrainField first = new TerrainField(SEED);
		TerrainField second = new TerrainField(SEED);

		for (int[] coordinate : new int[][] {
				{-1_024, -1_024},
				{-420, 137},
				{0, 0},
				{311, -782},
				{1_023, 1_023}
		}) {
			assertEquals(
					first.sample(coordinate[0], coordinate[1]),
					second.sample(coordinate[0], coordinate[1]));
		}
	}

	@Test
	void differentSeedsCreateDifferentLandscapes() {
		TerrainField first = new TerrainField(SEED);
		TerrainField second = new TerrainField(SEED + 1);

		int differences = 0;
		for (int x = -1_000; x <= 1_000; x += 125) {
			for (int z = -1_000; z <= 1_000; z += 125) {
				if (!first.sample(x, z).equals(second.sample(x, z))) {
					differences++;
				}
			}
		}

		assertTrue(differences > 250, "different seeds should reshape the whole region");
	}

	@Test
	void heroRegionContainsACompleteCoastToAlpineJourney() {
		TerrainField field = new TerrainField(SEED);
		Map<TerrainKind, Integer> counts = new EnumMap<>(TerrainKind.class);
		int minimumGround = Integer.MAX_VALUE;
		int maximumGround = Integer.MIN_VALUE;

		for (int x = TerrainField.HERO_REGION_MIN_BLOCK; x <= TerrainField.HERO_REGION_MAX_BLOCK; x += 24) {
			for (int z = TerrainField.HERO_REGION_MIN_BLOCK; z <= TerrainField.HERO_REGION_MAX_BLOCK; z += 24) {
				TerrainSample sample = field.sample(x, z);
				counts.merge(sample.kind(), 1, Integer::sum);
				minimumGround = Math.min(minimumGround, sample.groundY());
				maximumGround = Math.max(maximumGround, sample.groundY());
			}
		}

		for (TerrainKind required : new TerrainKind[] {
				TerrainKind.OCEAN,
				TerrainKind.RIVER,
				TerrainKind.LOWLAND,
				TerrainKind.VALLEY,
				TerrainKind.MOUNTAIN,
				TerrainKind.SNOW_PEAK
		}) {
			assertTrue(
					counts.getOrDefault(required, 0) > 12,
					"hero region lacks enough " + required + ": " + counts
							+ ", relief=" + minimumGround + ".." + maximumGround);
		}

		assertTrue(maximumGround >= 210, "mountain skyline should be monumental, got " + maximumGround);
		assertTrue(maximumGround - minimumGround >= 160, "hero relief should exceed 160 blocks");
		assertNotEquals(0, counts.getOrDefault(TerrainKind.BEACH, 0));
	}

	@Test
	void adjacentColumnsFormContinuousTerrain() {
		TerrainField field = new TerrainField(SEED);
		int largestStep = 0;

		for (int x = -1_000; x < 1_000; x += 16) {
			for (int z = -1_000; z < 1_000; z += 16) {
				int height = field.sample(x, z).groundY();
				largestStep = Math.max(largestStep, Math.abs(height - field.sample(x + 1, z).groundY()));
				largestStep = Math.max(largestStep, Math.abs(height - field.sample(x, z + 1).groundY()));
			}
		}

		assertTrue(largestStep <= 10, "one-block cliff step is too abrupt: " + largestStep);
	}

	@Test
	void westWindKeepsWindwardSideDrierThanTheRainShadow() {
		TerrainField field = new TerrainField(SEED);
		long windwardMoisture = 0;
		long leewardMoisture = 0;
		int samples = 0;

		for (int z = -900; z <= 900; z += 30) {
			windwardMoisture += field.sample(-350, z).moisturePartsPerMillion();
			leewardMoisture += field.sample(950, z).moisturePartsPerMillion();
			samples++;
		}

		assertTrue(windwardMoisture / samples > leewardMoisture / samples + 100_000);
	}

	@Test
	void orographicMoistureRaisesWindwardSnowAndDriesLeewardLand() {
		TerrainField field = new TerrainField(SEED);
		TerrainSample windwardSlope = field.sample(-608, -1_024);
		TerrainSample leewardPlateau = field.sample(900, 300);

		assertTrue(windwardSlope.moisturePartsPerMillion()
				> leewardPlateau.moisturePartsPerMillion() + 250_000);
		assertTrue(windwardSlope.snowLineY() < leewardPlateau.snowLineY() - 15);
		assertTrue(windwardSlope.kind() == TerrainKind.MOUNTAIN);
		assertTrue(leewardPlateau.kind() == TerrainKind.DRY_PLATEAU);
	}

	@Test
	void snowLineIsAConsequenceOfAltitudeAndLocalTemperature() {
		TerrainField field = new TerrainField(SEED);

		for (int x = -1_000; x <= 1_000; x += 40) {
			for (int z = -1_000; z <= 1_000; z += 40) {
				TerrainSample sample = field.sample(x, z);
				assertEquals(sample.groundY() >= sample.snowLineY(), sample.retainsSnow());
				if (sample.retainsSnow() && !sample.hasWater()) {
					assertEquals(TerrainKind.SNOW_PEAK, sample.kind());
				}
			}
		}
	}
}
