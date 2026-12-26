package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertTrue;

import java.awt.image.BufferedImage;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

import javax.imageio.ImageIO;

import org.junit.jupiter.api.Test;

class TerrainPreviewTest {
	private static final int IMAGE_SIZE = 640;
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void rendersDeterministicOfflineMapForVisualReview() throws IOException {
		TerrainField field = new TerrainField(SEED);
		BufferedImage image = new BufferedImage(IMAGE_SIZE, IMAGE_SIZE, BufferedImage.TYPE_INT_RGB);
		double blocksPerPixel = TerrainField.HERO_REGION_SIZE_BLOCKS / (double) IMAGE_SIZE;

		for (int pixelZ = 0; pixelZ < IMAGE_SIZE; pixelZ++) {
			int blockZ = TerrainField.HERO_REGION_MIN_BLOCK
					+ (int) Math.floor((pixelZ + 0.5) * blocksPerPixel);
			for (int pixelX = 0; pixelX < IMAGE_SIZE; pixelX++) {
				int blockX = TerrainField.HERO_REGION_MIN_BLOCK
						+ (int) Math.floor((pixelX + 0.5) * blocksPerPixel);
				TerrainSample sample = field.sample(blockX, blockZ);
				int color = colorize(field, sample, blockX, blockZ);
				image.setRGB(pixelX, pixelZ, color);
			}
		}

		Path output = Path.of("build", "reports", "natureview", "m2-hero-terrain.png");
		Files.createDirectories(output.getParent());
		ImageIO.write(image, "png", output.toFile());
		assertTrue(Files.size(output) > 20_000, "preview should contain real terrain detail");
	}

	private static int colorize(TerrainField field, TerrainSample sample, int blockX, int blockZ) {
		if (sample.hasWater()) {
			if (sample.waterSurfaceY() > TerrainField.SEA_LEVEL_Y) {
				return rgb(47, 112, 147);
			}

			double depth = Math.min(1.0, (TerrainField.SEA_LEVEL_Y - sample.groundY()) / 42.0);
			return mixRgb(rgb(62, 126, 157), rgb(11, 37, 78), depth);
		}

		int slopePermille = slopePermille(field, blockX, blockZ, sample.groundY());
		TerrainMaterial surface = TerrainColumnMapper.materialAt(
				sample,
				sample.groundY(),
				slopePermille);
		int base;
		if (surface == TerrainMaterial.SNOW_BLOCK) {
			double cold = Math.min(1.0, (sample.snowLineY() - sample.groundY() + 35) / 70.0);
			base = mixRgb(rgb(238, 244, 247), rgb(183, 202, 220), cold);
		} else if (surface == TerrainMaterial.SAND) {
			base = rgb(206, 188, 136);
		} else if (surface == TerrainMaterial.RED_SAND) {
			base = mixRgb(rgb(186, 92, 62), rgb(215, 139, 86), sample.groundY() % 27 / 27.0);
		} else if (surface == TerrainMaterial.STONE) {
			double altitude = Math.min(1.0, (sample.groundY() - 100) / 170.0);
			base = mixRgb(rgb(92, 98, 90), rgb(140, 142, 142), altitude);
		} else if (surface == TerrainMaterial.GRAVEL) {
			base = rgb(123, 124, 113);
		} else if (sample.kind() == TerrainKind.MOUNTAIN) {
			base = rgb(102, 126, 82);
		} else if (sample.kind() == TerrainKind.HIGHLAND) {
			base = mixRgb(rgb(115, 132, 79), rgb(111, 116, 96), sample.moisture() * 0.5);
		} else if (sample.kind() == TerrainKind.VALLEY) {
			base = mixRgb(rgb(120, 143, 76), rgb(48, 105, 66), sample.moisture());
		} else {
			base = mixRgb(rgb(148, 151, 82), rgb(47, 112, 64), sample.moisture());
		}

		int west = field.sample(blockX - 3, blockZ).groundY();
		int north = field.sample(blockX, blockZ - 3).groundY();
		double hillshade = 0.92
				+ (sample.groundY() - west) * 0.055
				+ (sample.groundY() - north) * 0.040;
		hillshade = Math.max(0.52, Math.min(1.34, hillshade));
		int shaded = scale(base, hillshade);

		if (sample.groundY() % 25 == 0) {
			shaded = scale(shaded, 0.86);
		}

		return shaded;
	}

	private static int slopePermille(TerrainField field, int blockX, int blockZ, int groundY) {
		int west = Math.abs(field.sample(blockX - 2, blockZ).groundY() - groundY);
		int east = Math.abs(field.sample(blockX + 2, blockZ).groundY() - groundY);
		int north = Math.abs(field.sample(blockX, blockZ - 2).groundY() - groundY);
		int south = Math.abs(field.sample(blockX, blockZ + 2).groundY() - groundY);
		return Math.max(Math.max(west, east), Math.max(north, south)) * 1_000 / 2;
	}

	private static int rgb(int red, int green, int blue) {
		return (red << 16) | (green << 8) | blue;
	}

	private static int mixRgb(int from, int to, double amount) {
		double clamped = Math.max(0.0, Math.min(1.0, amount));
		int red = (int) Math.round(((from >> 16) & 0xFF) * (1.0 - clamped) + ((to >> 16) & 0xFF) * clamped);
		int green = (int) Math.round(((from >> 8) & 0xFF) * (1.0 - clamped) + ((to >> 8) & 0xFF) * clamped);
		int blue = (int) Math.round((from & 0xFF) * (1.0 - clamped) + (to & 0xFF) * clamped);
		return rgb(red, green, blue);
	}

	private static int scale(int color, double factor) {
		int red = Math.min(255, (int) Math.round(((color >> 16) & 0xFF) * factor));
		int green = Math.min(255, (int) Math.round(((color >> 8) & 0xFF) * factor));
		int blue = Math.min(255, (int) Math.round((color & 0xFF) * factor));
		return rgb(red, green, blue);
	}
}
