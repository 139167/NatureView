package com.natureview.core;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.ByteBuffer;

import org.junit.jupiter.api.Test;

class NatureStateCodecTest {
	private static final NatureState STATE = new NatureState(
			0x1234_5678_9ABC_DEF0L,
			987_654_321L,
			new NaturalFields(-12_345, 6_789, 625_000, 3_750, 14_250, 560_000));

	@Test
	void canonicalEncodingRoundTripsExactly() {
		byte[] encoded = NatureStateCodec.encode(STATE);

		assertEquals(48, encoded.length);
		assertEquals(STATE, NatureStateCodec.decode(encoded));
		assertArrayEquals(encoded, NatureStateCodec.encode(NatureStateCodec.decode(encoded)));
	}

	@Test
	void stateHashUsesLowercaseHexSha256() {
		String hash = STATE.stateHash();

		assertEquals(64, hash.length());
		assertTrue(hash.matches("[0-9a-f]{64}"));
		assertEquals(hash, NatureStateCodec.sha256Hex(STATE.canonicalBytes()));
	}

	@Test
	void corruptOrUnknownEncodingsAreRejected() {
		assertThrows(IllegalArgumentException.class, () -> NatureStateCodec.decode(new byte[47]));

		byte[] wrongMagic = STATE.canonicalBytes();
		ByteBuffer.wrap(wrongMagic).putInt(0);
		assertThrows(IllegalArgumentException.class, () -> NatureStateCodec.decode(wrongMagic));

		byte[] futureVersion = STATE.canonicalBytes();
		ByteBuffer.wrap(futureVersion).putInt(4, NatureStateCodec.FORMAT_VERSION + 1);
		assertThrows(IllegalArgumentException.class, () -> NatureStateCodec.decode(futureVersion));

		byte[] invalidField = STATE.canonicalBytes();
		ByteBuffer.wrap(invalidField).putInt(44, NaturalFields.PARTS_PER_MILLION + 1);
		assertThrows(IllegalArgumentException.class, () -> NatureStateCodec.decode(invalidField));
	}

	@Test
	void humanSummaryIncludesAllCoreFields() {
		String summary = STATE.summary();

		assertTrue(summary.contains("seed=" + STATE.seed()));
		assertTrue(summary.contains("tick=" + STATE.tick()));
		assertTrue(summary.contains("hash=" + STATE.stateHash()));
		assertTrue(summary.contains("windEast=-12.35 m/s"));
		assertTrue(summary.contains("windNorth=6.79 m/s"));
		assertTrue(summary.contains("cloudCover=62.5%"));
		assertTrue(summary.contains("precipitation=3.75 mm/h"));
		assertTrue(summary.contains("temperature=14.3 C"));
		assertTrue(summary.contains("soilMoisture=56.0%"));
	}
}
