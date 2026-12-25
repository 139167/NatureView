package com.natureview.worldgen;

import java.util.List;
import java.util.Objects;

/**
 * Ordered flora placements for one chunk section of world coordinates.
 */
public record VegetationPlan(List<FloraPlacement> placements) {
	public VegetationPlan {
		Objects.requireNonNull(placements, "placements");
		placements = List.copyOf(placements);
	}

	public boolean isEmpty() {
		return placements.isEmpty();
	}

	public long countLogs() {
		return placements.stream().filter(placement -> placement.material().isLog()).count();
	}

	public long countLeaves() {
		return placements.stream().filter(placement -> placement.material().isLeaves()).count();
	}

	public long countGroundCover() {
		return placements.stream().filter(placement -> placement.material().isGroundCover()).count();
	}
}
