package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertTrue;

import java.awt.image.BufferedImage;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

import javax.imageio.ImageIO;

import org.junit.jupiter.api.Test;

class EcologyPreviewTest {
	private static final int IMAGE_SIZE = 560;
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void rendersVegetationDensityAndSpeciesZonesForVisualReview() throws IOException {
		TerrainField terrain = new TerrainField(SEED);
		VegetationPlanner vegetation = new VegetationPlanner(SEED);
		BufferedImage image = new BufferedImage(IMAGE_SIZE, IMAGE_SIZE, BufferedImage.TYPE_INT_RGB);
		double blocksPerPixel = TerrainField.HERO_REGION_SIZE_BLOCKS / (double) IMAGE_SIZE;

		for (int pixelZ = 0; pixelZ < IMAGE_SIZE; pixelZ++) {
			int blockZ = TerrainField.HERO_REGION_MIN_BLOCK
					+ (int) Math.floor((pixelZ + 0.5) * blocksPerPixel);
			for (int pixelX = 0; pixelX < IMAGE_SIZE; pixelX++) {
				int blockX = TerrainField.HERO_REGION_MIN_BLOCK
						+ (int) Math.floor((pixelX + 0.5) * blocksPerPixel);
				TerrainSample sample = terrain.sample(blockX, blockZ);
				int density = vegetation.treeDensityPartsPerMillion(sample, 250, blockX, blockZ);
				image.setRGB(pixelX, pixelZ, colorize(vegetation, sample, density, blockX, blockZ));
			}
		}

		Path output = Path.of("build", "reports", "natureview", "m2-vegetation-zones.png");
		Files.createDirectories(output.getParent());
		ImageIO.write(image, "png", output.toFile());
		assertTrue(Files.size(output) > 15_000);
	}

	private static int colorize(
			VegetationPlanner planner,
			TerrainSample sample,
			int density,
			int blockX,
			int blockZ) {
		if (sample.hasWater()) {
			return sample.waterSurfaceY() > TerrainField.SEA_LEVEL_Y ? rgb(68, 132, 168) : rgb(33, 82, 128);
		}

		if (sample.retainsSnow()) {
			return rgb(229, 237, 242);
		}

		if (sample.kind() == TerrainKind.BEACH) {
			return rgb(202, 183, 128);
		}

		if (sample.kind() == TerrainKind.DRY_PLATEAU) {
			return mixRgb(rgb(143, 76, 58), rgb(209, 133, 83), (blockYBand(blockX, blockZ) % 9) / 8.0);
		}

		if (sample.kind() == TerrainKind.MOUNTAIN) {
			if (density > 0) {
				double strength = Math.min(1.0, density / 260_000.0);
				return mixRgb(rgb(120, 122, 114), rgb(42, 88, 78), strength);
			}
			return rgb(130, 132, 130);
		}

		TreeSpecies species = planner.speciesFor(sample, blockX, blockZ);
		if (species == TreeSpecies.SPRUCE) {
			return mixRgb(rgb(104, 132, 91), rgb(30, 82, 74), density / 600_000.0);
		}

		if (density < 150_000) {
			return mixRgb(rgb(174, 168, 94), rgb(112, 133, 76), density / 150_000.0);
		}

		return mixRgb(rgb(111, 143, 76), rgb(25, 91, 51), density / 740_000.0);
	}

	private static int rgb(int red, int green, int blue) {
		return (red << 16) | (green << 8) | blue;
	}

	private static int blockYBand(int blockX, int blockZ) {
		return Math.floorMod(blockX * 31 + blockZ * 17, 100);
	}

	private static int mixRgb(int from, int to, double amount) {
		double clamped = Math.max(0.0, Math.min(1.0, amount));
		int red = (int) Math.round(((from >> 16) & 0xFF) * (1.0 - clamped) + ((to >> 16) & 0xFF) * clamped);
		int green = (int) Math.round(((from >> 8) & 0xFF) * (1.0 - clamped) + ((to >> 8) & 0xFF) * clamped);
		int blue = (int) Math.round((from & 0xFF) * (1.0 - clamped) + (to & 0xFF) * clamped);
		return rgb(red, green, blue);
	}
}
