# NatureView for Minecraft

A Fabric mod for a coherent, deterministic natural world in Minecraft Java Edition.
Terrain, climate, hydrology and weather will all read from one authoritative state.

## Product goal

NatureView exists to create an **epic, beautiful, believable world that players genuinely want to explore**:

- a world large enough for long journeys without seams or repetition;
- terrain with real scale, structure and memorable natural landmarks;
- weather, water, climate and ecology connected by visible causal consequences;
- audiovisual presentation that makes the world worth stopping for;
- deterministic state and simulation as the foundation that keeps that experience trustworthy over time.

Determinism, hashes and tick rates are engineering guarantees, not the product by themselves. The complete product target, design principles and acceptance direction live in [docs/ROADMAP.md](docs/ROADMAP.md).

## Target

- Minecraft Java Edition **26.4.1**
- Fabric Loader 0.20.1 / Fabric API 0.170.1+26.4.1
- Java 25

## Development

Requires JDK 25. No standalone Gradle install is needed; use the wrapper.

```sh
./gradlew build        # compile and produce build/libs/natureview-0.1.0.jar
./gradlew runClient    # launch a development client with the mod loaded
./gradlew runServer    # launch a development server
./gradlew genSources   # produce readable Minecraft sources for IDE inspection
```

The development client stores its world under `run/`.

## Status

The M1 natural-state heartbeat is implemented:

- a pure-Java, seed-driven state at a fixed 20 ticks/second, with fixed-point
  wind, cloud cover, precipitation, temperature and soil moisture;
- canonical versioned bytes and a SHA-256 state hash, locked by golden-vector
  tests;
- a server-authoritative tick hook, world-save persistence and `/nv state`;
- headless JUnit checks for determinism, divergence, reload continuation,
  frame-independent advancement, bounds and persistence encoding.

The M1 field sampler is a deterministic environmental baseline, not the final
climate or hydrology model. The next player-visible milestone is M2: the first
2 km × 2 km coastal-to-alpine place that proves the world can look and feel epic.

Terrain work has started in pure Java: one seed now defines a continuous western
ocean and coast, rolling inland country, a broad folded mountain range, a river
valley climbing back into the range, windward moisture and leeward rain shadow,
plus altitude- and temperature-driven snow lines. Headless tests render an
offline review map, sample golden terrain columns and reject broken relief,
missing landscape roles, abrupt steps, weak rain shadow or incoherent snow.

The pure sampler is now mapped to vertical block materials and wired into the
vanilla overworld `NoiseBasedChunkGenerator` through a Fabric Mixin at the end of
terrain construction. A second pass after vanilla decorations restores
NatureView as the final authority and maps the sampled climate to matching
vanilla biome roles. An isolated headless server smoke test confirmed warm-ocean
water, `ocean`, `stony_peaks`, `forest` grassland and rain-shadow `plains`, with
no Mixin injection errors.

NatureView now owns its vegetation too: temperature, moisture, terrain role,
altitude and slope choose oak, birch and spruce density; multiscale patches open
forest glades and meadows; tree canopies continue across chunk borders; and
ground cover adds short grass, ferns, dandelions and poppies on suitable soil.
The isolated runtime smoke test confirmed an oak trunk, persistent oak canopy
and forest fern in the generated chunk.

## Real-client M2 demo

The reproducible demo mode uses an isolated client directory and captures real
Minecraft frames:

```sh
./gradlew runClient -PnatureviewDemoClient
```

The demo configuration resolves Sodium 0.9.4 and Iris 1.12.5 only for this
isolated run, then enables the project-owned
[`NatureView-Soft`](demo/client/shaderpacks/NatureView-Soft) shaderpack. Its
grade is intentionally restrained: lifted midtones, moderate saturation, cool
shadows and warm highlights, a subtle blue horizon veil, vignette and dithering.
The 2560 × 1440 captures are real Minecraft frames with the stepped-pool river,
wind-driven biomes and stratified granite/diorite/andesite/tuff geology:

![Snow canyon and distant peaks](docs/screenshots/m2-real-snow-canyon.webp)

![Forest river canyon](docs/screenshots/m2-real-river-forest.webp)

![Windward forest hills](docs/screenshots/m2-real-windward-forest.webp)

![Alpine snow ridge](docs/screenshots/m2-real-alpine-ridge.webp)

![Rain-shadow red-bed badlands](docs/screenshots/m2-real-rain-shadow-badlands.webp)

The terrain and ecology proof is not yet the finished M2 experience: client-side
visual polish, six fixed viewpoints, frame timing and shader/integration-pack
work remain.

The `/nv state` and save-reload smoke test is complete as well: an isolated
dedicated server persisted physical tick 926, restored that checkpoint on
restart, and continued advancing deterministically. Automated and runtime smoke
verification stays headless so it does not interrupt normal desktop use.

The milestones and acceptance criteria live in [docs/ROADMAP.md](docs/ROADMAP.md).

## M0 in-game check

The Fabric 26.4.1 development client was launched with `./gradlew runClient`.
`NatureView loaded: ...` appears in `run/logs/latest.log`, a new Creative world
loaded, and `/seed` ran successfully. No worldgen changes yet — this is still a
vanilla world with the mod entrypoint loaded.

![NatureView dev client in a new world](docs/screenshots/m0-first-world.webp)

![Minecraft 26.4.1 modded main menu](docs/screenshots/m0-main-menu-modded.webp)

## License

Template-derived files are CC0-1.0; see [LICENSE](LICENSE).
