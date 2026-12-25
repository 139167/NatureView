package com.natureview.worldgen.minecraft;

import com.natureview.worldgen.FloraMaterial;
import com.natureview.worldgen.FloraPlacement;
import com.natureview.worldgen.VegetationPlan;
import com.natureview.worldgen.VegetationPlanner;

import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.LeavesBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.chunk.ChunkAccess;

/**
 * Applies NatureView's deterministic trees, ground cover and flowers to chunks.
 */
final class NatureViewDecorator {
	private NatureViewDecorator() {
	}

	static void decorate(ChunkAccess chunk, long seed) {
		VegetationPlan plan = new VegetationPlanner(seed).planChunk(chunk.getPos().x(), chunk.getPos().z());
		BlockPos.MutableBlockPos cursor = new BlockPos.MutableBlockPos();
		BlockPos.MutableBlockPos below = new BlockPos.MutableBlockPos();

		for (FloraPlacement placement : plan.placements()) {
			cursor.set(placement.x(), placement.y(), placement.z());
			BlockState current = chunk.getBlockState(cursor);
			BlockState target = blockState(placement.material());

			if (placement.material().isLog()) {
				if (current.isAir() || current.getBlock() instanceof LeavesBlock) {
					chunk.setBlockState(cursor, target, 0);
				}
			} else if (placement.material().isLeaves()) {
				if (current.isAir()) {
					chunk.setBlockState(cursor, target, 0);
				}
			} else if (current.isAir()) {
				below.set(placement.x(), placement.y() - 1, placement.z());
				Block soil = chunk.getBlockState(below).getBlock();
				if (soil == Blocks.GRASS_BLOCK || soil == Blocks.DIRT) {
					chunk.setBlockState(cursor, target, 0);
				}
			}
		}
	}

	private static BlockState blockState(FloraMaterial material) {
		return switch (material) {
			case OAK_LOG -> Blocks.OAK_LOG.defaultBlockState();
			case OAK_LEAVES -> persistentLeaves(Blocks.OAK_LEAVES);
			case BIRCH_LOG -> Blocks.BIRCH_LOG.defaultBlockState();
			case BIRCH_LEAVES -> persistentLeaves(Blocks.BIRCH_LEAVES);
			case SPRUCE_LOG -> Blocks.SPRUCE_LOG.defaultBlockState();
			case SPRUCE_LEAVES -> persistentLeaves(Blocks.SPRUCE_LEAVES);
			case SHORT_GRASS -> Blocks.SHORT_GRASS.defaultBlockState();
			case FERN -> Blocks.FERN.defaultBlockState();
			case DANDELION -> Blocks.DANDELION.defaultBlockState();
			case POPPY -> Blocks.POPPY.defaultBlockState();
		};
	}

	private static BlockState persistentLeaves(Block leaves) {
		return leaves.defaultBlockState().setValue(LeavesBlock.PERSISTENT, true);
	}
}
