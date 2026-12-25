package com.natureview.core;

import java.util.Objects;

/**
 * Server-side simulation cursor for one seed.
 *
 * <p>Movement happens only through {@link #tick()} or {@link #advance(long)};
 * client frame rate cannot advance or alter the natural state.</p>
 */
public final class NatureSimulation {
	public static final int TICKS_PER_SECOND = 20;

	private final long seed;
	private NatureState state;

	public NatureSimulation(long seed) {
		this.seed = seed;
		this.state = NatureStateSampler.sample(seed, 0);
	}

	private NatureSimulation(NatureState restoredState) {
		this.seed = restoredState.seed();
		this.state = restoredState;
	}

	public static NatureSimulation fromState(NatureState state) {
		Objects.requireNonNull(state, "state");
		return new NatureSimulation(state);
	}

	public long seed() {
		return seed;
	}

	public NatureState state() {
		return state;
	}

	public NatureState tick() {
		return advance(1);
	}

	public NatureState advance(long ticks) {
		if (ticks < 0) {
			throw new IllegalArgumentException("ticks must not be negative: " + ticks);
		}

		long nextTick = Math.addExact(state.tick(), ticks);
		state = NatureStateSampler.sample(seed, nextTick);
		return state;
	}
}
