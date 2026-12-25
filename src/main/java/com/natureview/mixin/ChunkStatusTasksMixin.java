package com.natureview.mixin;

import java.util.concurrent.CompletableFuture;

import com.natureview.worldgen.minecraft.NatureViewWorldgen;

import net.minecraft.server.level.ServerLevel;
import net.minecraft.util.StaticCache2D;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ChunkGenerator;
import net.minecraft.world.level.chunk.status.ChunkStatusTasks;
import net.minecraft.world.level.chunk.status.ChunkStep;
import net.minecraft.world.level.chunk.status.WorldGenContext;
import net.minecraft.world.level.levelgen.NoiseBasedChunkGenerator;
import net.minecraft.world.level.levelgen.NoiseGeneratorSettings;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * Reinforces NatureView after vanilla decorations and aligns biome roles.
 */
@Mixin(ChunkStatusTasks.class)
abstract class ChunkStatusTasksMixin {
	@Inject(
			method = "generateFeatures(Lnet/minecraft/world/level/chunk/status/WorldGenContext;Lnet/minecraft/world/level/chunk/status/ChunkStep;Lnet/minecraft/util/StaticCache2D;Lnet/minecraft/world/level/chunk/ChunkAccess;)Ljava/util/concurrent/CompletableFuture;",
			at = @At("RETURN"))
	private static void natureview$finalizeOverworldChunk(
			WorldGenContext context,
			ChunkStep step,
			StaticCache2D<?> cache,
			ChunkAccess chunk,
			CallbackInfoReturnable<CompletableFuture<ChunkAccess>> callbackInfo) {
		ChunkGenerator generator = context.generator();
		ServerLevel level = context.level();
		if (generator instanceof NoiseBasedChunkGenerator noiseGenerator
				&& noiseGenerator.generatorSettings().is(NoiseGeneratorSettings.OVERWORLD)) {
			NatureViewWorldgen.finalizeChunk(chunk, level.getSeed(), level.registryAccess());
		}
	}
}
