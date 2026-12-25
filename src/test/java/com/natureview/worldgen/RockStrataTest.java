package com.natureview.worldgen;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.EnumSet;

import org.junit.jupiter.api.Test;

class RockStrataTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void strataAreDeterministicAndExposeEveryRockFamily() {
		EnumSet<RockType> observed = EnumSet.noneOf(RockType.class);

		for (int x = -1_000; x <= 1_000; x += 37) {
			for (int y = 4; y <= 280; y += 29) {
				for (int z = -1_000; z <= 1_000; z += 43) {
					RockType first = RockStrata.typeAt(SEED, x, y, z);
					assertEquals(first, RockStrata.typeAt(SEED, x, y, z));
					observed.add(first);
				}
			}
		}

		assertEquals(EnumSet.allOf(RockType.class), observed);
	}

	@Test
	void neighboringSeedChangesGeologyWhilePreservingFamilyDiversity() {
		EnumSet<RockType> original = EnumSet.noneOf(RockType.class);
		EnumSet<RockType> shifted = EnumSet.noneOf(RockType.class);
		int differences = 0;

		for (int x = -800; x <= 800; x += 61) {
			for (int y = 4; y <= 260; y += 41) {
				RockType first = RockStrata.typeAt(SEED, x, y, 97);
				RockType second = RockStrata.typeAt(SEED + 1, x, y, 97);
				original.add(first);
				shifted.add(second);
				if (first != second) {
					differences++;
				}
			}
		}

		assertEquals(EnumSet.allOf(RockType.class), original);
		assertEquals(EnumSet.allOf(RockType.class), shifted);
		assertTrue(differences > 20);
	}
}
