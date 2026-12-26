package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;

import org.junit.jupiter.api.Test;

class NatureViewBiomeSelectorTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void warmOceanAndColdRiverChooseClimateAppropriateWaterBiomes() {
		TerrainField field = new TerrainField(SEED);
		assertEquals(
				NatureViewBiomeRole.OCEAN,
				NatureViewBiomeSelector.roleFor(field.sample(-900, 0)));

		TerrainSample frozenRiver = new TerrainSample(
				60,
				64,
				180,
				-1_000,
				800_000,
				900_000,
				TerrainKind.RIVER);
		assertEquals(NatureViewBiomeRole.FROZEN_RIVER, NatureViewBiomeSelector.roleFor(frozenRiver));
	}

	@Test
	void windwardLowlandBecomesForestWhileLeewardLandBecomesBadlands() {
		TerrainField field = new TerrainField(SEED);

		assertEquals(
				NatureViewBiomeRole.FOREST,
				NatureViewBiomeSelector.roleFor(field.sample(-768, -992)));
		assertEquals(
				NatureViewBiomeRole.BADLANDS,
				NatureViewBiomeSelector.roleFor(field.sample(900, 300)));
	}

	@Test
	void mountainSnowLineChoosesRockyOrSnowySlopeRole() {
		TerrainField field = new TerrainField(SEED);
		TerrainSample rockyMountain = field.sample(-608, -1_024);

		assertEquals(
				NatureViewBiomeRole.STONY_PEAKS,
				NatureViewBiomeSelector.roleFor(rockyMountain));

		TerrainSample snowyMountain = new TerrainSample(
				150,
				TerrainSample.NO_WATER,
				165,
				2_000,
				700_000,
				100_000,
				TerrainKind.MOUNTAIN);
		assertEquals(
				NatureViewBiomeRole.SNOWY_SLOPES,
				NatureViewBiomeSelector.roleFor(snowyMountain));
	}
}
