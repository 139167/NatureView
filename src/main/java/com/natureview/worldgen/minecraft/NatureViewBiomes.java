package com.natureview.worldgen.minecraft;

import com.natureview.worldgen.NatureViewBiomeRole;
import com.natureview.worldgen.NatureViewBiomeSelector;
import com.natureview.worldgen.TerrainField;
import com.natureview.worldgen.TerrainSample;

import net.minecraft.core.Holder;
import net.minecraft.core.QuartPos;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.Registries;
import net.minecraft.resources.ResourceKey;
import net.minecraft.world.level.biome.Biome;
import net.minecraft.world.level.biome.Biomes;
import net.minecraft.world.level.chunk.ChunkAccess;

/**
 * Replaces vanilla climate biomes with NatureView-compatible vanilla biomes.
 *
 * <p>The mapping is provisional but causally driven: frozen roles only appear
 * where NatureView temperature is cold enough, while lowland forests and plains
 * follow the sampled moisture and rain shadow.</p>
 */
final class NatureViewBiomes {
	private NatureViewBiomes() {
	}

	static void fill(ChunkAccess chunk, TerrainField field, RegistryAccess registryAccess) {
		Registry<Biome> biomes = registryAccess.lookupOrThrow(Registries.BIOME);
		int quartMinX = QuartPos.fromBlock(chunk.getPos().getMinBlockX());
		int quartMinZ = QuartPos.fromBlock(chunk.getPos().getMinBlockZ());
		@SuppressWarnings("unchecked")
		Holder<Biome>[] columns = new Holder[16];

		for (int localQuartX = 0; localQuartX < 4; localQuartX++) {
			for (int localQuartZ = 0; localQuartZ < 4; localQuartZ++) {
				int blockX = QuartPos.toBlock(quartMinX + localQuartX);
				int blockZ = QuartPos.toBlock(quartMinZ + localQuartZ);
				TerrainSample sample = field.sample(blockX, blockZ);
				NatureViewBiomeRole role = NatureViewBiomeSelector.roleFor(sample);
				columns[localQuartX * 4 + localQuartZ] = biomes
						.get(keyFor(role))
						.orElseThrow(() -> new IllegalStateException("Missing vanilla biome for " + role));
			}
		}

		chunk.fillBiomes((quartX, quartY, quartZ) -> {
			int localQuartX = Math.floorMod(quartX - quartMinX, 4);
			int localQuartZ = Math.floorMod(quartZ - quartMinZ, 4);
			return columns[localQuartX * 4 + localQuartZ];
		});
	}

	private static ResourceKey<Biome> keyFor(NatureViewBiomeRole role) {
		return switch (role) {
			case OCEAN -> Biomes.OCEAN;
			case FROZEN_OCEAN -> Biomes.FROZEN_OCEAN;
			case RIVER -> Biomes.RIVER;
			case FROZEN_RIVER -> Biomes.FROZEN_RIVER;
			case BEACH -> Biomes.BEACH;
			case SNOWY_BEACH -> Biomes.SNOWY_BEACH;
			case FOREST -> Biomes.FOREST;
			case PLAINS -> Biomes.PLAINS;
			case MEADOW -> Biomes.MEADOW;
			case TAIGA -> Biomes.TAIGA;
			case BADLANDS -> Biomes.BADLANDS;
			case STONY_PEAKS -> Biomes.STONY_PEAKS;
			case SNOWY_SLOPES -> Biomes.SNOWY_SLOPES;
			case FROZEN_PEAKS -> Biomes.FROZEN_PEAKS;
		};
	}
}
