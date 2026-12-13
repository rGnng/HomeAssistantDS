# HomeAssistantDS

A dual-screen Home Assistant remote for the **ANBERNIC RG DS Plus** on nibOS. The upper display shows up to four live sensor readings. The lower screen holds the controls, including lights, switches, scenes and [climate settings](https://www.home-assistant.io/integrations/climate/). Extra sensors remain visible as read-only tiles below.

<img src="docs/preview.png" width="400" alt="Sample dashboard with four sensor readings and four controls">

## Controls

| Action | Handheld | Touch |
| --- | --- | --- |
| Move focus | D-pad | Tap a tile to activate it |
| Switch power or open climate settings | A | Tap a tile |
| Activate a scene | A twice | Tap twice |
| Adjust climate settings | Up or Down selects a row, Left or Right adjusts, A applies | Tap − or +, then Apply |
| Toggle the linked auxiliary switch | Select its row and press A | Tap its row |
| Edit a dashboard slot | Y, select a slot, A | Edit, then tap a slot |
| Pick an entity | Left or Right changes category, Up or Down selects, A saves | Tap a category, then an entity |
| Change page in long lists | L1 or R1 | Prev or Next |
| Cancel or go back | B | Back |
| Refresh | X | Refresh or wait four seconds |
| Open SwitchDS | LB1 | Tap the four squares |

Each dashboard page has eight slots. Editing a slot saves the choice on this device immediately. Clear removes a slot assignment without changing anything in Home Assistant. Open the editor to see all eight positions in order, including empty slots. A new installation automatically groups available entities by type until a layout is saved.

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

## Optional one-time M5 import

Run the helper on a machine with access to the M5 Home Control setup page. It reads the first page only. It exports the title, eight slots, display names, climate mode restrictions and auxiliary assignments. It skips credentials and network settings. The handheld then talks directly to Home Assistant.

To install on a handheld that has no saved dashboard, set `M5_URL` to the setup URL and `HANDHELD` to the SSH destination.

```sh
set -eo pipefail
umask 077
file=$(mktemp)
trap 'unlink "$file"' EXIT
python3 tools/import_m5.py "$M5_URL" > "$file"
ssh "$HANDHELD" 'set -C; umask 077; cat > ~/.config/homeassistantds/dashboard.json' < "$file"
```

Reopen Home. Run `./HomeAssistantDS --check` to verify the slot and auxiliary counts. The local configuration and dashboard files stay private to the handheld user.

## Install on nibOS

For the integrated build, use a [DeckDS](https://github.com/rGnng/DeckDS) native checkout with a Home-capable SwitchDS client (`switchds::App::Home` and `SwitchClient::draw(SDL_Renderer*)`). The default build works independently. Cross-compile with an ARM64 toolchain whose sysroot contains the dependencies above.

```sh
cmake -S . -B build-arm -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DSWITCHDS_ROOT="$PWD/../DeckDS/Native"
cmake --build build-arm
```

Place the executable `HomeAssistantDS` beside `SwitchDS` and `ClockDS` in `~/deckds-port/app/`. Keep the bundled fonts in the adjacent `fonts/` directory. Restart the user service with `systemctl --user restart switchds` and choose **Home** in Apps. SwitchDS launches the app on demand with `--kiosk --swap-displays`. Returning to the player closes the remote.

Droid Sans Fallback is bundled under the [Apache License 2.0](fonts/LICENSE-Droid.txt). The bundled Space Grotesk and M PLUS 1p fonts include their SIL Open Font License files in [fonts](fonts/).
