package com.natureview.client;

import com.natureview.client.demo.NatureViewHeroDemo;

import net.fabricmc.api.ClientModInitializer;

public class NatureViewClient implements ClientModInitializer {
	@Override
	public void onInitializeClient() {
		NatureViewHeroDemo.registerIfRequested();
	}
}
