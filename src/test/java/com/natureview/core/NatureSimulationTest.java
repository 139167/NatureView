package com.natureview.core;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

class NatureSimulationTest {
	private static final long SEED = 0x4E41545552455649L;

	@Test
	void canonicalGoldenVectorsRemainStable() {
		NatureSimulation first = new NatureSimulation(SEED);
		first.advance(123_456);
		assertEquals(
				"5b98889116647d36d71f6d48a110cb25ff9ed71ddfad30bce80016d68a915232",
				first.state().stateHash());

		NatureSimulation second = new NatureSimulation(-123_456_789L);
		second.advance(4_200);
		assertEquals(
				"397792f892948260c90d44529183f9ddf60c6c40d9773ce65ce84ee6081d0d50",
				second.state().stateHash());
	}

	@Test
	void sameSeedAndTickProduceSameStateAndHash() {
		NatureSimulation first = new NatureSimulation(SEED);
		NatureSimulation second = new NatureSimulation(SEED);

		first.advance(123_456);
		second.advance(123_456);

		assertEquals(first.state(), second.state());
		assertEquals(first.state().stateHash(), second.state().stateHash());
	}

	@Test
	void differentSeedsDivergeAtTheSameTick() {
		NatureSimulation first = new NatureSimulation(SEED);
		NatureSimulation second = new NatureSimulation(SEED + 1);

		first.advance(2_000);
		second.advance(2_000);

		assertNotEquals(first.state(), second.state());
		assertNotEquals(first.state().stateHash(), second.state().stateHash());
	}

	@Test
	void tickBatchingDoesNotChangeTheState() {
		NatureSimulation batched = new NatureSimulation(SEED);
		NatureSimulation singleStepped = new NatureSimulation(SEED);

		batched.advance(73_921);
		for (int tick = 0; tick < 73_921; tick++) {
			singleStepped.tick();
		}

		assertEquals(batched.state(), singleStepped.state());
	}

	@Test
	void restoredStateContinuesExactlyLikeLiveSimulation() {
		NatureSimulation live = new NatureSimulation(SEED);
		live.advance(8_000);

		byte[] checkpoint = live.state().canonicalBytes();
		NatureSimulation restored = NatureSimulation.fromState(NatureStateCodec.decode(checkpoint));

		live.advance(12_000);
		restored.advance(12_000);

		assertEquals(live.state(), restored.state());
		assertEquals(live.state().stateHash(), restored.state().stateHash());
	}

	@Test
	void sampledFieldsStayInsideTheirPhysicalBounds() {
		long[] ticks = {0, 1, 19, 20, 2_399, 26_000, 86_400, 288_000, 1_000_000};

		for (long seed : new long[] {Long.MIN_VALUE, -1, 0, 1, SEED, Long.MAX_VALUE}) {
			NatureSimulation simulation = new NatureSimulation(seed);
			for (long tick : ticks) {
				NatureState state = simulation.advance(tick - simulation.state().tick());
				NaturalFields fields = state.fields();

				assertTrue(Math.abs(fields.windEastMillimetersPerSecond())
						<= NaturalFields.MAX_WIND_MILLIMETERS_PER_SECOND);
				assertTrue(Math.abs(fields.windNorthMillimetersPerSecond())
						<= NaturalFields.MAX_WIND_MILLIMETERS_PER_SECOND);
				assertTrue(fields.cloudCoverPartsPerMillion() >= 0);
				assertTrue(fields.cloudCoverPartsPerMillion() <= NaturalFields.PARTS_PER_MILLION);
				assertTrue(fields.precipitationMicrometersPerHour() >= 0);
				assertTrue(fields.precipitationMicrometersPerHour()
						<= NaturalFields.MAX_PRECIPITATION_MICROMETERS_PER_HOUR);
				assertTrue(fields.temperatureMilliDegreesCelsius()
						>= NaturalFields.MIN_TEMPERATURE_MILLI_DEGREES_CELSIUS);
				assertTrue(fields.temperatureMilliDegreesCelsius()
						<= NaturalFields.MAX_TEMPERATURE_MILLI_DEGREES_CELSIUS);
				assertTrue(fields.soilMoisturePartsPerMillion() >= 0);
				assertTrue(fields.soilMoisturePartsPerMillion() <= NaturalFields.PARTS_PER_MILLION);
			}
		}
	}

	@Test
	void precipitationOnlyAppearsInSubstantialCloudCover() {
		NatureSimulation simulation = new NatureSimulation(SEED);

		for (int sample = 0; sample < 10_000; sample++) {
			NaturalFields fields = simulation.advance(997).fields();
			if (fields.cloudCoverPartsPerMillion() <= 600_000) {
				assertEquals(0, fields.precipitationMicrometersPerHour());
			}
		}
	}

	@Test
	void simulationRejectsTimeTravel() {
		NatureSimulation simulation = new NatureSimulation(SEED);

		assertThrows(IllegalArgumentException.class, () -> simulation.advance(-1));
		assertEquals(20, NatureSimulation.TICKS_PER_SECOND);
	}
}
