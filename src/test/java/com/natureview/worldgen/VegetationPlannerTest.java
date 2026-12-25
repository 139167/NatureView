package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

class VegetationPlannerTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void sameSeedAndChunkProduceTheSameOrderedPlan() {
		VegetationPlan first = new VegetationPlanner(SEED).planChunk(-7, 12);
		VegetationPlan second = new VegetationPlanner(SEED).planChunk(-7, 12);

		assertFalse(first.isEmpty());
		assertEquals(first, second);
	}

	@Test
	void oceanChunkRemainsFreeOfLandVegetation() {
		VegetationPlan ocean = new VegetationPlanner(SEED).planChunk(-57, 0);

		assertTrue(ocean.isEmpty());
	}

	@Test
	void moistForestCarriesMoreTreesThanDryRainShadowPlains() {
		VegetationPlanner planner = new VegetationPlanner(SEED);
		VegetationPlan forest = planner.planChunk(-7, 12);
		VegetationPlan plains = planner.planChunk(56, 18);

		assertTrue(forest.countLogs() >= 8, "forest should contain a real stand of trees");
		assertTrue(forest.countLeaves() >= forest.countLogs() * 6 && forest.countLeaves() > 64);
		assertTrue(forest.countGroundCover() >= 8);
		assertTrue(plains.countLogs() < forest.countLogs());
	}

	@Test
	void coldLowlandSelectsSpruceAndSnowPeakRejectsTrees() {
		TerrainField terrain = new TerrainField(SEED);
		VegetationPlanner planner = new VegetationPlanner(SEED);
		TerrainSample warmLowland = terrain.sample(-100, 200);
		assertTrue(planner.treeDensityPartsPerMillion(warmLowland, 200, -100, 200) > 150_000);

		TerrainSample coldLowland = new TerrainSample(
				82,
				TerrainSample.NO_WATER,
				145,
				1_000,
				760_000,
				200_000,
				TerrainKind.LOWLAND);
		assertTrue(planner.treeDensityPartsPerMillion(coldLowland, 200, 0, 0) > 50_000);
		assertEquals(TreeSpecies.SPRUCE, planner.speciesFor(coldLowland, 0, 0));

		TerrainSample snowPeak = new TerrainSample(
				230,
				TerrainSample.NO_WATER,
				205,
				-4_000,
				700_000,
				100_000,
				TerrainKind.SNOW_PEAK);
		assertEquals(0, planner.treeDensityPartsPerMillion(snowPeak, 100, 0, 0));
	}

	@Test
	void everyPlacementBelongsToTheRequestedChunkAndWorldHeight() {
		VegetationPlanner planner = new VegetationPlanner(SEED);

		for (int chunkX = -20; chunkX <= 20; chunkX += 8) {
			for (int chunkZ = -20; chunkZ <= 20; chunkZ += 8) {
				VegetationPlan plan = planner.planChunk(chunkX, chunkZ);
				int minimumX = chunkX * 16;
				int minimumZ = chunkZ * 16;
				for (FloraPlacement placement : plan.placements()) {
					assertTrue(placement.x() >= minimumX && placement.x() < minimumX + 16);
					assertTrue(placement.z() >= minimumZ && placement.z() < minimumZ + 16);
					assertTrue(placement.y() >= TerrainField.MIN_Y && placement.y() <= TerrainField.MAX_Y);
				}
			}
		}
	}

	@Test
	void adjacentChunksReceiveCanopiesFromTheSameBorderTrees() {
		VegetationPlanner planner = new VegetationPlanner(SEED);
		boolean foundCrossBorderCanopy = false;

		for (int chunkX = -12; chunkX <= 0 && !foundCrossBorderCanopy; chunkX++) {
			for (int chunkZ = 8; chunkZ <= 18 && !foundCrossBorderCanopy; chunkZ++) {
				VegetationPlan west = planner.planChunk(chunkX, chunkZ);
				for (FloraPlacement placement : west.placements()) {
					if (placement.material().isLog() && placement.x() >= chunkX * 16 + 13) {
						VegetationPlan east = planner.planChunk(chunkX + 1, chunkZ);
						foundCrossBorderCanopy = east.placements().stream().anyMatch(candidate ->
								candidate.material().isLeaves()
										&& candidate.y() >= placement.y()
										&& candidate.y() <= placement.y() + 12);
						if (foundCrossBorderCanopy) {
							break;
						}
					}
				}
			}
		}

		assertTrue(foundCrossBorderCanopy, "border tree canopy should be continued in the adjacent chunk");
	}
}
