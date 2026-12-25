package com.natureview.worldgen;

/**
 * One deterministic vegetation block in world coordinates.
 */
public record FloraPlacement(int x, int y, int z, FloraMaterial material) {
	public FloraPlacement {
		if (y < TerrainField.MIN_Y || y > TerrainField.MAX_Y) {
			throw new IllegalArgumentException("flora y outside world bounds: " + y);
		}

		if (material == null) {
			throw new NullPointerException("material");
		}
	}
}
