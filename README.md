# HomeAssistantDS

A dual-screen Home Assistant remote for the **ANBERNIC RG DS Plus** on nibOS. The upper display shows the selected entity, its state and a household summary. The lower touchscreen lists lights, switches, scenes and sensors. Binary sensors appear under Sensors.

<img src="docs/preview.png" width="400" alt="Two-screen preview with six simulated lights">

## Controls

| Action | Handheld | Touch |
| --- | --- | --- |
| Change category | Left or Right | Tap a tab |
| Inspect an entity | Up or Down | Tap its name |
| Change page | L1 or R1 | Tap a bottom arrow |
| Turn a light or switch on or off | A | Tap the state or the bottom action |
| Activate a scene | A twice | Tap Run, then Confirm |
| Cancel confirmation | B | Tap a name or tab |
| Refresh | X | Automatic every four seconds |
| Open SwitchDS | LB1 or B | Tap the four squares |

Sensors are read-only. Controls are disabled while disconnected. The last known values stay visible until the next successful refresh. The app polls the [Home Assistant REST API](https://contributors.home-assistant.io/core/internals/rest-api/) in a worker thread, sends explicit on or off commands and reads the resulting states. Failed actions do not enter a retry queue.

## Build

Use CMake 3.21 or later, a C++20 compiler, SDL3 and SDL3_ttf 3.2 or later, libcurl and json-c development packages. Native builds with tests also need Python 3.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/HomeAssistantDS --demo
```

The desktop preview stacks the screens in one window. Use the arrow keys, Q and E for paging, Enter for A, X to refresh and Escape for B. Standalone builds exit when you open Apps. The demo and test suite use synthetic data. Generate a sample screenshot with `--snapshot preview.bmp`.

## Connect

Create a long-lived access token in your Home Assistant user profile. On the handheld, create a private file for the user that launches the app.

```sh
umask 077
mkdir -p ~/.config/homeassistantds
touch ~/.config/homeassistantds/config.json
chmod 600 ~/.config/homeassistantds/config.json
```

Edit that file with your server's base URL and token. Keep the token out of command lines and source control.

```json
{
  "url": "https://home.example.org",
  "token": "REPLACE_WITH_YOUR_TOKEN"
}
```

The app accepts HTTP or HTTPS. Plain HTTP sends the token unencrypted. Use HTTPS for untrusted networks. Run `./HomeAssistantDS --check` to verify access without opening the displays or changing any devices. It prints connection status and counts only. Reopen Home after editing the config.

## Install on nibOS

For the integrated build, use a [DeckDS](https://github.com/rGnng/DeckDS) native checkout with a Home-capable SwitchDS client (`switchds::App::Home` and `SwitchClient::draw(SDL_Renderer*)`). The default build works independently. Cross-compile with an ARM64 toolchain whose sysroot contains the dependencies above.

```sh
cmake -S . -B build-arm -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DSWITCHDS_ROOT="$PWD/../DeckDS/Native"
cmake --build build-arm
```

Place the executable `HomeAssistantDS` beside `SwitchDS` and `ClockDS` in `~/deckds-port/app/`. Keep the bundled fonts in the adjacent `fonts/` directory. Restart the user service with `systemctl --user restart switchds` and choose **Home** in Apps. SwitchDS launches the app on demand with `--kiosk --swap-displays`. Returning to the player closes the remote.

The bundled Space Grotesk and M PLUS 1p fonts include their SIL Open Font License files in [fonts](fonts/).
