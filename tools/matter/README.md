# WiFi Radar as a Matter occupancy sensor

This optional [matter.js](https://github.com/matter-js/matter.js) adapter runs on a computer on the radar’s LAN. It reads `GET /api/status` from a v3 radar and exposes a Matter occupancy sensor over IP. The ESP32 firmware stays unchanged. Keep the computer awake and the adapter running for updates.

## Set up

1. Install [Node.js](https://nodejs.org/) 22.13 or newer with npm. Make sure the radar dashboard opens on this computer. Use a trusted LAN with local IPv6 and multicast enabled for Matter.
2. From the project root, run these commands in a terminal. Substitute the current address from the radar display.

   ```sh
   cd tools/matter
   npm ci --ignore-scripts --no-fund --no-audit
   npm start -- http://192.168.1.25/
   ```

3. In a compatible home app, add a Matter accessory. Scan the QR code in the terminal or enter the manual code. Pairing details appear only for an unpaired profile in an interactive terminal. Keep them private.
4. Wait for **Radar connected**, then walk near the radio path to test the sensor. Press **Ctrl+C** to stop. Repeat the start command to resume.

This DIY accessory uses matter.js test credentials (VID `0xFFF1`, PID `0x8000`). Pairing depends on controller support for development devices and occupancy sensors. Some apps reject uncertified accessories. This adapter does not register a native Tuya or Smart Life product.

For Google Home, use a supported Matter hub and [create a development integration](https://developers.home.google.com/matter/integration/create) with the matching test VID and PID. Pair with a project member or field-trial account. Check [Google’s pairing requirements](https://developers.home.google.com/matter/get-started) and [occupancy sensor support](https://developers.home.google.com/matter/supported-devices).

## Behavior and profiles

By default, motion and the radar’s recent-motion hold count as occupied. This infers activity from Wi-Fi changes and may miss a stationary person. Add `--motion` for raw motion only. The adapter polls every half second and needs two advancing snapshots after startup, a reboot or an outage. When data is stale, unavailable or calibrating, it marks the sensor unreachable and clears occupancy. Some apps display this as vacant. Use it for reversible actions such as lighting.

Matter stores pairing data under `~/.phantomwave/matter/` in your user profile. Keep that folder private. For a second radar use a separate ID and UDP port, for example `npm start -- http://192.168.1.26/ --id study --port 5541`. The defaults are `radar` and `5540`. Use the same ID and port after an IP change. To start over, remove the accessory in your home app, stop the old process and choose a new ID.

Run `npm test` to check the HTTP client, sample handling and a Matter server using loopback fixtures and the SDK’s network simulator. The tests do not pair with a controller.
