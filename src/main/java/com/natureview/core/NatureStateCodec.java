package com.natureview.core;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HexFormat;
import java.util.Objects;

/**
 * Versioned canonical binary encoding for {@link NatureState}.
 *
 * <p>The encoding is deliberately explicit: big-endian fixed-width primitives,
 * no reflection and no JVM-default serialization. It can therefore be hashed,
 * archived as a golden vector and migrated deliberately.</p>
 */
public final class NatureStateCodec {
	private static final int MAGIC = 0x4E565354; // "NVST"
	private static final int ENCODED_BYTES = 48;

	public static final int FORMAT_VERSION = 1;

	private NatureStateCodec() {
	}

	public static byte[] encode(NatureState state) {
		Objects.requireNonNull(state, "state");

		NaturalFields fields = state.fields();
		ByteBuffer buffer = ByteBuffer.allocate(ENCODED_BYTES).order(ByteOrder.BIG_ENDIAN);
		buffer.putInt(MAGIC);
		buffer.putInt(FORMAT_VERSION);
		buffer.putLong(state.seed());
		buffer.putLong(state.tick());
		buffer.putInt(fields.windEastMillimetersPerSecond());
		buffer.putInt(fields.windNorthMillimetersPerSecond());
		buffer.putInt(fields.cloudCoverPartsPerMillion());
		buffer.putInt(fields.precipitationMicrometersPerHour());
		buffer.putInt(fields.temperatureMilliDegreesCelsius());
		buffer.putInt(fields.soilMoisturePartsPerMillion());
		return buffer.array();
	}

	public static NatureState decode(byte[] encoded) {
		Objects.requireNonNull(encoded, "encoded");
		if (encoded.length != ENCODED_BYTES) {
			throw new IllegalArgumentException(
					"Nature state must be " + ENCODED_BYTES + " bytes, got " + encoded.length);
		}

		ByteBuffer buffer = ByteBuffer.wrap(encoded).order(ByteOrder.BIG_ENDIAN);
		int magic = buffer.getInt();
		if (magic != MAGIC) {
			throw new IllegalArgumentException("Invalid NatureView state magic");
		}

		int version = buffer.getInt();
		if (version != FORMAT_VERSION) {
			throw new IllegalArgumentException("Unsupported NatureView state version: " + version);
		}

		long seed = buffer.getLong();
		long tick = buffer.getLong();
		NaturalFields fields = new NaturalFields(
				buffer.getInt(),
				buffer.getInt(),
				buffer.getInt(),
				buffer.getInt(),
				buffer.getInt(),
				buffer.getInt());
		return new NatureState(seed, tick, fields);
	}

	public static String sha256Hex(byte[] bytes) {
		Objects.requireNonNull(bytes, "bytes");

		try {
			return HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(bytes));
		} catch (NoSuchAlgorithmException exception) {
			throw new IllegalStateException("SHA-256 is required by the Java platform", exception);
		}
	}
}
