package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.HashSet;
import java.util.List;

import org.junit.jupiter.api.Test;

class HeroViewpointsTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void viewpointsStayInsideTheHeroRegionAboveTerrainAndLookAtFiniteAngles() {
		TerrainField field = new TerrainField(SEED);
		List<HeroViewpoints.Viewpoint> viewpoints = HeroViewpoints.forSeed(SEED);

		assertEquals(4, viewpoints.size());
		assertEquals(4, new HashSet<>(viewpoints.stream().map(HeroViewpoints.Viewpoint::id).toList()).size());
		for (HeroViewpoints.Viewpoint viewpoint : viewpoints) {
			assertTrue(viewpoint.x() >= TerrainField.HERO_REGION_MIN_BLOCK);
			assertTrue(viewpoint.x() <= TerrainField.HERO_REGION_MAX_BLOCK);
			assertTrue(viewpoint.z() >= TerrainField.HERO_REGION_MIN_BLOCK);
			assertTrue(viewpoint.z() <= TerrainField.HERO_REGION_MAX_BLOCK);
			assertTrue(viewpoint.y() > field.sample(viewpoint.x(), viewpoint.z()).groundY());
			assertTrue(Float.isFinite(viewpoint.yaw()));
			assertTrue(Float.isFinite(viewpoint.pitch()));
			assertTrue(viewpoint.pitch() >= -90.0f && viewpoint.pitch() <= 90.0f);
		}
	}
}
