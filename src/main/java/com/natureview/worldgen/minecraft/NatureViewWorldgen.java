package com.natureview.worldgen.minecraft;

import com.natureview.worldgen.TerrainColumnMapper;
import com.natureview.worldgen.TerrainField;
import com.natureview.worldgen.TerrainKind;
import com.natureview.worldgen.TerrainMaterial;
import com.natureview.worldgen.TerrainSample;
import com.natureview.worldgen.RockStrata;
import com.natureview.worldgen.RockType;

import net.minecraft.core.BlockPos;
import net.minecraft.core.RegistryAccess;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ProtoChunk;

/**
 * Minecraft adapter for the pure-Java NatureView terrain field.
 */
public final class NatureViewWorldgen {
	private NatureViewWorldgen() {
	}

	public static void replaceChunk(ChunkAccess chunk, long seed) {
		replaceChunk(chunk, new TerrainField(seed));
	}

	/**
	 * Restores NatureView as the final authority after vanilla decoration and
	 * assigns matching provisional vanilla biome roles for climate behavior.
	 */
	public static void finalizeChunk(ChunkAccess chunk, long seed, RegistryAccess registryAccess) {
		TerrainField field = new TerrainField(seed);
		replaceChunk(chunk, field);
		for (BlockPos blockEntityPos : java.util.Set.copyOf(chunk.getBlockEntitiesPos())) {
			chunk.removeBlockEntity(blockEntityPos);
		}
		if (chunk instanceof ProtoChunk protoChunk) {
			protoChunk.getEntities().clear();
		}
		NatureViewBiomes.fill(chunk, field, registryAccess);
		NatureViewDecorator.decorate(chunk, seed);
	}

	private static void replaceChunk(ChunkAccess chunk, TerrainField field) {
		int minimumY = chunk.getMinY();
		int maximumY = minimumY + chunk.getHeight() - 1;
		int chunkMinX = chunk.getPos().getMinBlockX();
		int chunkMinZ = chunk.getPos().getMinBlockZ();
		BlockPos.MutableBlockPos cursor = new BlockPos.MutableBlockPos();

		for (int localX = 0; localX < 16; localX++) {
			int blockX = chunkMinX + localX;
			for (int localZ = 0; localZ < 16; localZ++) {
				int blockZ = chunkMinZ + localZ;
				TerrainSample sample = field.sample(blockX, blockZ);
				int slopePermille = slopePermille(field, blockX, blockZ, sample.groundY());
				for (int blockY = minimumY; blockY <= maximumY; blockY++) {
					TerrainMaterial material = TerrainColumnMapper.materialAt(sample, blockY, slopePermille);
					BlockState target = blockState(
							material,
							field.seed(),
							blockX,
							blockY,
							blockZ,
							sample.kind());
					cursor.set(blockX, blockY, blockZ);
					if (chunk.getBlockState(cursor) != target) {
						chunk.setBlockState(cursor, target, 0);
					}
				}
			}
		}
	}

	private static int slopePermille(TerrainField field, int blockX, int blockZ, int groundY) {
		int west = Math.abs(field.sample(blockX - 2, blockZ).groundY() - groundY);
		int east = Math.abs(field.sample(blockX + 2, blockZ).groundY() - groundY);
		int north = Math.abs(field.sample(blockX, blockZ - 2).groundY() - groundY);
		int south = Math.abs(field.sample(blockX, blockZ + 2).groundY() - groundY);
		return Math.max(Math.max(west, east), Math.max(north, south)) * 1_000 / 2;
	}

	private static BlockState blockState(
			TerrainMaterial material,
			long seed,
			int blockX,
			int blockY,
			int blockZ,
			TerrainKind kind) {
		if (material == TerrainMaterial.STONE && kind == TerrainKind.DRY_PLATEAU) {
			return dryCanyonStrata(blockY).defaultBlockState();
		}

		Block block = switch (material) {
			case AIR -> Blocks.AIR;
			case WATER -> Blocks.WATER;
			case ICE -> Blocks.ICE;
			case BEDROCK -> Blocks.BEDROCK;
			case DEEPSLATE -> Blocks.DEEPSLATE;
			case STONE -> switch (RockStrata.typeAt(seed, blockX, blockY, blockZ)) {
				case STONE -> Blocks.STONE;
				case ANDESITE -> Blocks.ANDESITE;
				case DIORITE -> Blocks.DIORITE;
				case GRANITE -> Blocks.GRANITE;
				case TUFF -> Blocks.TUFF;
			};
			case DIRT -> Blocks.DIRT;
			case SAND -> Blocks.SAND;
			case RED_SAND -> Blocks.RED_SAND;
			case GRAVEL -> Blocks.GRAVEL;
			case GRASS_BLOCK -> Blocks.GRASS_BLOCK;
			case SNOW_BLOCK -> Blocks.SNOW_BLOCK;
		};
		return block.defaultBlockState();
	}

	private static Block dryCanyonStrata(int blockY) {
		int band = Math.floorMod(blockY, 27);
		if (band <= 1 || (band >= 14 && band <= 15)) {
			return Blocks.DYED_TERRACOTTA.orange();
		}
		if (band == 2 || band == 8 || band == 16) {
			return Blocks.DYED_TERRACOTTA.white();
		}
		if (band == 10) {
			return Blocks.DYED_TERRACOTTA.yellow();
		}
		return Blocks.TERRACOTTA;
	}
}
