package com.natureview.worldgen;

import java.util.List;

/**
 * Stable camera compositions for the first NatureView hero region.
 */
public final class HeroViewpoints {
	private HeroViewpoints() {
	}

	public record Viewpoint(
			String id,
			int x,
			int y,
			int z,
			float yaw,
			float pitch,
			int dayTime) {
	}

	public static List<Viewpoint> forSeed(long seed) {
		TerrainField field = new TerrainField(seed);
		return List.of(
				view(field, "m2-01-snow-massif", -240, 220, 135, -78.0f, 0.0f, 6_000),
				view(field, "m2-02-river-canyon", -500, -220, 37, -88.0f, 5.0f, 6_000),
				view(field, "m2-03-windward-forest", -300, 260, 24, -118.0f, 4.0f, 6_000),
				view(field, "m2-04-alpine-aerial", -250, -400, 112, -108.0f, -8.0f, 5_000),
				view(field, "m2-05-rain-shadow-badlands", 520, 280, 58, -75.0f, 3.0f, 6_000));
	}

	private static Viewpoint view(
			TerrainField field,
			String id,
			int x,
			int z,
			int altitudeAboveGround,
			float yaw,
			float pitch,
			int dayTime) {
		int groundY = field.sample(x, z).groundY();
		int cameraY = groundY + altitudeAboveGround;
		return new Viewpoint(id, x, cameraY, z, yaw, pitch, dayTime);
	}
}
