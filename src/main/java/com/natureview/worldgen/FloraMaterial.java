package com.natureview.worldgen;

/**
 * Minecraft-free vegetation and ground-cover blocks placed by ecology.
 */
public enum FloraMaterial {
	OAK_LOG(true, false, false),
	OAK_LEAVES(false, true, false),
	BIRCH_LOG(true, false, false),
	BIRCH_LEAVES(false, true, false),
	SPRUCE_LOG(true, false, false),
	SPRUCE_LEAVES(false, true, false),
	SHORT_GRASS(false, false, true),
	FERN(false, false, true),
	DANDELION(false, false, true),
	POPPY(false, false, true);

	private final boolean log;
	private final boolean leaves;
	private final boolean groundCover;

	FloraMaterial(boolean log, boolean leaves, boolean groundCover) {
		this.log = log;
		this.leaves = leaves;
		this.groundCover = groundCover;
	}

	public boolean isLog() {
		return log;
	}

	public boolean isLeaves() {
		return leaves;
	}

	public boolean isGroundCover() {
		return groundCover;
	}
}
