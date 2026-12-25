package com.natureview.command;

import com.mojang.brigadier.context.CommandContext;

import com.natureview.core.NatureState;
import com.natureview.server.NatureViewServer;

import net.fabricmc.fabric.api.command.v2.CommandRegistrationCallback;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.commands.Commands;
import net.minecraft.network.chat.Component;

public final class NatureViewCommands {
	private NatureViewCommands() {
	}

	public static void registerEvents() {
		CommandRegistrationCallback.EVENT.register((dispatcher, registryAccess, environment) ->
				dispatcher.register(Commands.literal("nv")
						.then(Commands.literal("state").executes(NatureViewCommands::showState))));
	}

	private static int showState(CommandContext<CommandSourceStack> context) {
		CommandSourceStack source = context.getSource();
		return NatureViewServer.state(source.getServer())
				.map(state -> {
					source.sendSuccess(() -> Component.literal("NatureView " + state.summary()), false);
					return 1;
				})
				.orElseGet(() -> {
					source.sendFailure(Component.literal("NatureView state is not initialized yet"));
					return 0;
				});
	}
}
