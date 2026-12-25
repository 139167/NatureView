package com.natureview;

import com.natureview.command.NatureViewCommands;
import com.natureview.server.NatureViewServer;

import net.fabricmc.api.ModInitializer;

import net.minecraft.resources.Identifier;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

public class NatureViewMod implements ModInitializer {
	public static final String MOD_ID = "natureview";

	public static final Logger LOGGER = LoggerFactory.getLogger(MOD_ID);

	@Override
	public void onInitialize() {
		NatureViewServer.registerEvents();
		NatureViewCommands.registerEvents();
		LOGGER.info("NatureView loaded: terrain, climate, hydrology and weather will share one state.");
	}

	public static Identifier id(String path) {
		return Identifier.fromNamespaceAndPath(MOD_ID, path);
	}
}
