import { mkdir } from "node:fs/promises";
import { homedir } from "node:os";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { config } from "@matter/nodejs/config";
import { detector, options, readRadar } from "./sensor.js";

async function run(args) {
    const settings = options(args);
    // Configure the SDK before importing any of its runtime modules.
    config.loadProcessArgv = config.loadProcessEnv = config.loadConfigFile = false;
    config.trapProcessSignals = false;
    config.defaultStoragePath = join(homedir(), ".phantomwave", "matter");
    await mkdir(config.defaultStoragePath, { recursive: true, mode: 0o700 });
    const { createDevice, pairingInstructions, publish } = await import("./device.js");
    const device = await createDevice(settings);
    const stop = new AbortController();
    const read = detector(settings.motion);
    process.once("SIGINT", () => stop.abort());
    process.once("SIGTERM", () => stop.abort());
    try {
        await device.node.start();
        console.log("WiFi Radar started. Leave this terminal open. Press Ctrl+C to stop.");
        if (process.stdout.isTTY) console.log(pairingInstructions(device.node));
        else console.log("Run in an interactive terminal to view pairing details.");
        let online;
        while (!stop.signal.aborted) {
            const snapshot = await readRadar(settings.url, stop.signal).catch(() => null);
            if (stop.signal.aborted) break;
            const reading = read(snapshot);
            await publish(device, reading);
            if (online !== (reading !== null)) {
                online = reading !== null;
                console.log(online ? "Radar connected." : "Waiting for live, calibrated radar readings.");
            }
            await sleep(500, undefined, { signal: stop.signal }).catch(() => {});
        }
    } finally {
        await device.node.close();
    }
}

run(process.argv.slice(2)).catch(error => {
    console.error(error.message);
    process.exitCode = 1;
});
