# NatureView for Minecraft

A Fabric mod for a coherent, deterministic natural world in Minecraft Java Edition.
Terrain, climate, hydrology and weather will all read from one authoritative state.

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

Scaffold only. Next: the tick-level natural state, an `/nv` command and HUD marker,
then the first weather field ("one rain front coming in from the sea").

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
