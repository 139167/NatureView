package com.natureview.core;

/**
 * The smallest authoritative description of the natural world.
 *
 * <p>Values use fixed-point integers so a state has one canonical representation
 * on every JVM. Human-facing accessors expose physical units without changing
 * the stored value.</p>
 */
public record NaturalFields(
		int windEastMillimetersPerSecond,
		int windNorthMillimetersPerSecond,
		int cloudCoverPartsPerMillion,
		int precipitationMicrometersPerHour,
		int temperatureMilliDegreesCelsius,
		int soilMoisturePartsPerMillion) {
	public static final int PARTS_PER_MILLION = 1_000_000;
	public static final int MAX_WIND_MILLIMETERS_PER_SECOND = 60_000;
	public static final int MAX_PRECIPITATION_MICROMETERS_PER_HOUR = 200_000;
	public static final int MIN_TEMPERATURE_MILLI_DEGREES_CELSIUS = -100_000;
	public static final int MAX_TEMPERATURE_MILLI_DEGREES_CELSIUS = 70_000;

	public NaturalFields {
		requireRange("wind east", windEastMillimetersPerSecond, -MAX_WIND_MILLIMETERS_PER_SECOND, MAX_WIND_MILLIMETERS_PER_SECOND);
		requireRange("wind north", windNorthMillimetersPerSecond, -MAX_WIND_MILLIMETERS_PER_SECOND, MAX_WIND_MILLIMETERS_PER_SECOND);
		requireRange("cloud cover", cloudCoverPartsPerMillion, 0, PARTS_PER_MILLION);
		requireRange("precipitation", precipitationMicrometersPerHour, 0, MAX_PRECIPITATION_MICROMETERS_PER_HOUR);
		requireRange(
				"temperature",
				temperatureMilliDegreesCelsius,
				MIN_TEMPERATURE_MILLI_DEGREES_CELSIUS,
				MAX_TEMPERATURE_MILLI_DEGREES_CELSIUS);
		requireRange("soil moisture", soilMoisturePartsPerMillion, 0, PARTS_PER_MILLION);
	}

	public double windEastMetersPerSecond() {
		return windEastMillimetersPerSecond / 1_000.0;
	}

	public double windNorthMetersPerSecond() {
		return windNorthMillimetersPerSecond / 1_000.0;
	}

	public double cloudCover() {
		return cloudCoverPartsPerMillion / (double) PARTS_PER_MILLION;
	}

	public double precipitationMillimetersPerHour() {
		return precipitationMicrometersPerHour / 1_000.0;
	}

	public double temperatureCelsius() {
		return temperatureMilliDegreesCelsius / 1_000.0;
	}

	public double soilMoisture() {
		return soilMoisturePartsPerMillion / (double) PARTS_PER_MILLION;
	}

	private static void requireRange(String name, int value, int minimum, int maximum) {
		if (value < minimum || value > maximum) {
			throw new IllegalArgumentException(
					name + " must be in [" + minimum + ", " + maximum + "], got " + value);
		}
	}
}
