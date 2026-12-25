package com.natureview.worldgen;

public enum TreeSpecies {
	OAK(FloraMaterial.OAK_LOG, FloraMaterial.OAK_LEAVES),
	BIRCH(FloraMaterial.BIRCH_LOG, FloraMaterial.BIRCH_LEAVES),
	SPRUCE(FloraMaterial.SPRUCE_LOG, FloraMaterial.SPRUCE_LEAVES);

	private final FloraMaterial log;
	private final FloraMaterial leaves;

	TreeSpecies(FloraMaterial log, FloraMaterial leaves) {
		this.log = log;
		this.leaves = leaves;
	}

	public FloraMaterial log() {
		return log;
	}

	public FloraMaterial leaves() {
		return leaves;
	}
}
