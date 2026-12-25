package com.natureview.persistence;

import java.util.Optional;

import com.mojang.serialization.Codec;
import com.mojang.serialization.DataResult;

import com.natureview.NatureViewMod;
import com.natureview.core.NatureState;
import com.natureview.core.NatureStateCodec;

import net.minecraft.nbt.CompoundTag;
import net.minecraft.resources.Identifier;
import net.minecraft.util.datafix.DataFixTypes;
import net.minecraft.world.level.saveddata.SavedData;
import net.minecraft.world.level.saveddata.SavedDataType;

/**
 * Minecraft save-file bridge. The authoritative bytes remain the pure-Java
 * canonical format so persistence, hashing and replay share one definition.
 */
public final class NatureViewSavedData extends SavedData {
	public static final Identifier ID = NatureViewMod.id("natural_state");

	private static final String STATE_KEY = "canonical_state";
	private static final Codec<NatureViewSavedData> CODEC =
			CompoundTag.CODEC.flatXmap(NatureViewSavedData::decode, NatureViewSavedData::encode);

	public static final SavedDataType<NatureViewSavedData> TYPE = new SavedDataType<>(
			ID,
			NatureViewSavedData::new,
			CODEC,
			DataFixTypes.SAVED_DATA_COMMAND_STORAGE);

	private NatureState state;

	public NatureViewSavedData() {
	}

	private NatureViewSavedData(NatureState state) {
		this.state = state;
	}

	public NatureState state() {
		return state;
	}

	public void update(NatureState newState) {
		state = newState;
		setDirty();
	}

	private static DataResult<NatureViewSavedData> decode(CompoundTag tag) {
		Optional<byte[]> encoded = tag.getByteArray(STATE_KEY);
		if (encoded.isEmpty()) {
			return DataResult.error(() -> "Missing NatureView " + STATE_KEY);
		}

		try {
			return DataResult.success(new NatureViewSavedData(NatureStateCodec.decode(encoded.get())));
		} catch (IllegalArgumentException exception) {
			return DataResult.error(exception::getMessage);
		}
	}

	private static DataResult<CompoundTag> encode(NatureViewSavedData data) {
		if (data.state == null) {
			return DataResult.error(() -> "Cannot save an uninitialized NatureView state");
		}

		CompoundTag tag = new CompoundTag();
		tag.putByteArray(STATE_KEY, NatureStateCodec.encode(data.state));
		return DataResult.success(tag);
	}

	static Codec<NatureViewSavedData> codecForTesting() {
		return CODEC;
	}
}
