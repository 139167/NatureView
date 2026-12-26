package com.natureview.worldgen;

import java.util.ArrayList;
import java.util.List;

/**
 * Deterministic ecology and vegetation layout for NatureView terrain.
 *
 * <p>Trees are generated from jittered world-space cells. A chunk asks for
 * every cell whose canopy can intersect it, then clips blocks to that chunk.
 * Adjacent chunks therefore agree on border-crossing canopies without mutable
 * generation order.</p>
 */
public final class VegetationPlanner {
	public static final int TREE_CELL_SIZE = 7;
	private static final int MAX_CANOPY_RADIUS = 3;
	private static final int MAX_TREE_SLOPE_PERMILLE = 2_300;
	private static final int TREE_LINE_MARGIN = 24;

	private final long seed;
	private final TerrainField terrain;

	public VegetationPlanner(long seed) {
		this.seed = seed;
		this.terrain = new TerrainField(seed);
	}

	public VegetationPlan planChunk(int chunkX, int chunkZ) {
		int minimumX = chunkX * 16;
		int minimumZ = chunkZ * 16;
		int maximumX = minimumX + 15;
		int maximumZ = minimumZ + 15;
		List<FloraPlacement> placements = new ArrayList<>();

		int minimumCellX = Math.floorDiv(minimumX - MAX_CANOPY_RADIUS, TREE_CELL_SIZE);
		int maximumCellX = Math.floorDiv(maximumX + MAX_CANOPY_RADIUS, TREE_CELL_SIZE);
		int minimumCellZ = Math.floorDiv(minimumZ - MAX_CANOPY_RADIUS, TREE_CELL_SIZE);
		int maximumCellZ = Math.floorDiv(maximumZ + MAX_CANOPY_RADIUS, TREE_CELL_SIZE);

		for (int cellX = minimumCellX; cellX <= maximumCellX; cellX++) {
			for (int cellZ = minimumCellZ; cellZ <= maximumCellZ; cellZ++) {
				planTreeCandidate(
						cellX,
						cellZ,
						minimumX,
						maximumX,
						minimumZ,
						maximumZ,
						placements);
			}
		}

		for (int blockX = minimumX; blockX <= maximumX; blockX++) {
			for (int blockZ = minimumZ; blockZ <= maximumZ; blockZ++) {
				planGroundCover(blockX, blockZ, placements);
			}
		}

		return new VegetationPlan(placements);
	}

	public int treeDensityPartsPerMillion(
			TerrainSample sample,
			int slopePermille,
			int blockX,
			int blockZ) {
		if (!canHostTree(sample) || slopePermille > MAX_TREE_SLOPE_PERMILLE) {
			return 0;
		}

		int baseDensity = switch (sample.kind()) {
			case OCEAN, RIVER, BEACH, SNOW_PEAK, DRY_PLATEAU -> 0;
			case MOUNTAIN -> sample.groundY() <= sample.snowLineY() - 38
					? 180_000 + (int) ((long) sample.moisturePartsPerMillion() * 80_000 / 1_000_000L)
					: 0;
			case HIGHLAND -> sample.moisturePartsPerMillion() >= 620_000
					? 580_000
					: 260_000;
			case VALLEY -> sample.moisturePartsPerMillion() >= 650_000
					? 720_000
					: sample.moisturePartsPerMillion() >= 500_000
							? 420_000
							: 180_000;
			case LOWLAND -> lowlandDensity(sample);
		};

		int slopeFactor = Math.max(0, 1_000_000 - Math.max(0, slopePermille - 700) * 500_000 / 1_600);
		double broadPatches = CoordinateNoise.sample(blockX / 145.0, blockZ / 145.0, seed, 905);
		double glades = CoordinateNoise.sample(blockX / 43.0, blockZ / 43.0, seed, 906);
		double patchiness = 0.60 * broadPatches + 0.40 * glades;
		int patchFactor = 250_000 + (int) ((patchiness + 1.0) * 375_000.0);
		return (int) ((long) baseDensity * slopeFactor / 1_000_000 * patchFactor / 1_000_000);
	}

	private int lowlandDensity(TerrainSample sample) {
		if (sample.temperatureMilliDegreesCelsius() < 5_000) {
			return sample.moisturePartsPerMillion() >= 480_000 ? 560_000 : 220_000;
		}

		if (sample.moisturePartsPerMillion() >= 700_000) {
			return 740_000;
		}
		if (sample.moisturePartsPerMillion() >= 500_000) {
			return 390_000;
		}
		if (sample.moisturePartsPerMillion() >= 350_000) {
			return 130_000;
		}
		return 35_000;
	}

