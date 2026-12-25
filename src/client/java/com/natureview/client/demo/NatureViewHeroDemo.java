package com.natureview.client.demo;

import java.io.File;
import java.util.List;
import java.util.concurrent.atomic.AtomicBoolean;

import com.natureview.worldgen.HeroViewpoints;

import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.KeyMapping;
import net.minecraft.client.Minecraft;
import net.minecraft.client.Screenshot;
import net.minecraft.core.Holder;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.clock.ServerClockManager;
import net.minecraft.world.clock.WorldClock;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.saveddata.WeatherData;
import net.minecraft.world.phys.Vec3;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Opt-in, isolated real-client capture mode used for visual verification.
 */
public final class NatureViewHeroDemo {
	private static final Logger LOGGER = LoggerFactory.getLogger("natureview-demo");
	private static final int COMMAND_SETTLE_TICKS = 40;
	private static final int VIEW_RENDER_TICKS = 180;
	private static final int EXIT_DELAY_TICKS = 50;

	private NatureViewHeroDemo() {
	}

	public static void registerIfRequested() {
		if (!Boolean.getBoolean("natureview.demo")) {
			return;
		}

		ClientTickEvents.END_CLIENT_TICK.register(new Controller(Minecraft.getInstance()));
	}

	private static final class Controller implements ClientTickEvents.EndTick {
		private final Minecraft client;
		private final File gameDirectory;
		private final AtomicBoolean captureFinished = new AtomicBoolean(true);
		private List<HeroViewpoints.Viewpoint> viewpoints;
		private Phase phase = Phase.WAIT_FOR_WORLD;
		private int timer;
		private int ticksInWorld;
		private int viewpointIndex = -1;

		private Controller(Minecraft client) {
			this.client = client;
			this.gameDirectory = client.gameDirectory;
		}

		@Override
		public void onEndTick(Minecraft ignored) {
			if (phase == Phase.FINISHED || client.player == null || client.level == null) {
				return;
			}

			switch (phase) {
				case WAIT_FOR_WORLD -> prepareWorld();
				case PREPARE -> tickPrepare();
				case RENDER_VIEW -> tickRenderView();
				case CAPTURE -> tickCapture();
				case EXIT -> tickExit();
				case FINISHED -> {
				}
			}
		}

		private void prepareWorld() {
			ticksInWorld++;
			if (ticksInWorld < 30) {
				return;
			}

			viewpoints = HeroViewpoints.forSeed(client.getSingleplayerServer().overworld().getSeed());
			client.options.pauseOnLostFocus = false;
			client.options.renderDistance().set(16);
			client.options.simulationDistance().set(10);
			client.options.fov().set(84);
			KeyMapping.click(client.options.keyToggleGui.getDefaultKey());
			MinecraftServer server = client.getSingleplayerServer();
			server.execute(() -> {
				ServerPlayer player = serverPlayer(server);
				if (player != null) {
					server.setForceGameMode(true);
					player.setGameMode(GameType.SPECTATOR);
					LOGGER.info("Demo player mode={} spectator={}", player.gameMode(), player.isSpectator());
				}

				WeatherData weather = server.overworld().getWeatherData();
				weather.setClearWeatherTime(1_000_000);
				weather.setRaining(false);
				weather.setThundering(false);

				Holder<WorldClock> clock = server.overworld().dimensionType().defaultClock().orElseThrow();
				ServerClockManager clocks = server.clockManager();
				clocks.setTotalTicks(clock, 6_000);
				if (!clocks.getInstance(clock).isPaused()) {
					clocks.setPaused(clock, true);
				}
			});
			phase = Phase.PREPARE;
			timer = COMMAND_SETTLE_TICKS;
		}

		private void tickPrepare() {
			if (--timer > 0) {
				return;
			}

			startNextView();
		}

		private void startNextView() {
			viewpointIndex++;
			if (viewpointIndex >= viewpoints.size()) {
				phase = Phase.EXIT;
				timer = EXIT_DELAY_TICKS;
				return;
			}

			HeroViewpoints.Viewpoint view = viewpoints.get(viewpointIndex);
			MinecraftServer server = client.getSingleplayerServer();
			server.execute(() -> {
				Holder<WorldClock> clock = server.overworld().dimensionType().defaultClock().orElseThrow();
				server.clockManager().setTotalTicks(clock, view.dayTime());
				ServerPlayer player = serverPlayer(server);
				if (player != null) {
					player.connection.teleport(
							view.x() + 0.5,
							view.y() + 0.1,
							view.z() + 0.5,
							view.yaw(),
							view.pitch());
					LOGGER.info(
							"Prepared {} at {} yaw={} pitch={} mode={}",
							view.id(),
							player.position(),
							view.yaw(),
							view.pitch(),
							player.gameMode());
				}
			});
			phase = Phase.RENDER_VIEW;
			timer = VIEW_RENDER_TICKS;
		}

		private void tickRenderView() {
			HeroViewpoints.Viewpoint view = viewpoints.get(viewpointIndex);
			lockCamera(view);
			if (--timer > 0) {
				return;
			}

			LOGGER.info(
					"Capturing {} playerPos={} yaw={} pitch={} spectator={}",
					view.id(),
					client.player.position(),
					client.player.getYRot(),
					client.player.getXRot(),
					client.player.isSpectator());
			captureFinished.set(false);
			Screenshot.grab(
					gameDirectory,
					view.id(),
					client.gameRenderer.mainRenderTarget(),
					1,
					message -> captureFinished.set(true));
			phase = Phase.CAPTURE;
		}

		private void tickCapture() {
			lockCamera(viewpoints.get(viewpointIndex));
			if (captureFinished.get()) {
				startNextView();
			}
		}

		private void lockCamera(HeroViewpoints.Viewpoint view) {
			client.player.absSnapTo(
					view.x() + 0.5,
					view.y() + 0.1,
					view.z() + 0.5,
					view.yaw(),
					view.pitch());
			client.player.setDeltaMovement(Vec3.ZERO);
		}

		private void tickExit() {
			if (--timer <= 0) {
				phase = Phase.FINISHED;
				client.stop();
			}
		}

		private ServerPlayer serverPlayer(MinecraftServer server) {
			return server.getPlayerList().getPlayer(client.player.getUUID());
		}
	}

	private enum Phase {
		WAIT_FOR_WORLD,
		PREPARE,
		RENDER_VIEW,
		CAPTURE,
		EXIT,
		FINISHED
	}
}
