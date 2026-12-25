package com.natureview.persistence;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertInstanceOf;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.file.Path;

import com.natureview.core.NatureSimulation;
import com.natureview.core.NatureState;

import net.minecraft.SharedConstants;
import net.minecraft.core.RegistryAccess;
import net.minecraft.nbt.CompoundTag;
import net.minecraft.nbt.NbtOps;
import net.minecraft.nbt.Tag;
import net.minecraft.util.datafix.DataFixers;
import net.minecraft.world.level.storage.SavedDataStorage;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

class NatureViewSavedDataTest {
	@Test
	void stateSurvivesMinecraftCodecRoundTripAsTheSameCanonicalBytes() {
		NatureSimulation simulation = new NatureSimulation(-123_456_789L);
		simulation.advance(4_200);
		NatureState expected = simulation.state();

		NatureViewSavedData saved = new NatureViewSavedData();
		saved.update(expected);

		Tag encoded = NatureViewSavedData.codecForTesting()
				.encodeStart(NbtOps.INSTANCE, saved)
				.getOrThrow();
		assertInstanceOf(CompoundTag.class, encoded);

		NatureViewSavedData decoded = NatureViewSavedData.codecForTesting()
				.parse(NbtOps.INSTANCE, encoded)
				.getOrThrow();

		assertEquals(expected, decoded.state());
		assertEquals(expected.stateHash(), decoded.state().stateHash());
	}

	@Test
	void missingStateIsReportedInsteadOfSilentlyReset() {
		var result = NatureViewSavedData.codecForTesting().parse(NbtOps.INSTANCE, new CompoundTag());

		assertTrue(result.error().isPresent());
	}

	@Test
	void minecraftDataStorageReloadsTheSameStateFromDisk(@TempDir Path temporaryDirectory) {
		SharedConstants.tryDetectVersion();

		NatureSimulation simulation = new NatureSimulation(7_654_321L);
		simulation.advance(66_666);
		NatureState expected = simulation.state();

		try (SavedDataStorage storage = new SavedDataStorage(
				temporaryDirectory,
				DataFixers.getDataFixer(),
				RegistryAccess.EMPTY)) {
			NatureViewSavedData saved =
					storage.computeIfAbsent(NatureViewSavedData.TYPE);
			saved.update(expected);
			storage.saveAndJoin();
		}

		try (SavedDataStorage reloadedStorage = new SavedDataStorage(
				temporaryDirectory,
				DataFixers.getDataFixer(),
				RegistryAccess.EMPTY)) {
			NatureViewSavedData reloaded =
					reloadedStorage.computeIfAbsent(NatureViewSavedData.TYPE);

			assertEquals(expected, reloaded.state());
			assertEquals(expected.stateHash(), reloaded.state().stateHash());
		}
	}
}