	private boolean canHostTree(TerrainSample sample) {
		if (sample.hasWater() || sample.retainsSnow()) {
			return false;
		}

		if (sample.kind() == TerrainKind.MOUNTAIN) {
			return sample.groundY() <= sample.snowLineY() - 38;
		}

		return sample.kind() == TerrainKind.LOWLAND
				|| sample.kind() == TerrainKind.VALLEY
				|| sample.kind() == TerrainKind.HIGHLAND;
	}

	private void planTreeCandidate(
			int cellX,
			int cellZ,
			int minimumX,
			int maximumX,
			int minimumZ,
			int maximumZ,
			List<FloraPlacement> placements) {
		long cellOffset = CoordinateNoise.hash(seed, cellX, cellZ, 901);
		int blockX = cellX * TREE_CELL_SIZE + Math.floorMod(cellOffset, TREE_CELL_SIZE);
		int blockZ = cellZ * TREE_CELL_SIZE + Math.floorMod(cellOffset >>> 8, TREE_CELL_SIZE);
		if (blockX + MAX_CANOPY_RADIUS < minimumX
				|| blockX - MAX_CANOPY_RADIUS > maximumX
				|| blockZ + MAX_CANOPY_RADIUS < minimumZ
				|| blockZ - MAX_CANOPY_RADIUS > maximumZ) {
			return;
		}

		TerrainSample sample = terrain.sample(blockX, blockZ);
		int slopePermille = slopePermille(blockX, blockZ, sample.groundY());
		int density = treeDensityPartsPerMillion(sample, slopePermille, blockX, blockZ);
		if (CoordinateNoise.fraction(seed, blockX, blockZ, 902) >= density) {
			return;
		}

		TreeSpecies species = speciesFor(sample, blockX, blockZ);
		int height = treeHeight(species, blockX, blockZ);
		int groundY = sample.groundY();
		int topY = groundY + height;
		int logBottomY = groundY + 1;

		for (int y = logBottomY; y <= topY; y++) {
			addIfInside(placements, blockX, y, blockZ, species.log(), minimumX, maximumX, minimumZ, maximumZ);
		}

		switch (species) {
			case OAK -> planRoundCanopy(
					placements,
					blockX,
					blockZ,
					topY,
					sample,
					species.leaves(),
					2,
					minimumX,
					maximumX,
					minimumZ,
					maximumZ);
			case BIRCH -> planRoundCanopy(
					placements,
					blockX,
					blockZ,
					topY,
					sample,
					species.leaves(),
					2,
					minimumX,
					maximumX,
					minimumZ,
					maximumZ);
			case SPRUCE -> planSpruceCanopy(
					placements,
					blockX,
					blockZ,
					topY,
					height,
					sample,
					species.leaves(),
					minimumX,
					maximumX,
					minimumZ,
					maximumZ);
		}
	}

	private void planRoundCanopy(
			List<FloraPlacement> placements,
			int blockX,
			int blockZ,
			int topY,
			TerrainSample sample,
			FloraMaterial leaves,
			int maximumRadius,
			int minimumX,
			int maximumX,
			int minimumZ,
			int maximumZ) {
		for (int dy = -2; dy <= 1; dy++) {
			int radius = dy <= -1 ? maximumRadius : 1;
			int y = topY + dy;
			if (y >= sample.groundY() + 2) {
				placeLeafDisc(placements, blockX, y, blockZ, radius, topY, leaves,
						minimumX, maximumX, minimumZ, maximumZ);
			}
		}
	}

	private void planSpruceCanopy(
			List<FloraPlacement> placements,
			int blockX,
			int blockZ,
			int topY,
			int height,
			TerrainSample sample,
			FloraMaterial leaves,
			int minimumX,
			int maximumX,
			int minimumZ,
			int maximumZ) {
		int bottomY = Math.max(sample.groundY() + 3, topY - height + 3);
		for (int y = topY + 1; y >= bottomY; y--) {
			int depth = topY + 1 - y;
			int radius = depth == 0 ? 0 : Math.min(3, 1 + depth / 3);
			if (radius == 0) {
				addIfInside(placements, blockX, y, blockZ, leaves,
						minimumX, maximumX, minimumZ, maximumZ);
			} else {
				placeLeafDisc(placements, blockX, y, blockZ, radius, topY, leaves,
						minimumX, maximumX, minimumZ, maximumZ);
			}
		}
	}

