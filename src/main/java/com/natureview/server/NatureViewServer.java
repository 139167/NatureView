package com.natureview.server;

import java.util.IdentityHashMap;
import java.util.Map;
import java.util.Optional;

import com.natureview.NatureViewMod;
import com.natureview.core.NatureSimulation;
import com.natureview.core.NatureState;
import com.natureview.persistence.NatureViewSavedData;

import net.fabricmc.fabric.api.event.lifecycle.v1.ServerLifecycleEvents;
import net.fabricmc.fabric.api.event.lifecycle.v1.ServerTickEvents;
import net.minecraft.server.MinecraftServer;

/**
 * Owns per-server simulation state and advances it once for every server tick.
 */
public final class NatureViewServer {
	private static final Map<MinecraftServer, Runtime> RUNTIMES = new IdentityHashMap<>();

	private NatureViewServer() {
	}

	public static void registerEvents() {
		ServerLifecycleEvents.SERVER_STARTED.register(NatureViewServer::onServerStarted);
		ServerTickEvents.END_SERVER_TICK.register(NatureViewServer::onEndServerTick);
		ServerLifecycleEvents.SERVER_STOPPED.register(server -> RUNTIMES.remove(server));
	}

	public static Optional<NatureState> state(MinecraftServer server) {
		Runtime runtime = RUNTIMES.get(server);
		return runtime == null ? Optional.empty() : Optional.of(runtime.simulation().state());
	}

	private static void onServerStarted(MinecraftServer server) {
		NatureViewSavedData savedData =
				server.overworld().getDataStorage().computeIfAbsent(NatureViewSavedData.TYPE);
		NatureState restored = savedData.state();
		NatureSimulation simulation = restored == null
				? new NatureSimulation(server.overworld().getSeed())
				: NatureSimulation.fromState(restored);

		savedData.update(simulation.state());
		RUNTIMES.put(server, new Runtime(simulation, savedData));
		NatureViewMod.LOGGER.info(
				"NatureView state {}: {}",
				restored == null ? "initialized" : "restored",
				simulation.state().summary());
	}

	private static void onEndServerTick(MinecraftServer server) {
		Runtime runtime = RUNTIMES.get(server);
		if (runtime != null) {
			runtime.savedData().update(runtime.simulation().tick());
		}
	}

	private record Runtime(NatureSimulation simulation, NatureViewSavedData savedData) {
	}
}
