package com.natureview.core;

import java.util.Locale;
import java.util.Objects;

/**
 * One authoritative snapshot of NatureView at a fixed simulation tick.
 */
public record NatureState(long seed, long tick, NaturalFields fields) {
	public NatureState {
		if (tick < 0) {
			throw new IllegalArgumentException("tick must not be negative: " + tick);
		}

		Objects.requireNonNull(fields, "fields");
	}

	public byte[] canonicalBytes() {
		return NatureStateCodec.encode(this);
	}

	public String stateHash() {
		return NatureStateCodec.sha256Hex(canonicalBytes());
	}

	public String summary() {
		return String.format(
				Locale.ROOT,
				"seed=%d tick=%d hash=%s windEast=%.2f m/s windNorth=%.2f m/s cloudCover=%.1f%% precipitation=%.2f mm/h temperature=%.1f C soilMoisture=%.1f%%",
				seed,
				tick,
				stateHash(),
				fields.windEastMetersPerSecond(),
				fields.windNorthMetersPerSecond(),
				fields.cloudCover() * 100.0,
				fields.precipitationMillimetersPerHour(),
				fields.temperatureCelsius(),
				fields.soilMoisture() * 100.0);
	}
}