	private void placeLeafDisc(
			List<FloraPlacement> placements,
			int centerX,
			int y,
			int centerZ,
			int radius,
			int trunkTopY,
			FloraMaterial leaves,
			int minimumX,
			int maximumX,
			int minimumZ,
			int maximumZ) {
		int radiusSquared = radius * radius + (radius > 1 ? 1 : 0);
		for (int dx = -radius; dx <= radius; dx++) {
			for (int dz = -radius; dz <= radius; dz++) {
				if (dx == 0 && dz == 0 && y <= trunkTopY) {
					continue;
				}
				if (dx * dx + dz * dz <= radiusSquared) {
					addIfInside(
							placements,
							centerX + dx,
							y,
							centerZ + dz,
							leaves,
							minimumX,
							maximumX,
							minimumZ,
							maximumZ);
				}
			}
		}
	}

	private void planGroundCover(int blockX, int blockZ, List<FloraPlacement> placements) {
		TerrainSample sample = terrain.sample(blockX, blockZ);
		if (TerrainColumnMapper.materialAt(sample, sample.groundY()) != TerrainMaterial.GRASS_BLOCK
				|| sample.retainsSnow()) {
			return;
		}

		int density = 70_000 + (int) ((long) sample.moisturePartsPerMillion() * 130_000 / 1_000_000L);
		if (sample.kind() == TerrainKind.HIGHLAND) {
			density = density * 4 / 5;
		}
		if (CoordinateNoise.fraction(seed, blockX, blockZ, 920) >= density) {
			return;
		}

		int selector = CoordinateNoise.fraction(seed, blockX, blockZ, 921);
		FloraMaterial material;
		if (sample.moisturePartsPerMillion() >= 760_000 && selector < 240_000) {
			material = FloraMaterial.FERN;
		} else if (sample.temperatureMilliDegreesCelsius() >= 8_000
				&& sample.moisturePartsPerMillion() >= 430_000
				&& selector < 330_000) {
			material = selector < 300_000 ? FloraMaterial.DANDELION : FloraMaterial.POPPY;
		} else {
			material = FloraMaterial.SHORT_GRASS;
		}

		placements.add(new FloraPlacement(blockX, sample.groundY() + 1, blockZ, material));
	}

	TreeSpecies speciesFor(TerrainSample sample, int blockX, int blockZ) {
		if (sample.temperatureMilliDegreesCelsius() < 5_000
				|| sample.kind() == TerrainKind.MOUNTAIN
				|| sample.groundY() >= sample.snowLineY() - 45) {
			return TreeSpecies.SPRUCE;
		}

		if (sample.moisturePartsPerMillion() >= 760_000
				&& (CoordinateNoise.hash(seed, blockX, blockZ, 903) & 3L) == 0) {
			return TreeSpecies.BIRCH;
		}

		return TreeSpecies.OAK;
	}

	private int treeHeight(TreeSpecies species, int blockX, int blockZ) {
		int variation = Math.floorMod(CoordinateNoise.hash(seed, blockX, blockZ, 904), 3);
		return switch (species) {
			case OAK -> 4 + variation;
			case BIRCH -> 5 + variation;
			case SPRUCE -> 7 + variation * 2;
		};
	}

	private int slopePermille(int blockX, int blockZ, int centerY) {
		int west = Math.abs(terrain.sample(blockX - 2, blockZ).groundY() - centerY);
		int east = Math.abs(terrain.sample(blockX + 2, blockZ).groundY() - centerY);
		int north = Math.abs(terrain.sample(blockX, blockZ - 2).groundY() - centerY);
		int south = Math.abs(terrain.sample(blockX, blockZ + 2).groundY() - centerY);
		return Math.max(Math.max(west, east), Math.max(north, south)) * 1_000 / 2;
	}

	private static void addIfInside(
			List<FloraPlacement> placements,
			int blockX,
			int blockY,
			int blockZ,
			FloraMaterial material,
			int minimumX,
			int maximumX,
			int minimumZ,
			int maximumZ) {
		if (blockX < minimumX || blockX > maximumX || blockZ < minimumZ || blockZ > maximumZ) {
			return;
		}

		if (blockY < TerrainField.MIN_Y || blockY > TerrainField.MAX_Y) {
			return;
		}

		placements.add(new FloraPlacement(blockX, blockY, blockZ, material));
	}
}
