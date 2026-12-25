package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;

import org.junit.jupiter.api.Test;

class TerrainColumnMapperTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void oceanColumnHasBedrockStoneDeepslateSandAndWater() {
		TerrainSample ocean = new TerrainField(SEED).sample(-900, 0);

		assertEquals(TerrainMaterial.BEDROCK, TerrainColumnMapper.materialAt(ocean, TerrainField.MIN_Y));
		assertEquals(TerrainMaterial.BEDROCK, TerrainColumnMapper.materialAt(ocean, TerrainField.MIN_Y + 4));
		assertEquals(TerrainMaterial.DEEPSLATE, TerrainColumnMapper.materialAt(ocean, -1));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(ocean, 0));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(ocean, ocean.groundY() - 3));
		assertEquals(TerrainMaterial.GRAVEL, TerrainColumnMapper.materialAt(ocean, ocean.groundY()));
		assertEquals(TerrainMaterial.WATER, TerrainColumnMapper.materialAt(ocean, ocean.groundY() + 1));
		assertEquals(TerrainMaterial.WATER, TerrainColumnMapper.materialAt(ocean, ocean.waterSurfaceY()));
		assertEquals(TerrainMaterial.AIR, TerrainColumnMapper.materialAt(ocean, ocean.waterSurfaceY() + 1));
	}

	@Test
	void leafyLandColumnHasGrassOverDirtOverStone() {
		TerrainSample lowland = new TerrainField(SEED).sample(-768, -992);

		assertEquals(TerrainKind.LOWLAND, lowland.kind());
		assertEquals(TerrainMaterial.GRASS_BLOCK, TerrainColumnMapper.materialAt(lowland, lowland.groundY()));
		assertEquals(TerrainMaterial.DIRT, TerrainColumnMapper.materialAt(lowland, lowland.groundY() - 1));
		assertEquals(TerrainMaterial.DIRT, TerrainColumnMapper.materialAt(lowland, lowland.groundY() - 2));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(lowland, lowland.groundY() - 3));
		assertEquals(TerrainMaterial.AIR, TerrainColumnMapper.materialAt(lowland, lowland.groundY() + 1));
	}

	@Test
	void mountainSlopeExposesRockWhileGentleSnowPeakKeepsItsCap() {
		TerrainField field = new TerrainField(SEED);
		TerrainSample mountain = field.sample(-608, -1_024);
		assertEquals(TerrainKind.MOUNTAIN, mountain.kind());
		assertEquals(TerrainMaterial.GRASS_BLOCK, TerrainColumnMapper.materialAt(mountain, mountain.groundY(), 0));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(mountain, mountain.groundY(), 1_500));

		TerrainSample snowPeak = findKind(field, TerrainKind.SNOW_PEAK);
		assertEquals(TerrainMaterial.SNOW_BLOCK, TerrainColumnMapper.materialAt(snowPeak, snowPeak.groundY()));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(snowPeak, snowPeak.groundY(), 2_000));
		assertEquals(TerrainMaterial.STONE, TerrainColumnMapper.materialAt(snowPeak, snowPeak.groundY() - 1));
	}

	@Test
	void coldRiverGetsIceOnlyOnItsSurface() {
		TerrainSample frozenRiver = new TerrainSample(
				60,
				64,
				170,
				-1_000,
				800_000,
				900_000,
				TerrainKind.RIVER);

		assertEquals(TerrainMaterial.GRAVEL, TerrainColumnMapper.materialAt(frozenRiver, 60));
		assertEquals(TerrainMaterial.WATER, TerrainColumnMapper.materialAt(frozenRiver, 61));
		assertEquals(TerrainMaterial.WATER, TerrainColumnMapper.materialAt(frozenRiver, 63));
		assertEquals(TerrainMaterial.ICE, TerrainColumnMapper.materialAt(frozenRiver, 64));
		assertEquals(TerrainMaterial.AIR, TerrainColumnMapper.materialAt(frozenRiver, 65));
	}

	@Test
	void mapperRejectsColumnsOutsideTheWorldEnvelope() {
		TerrainSample sample = new TerrainField(SEED).sample(0, 0);

		assertThrows(
				IllegalArgumentException.class,
				() -> TerrainColumnMapper.materialAt(sample, TerrainField.MIN_Y - 1));
		assertThrows(
				IllegalArgumentException.class,
				() -> TerrainColumnMapper.materialAt(sample, TerrainField.MAX_Y + 1));
	}

	private static TerrainSample findKind(TerrainField field, TerrainKind wanted) {
		for (int x = TerrainField.HERO_REGION_MIN_BLOCK; x <= TerrainField.HERO_REGION_MAX_BLOCK; x += 16) {
			for (int z = TerrainField.HERO_REGION_MIN_BLOCK; z <= TerrainField.HERO_REGION_MAX_BLOCK; z += 16) {
				TerrainSample sample = field.sample(x, z);
				if (sample.kind() == wanted) {
					return sample;
				}
			}
		}

		throw new AssertionError("No " + wanted + " found in hero region");
	}
}
