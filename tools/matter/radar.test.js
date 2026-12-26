import assert from "node:assert/strict";
import { mkdtemp, rm } from "node:fs/promises";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { config } from "@matter/nodejs/config";
import { detector, options, readRadar } from "./sensor.js";

const idle = { state: "idle", session: 65, uptime: 10000, accepted: 300, progress: 100, presence: false };
const recent = { ...idle, uptime: 10500, accepted: 312, presence: true };
const moving = { ...recent, uptime: 11000, accepted: 324, state: "motion" };

test("the adapter only accepts the device origin and a safe profile id", () => {
    const settings = options(["http://radar.local/", "--id", "study", "--port", "5541", "--motion"]);
    assert.equal(settings.url.href, "http://radar.local/api/status");
    assert.equal(settings.port, 5541);
    assert.equal(settings.motion, true);
    for (const bad of [[], ["http://user:pass@radar.local/"], ["http://radar.local/api/calibrate"],
        ["http://radar.local/", "--id", "../foo"], ["http://radar.local/", "--port", "0"]]) {
        assert.throws(() => options(bad));
    }
});

test("motion-only, held presence, lost signal, reboot and stale readings", () => {
    const held = detector(false), raw = detector(true);
    for (const read of [held, raw]) {
        assert.equal(read(idle), null);
        assert.equal(read(recent), read === held);
        assert.equal(read(moving), true);
        assert.equal(read(moving), null);
        assert.equal(read({ ...moving, uptime: 12000 }), null);
        assert.equal(read({ ...moving, session: 99 }), null);
        for (const sample of [null, {}, { ...moving, progress: 99 }, { ...moving, state: "no_signal" },
            { ...moving, state: "calibrating" }, { ...moving, presence: "false" }]) {
            read(idle);
            assert.equal(read(sample), null);
            assert.equal(read(moving), null);
        }
        read(idle);
        assert.equal(read({ ...recent, state: "changed", presence: false }), false);
    }
});

test("loopback HTTP reads drive a real Matter occupancy endpoint on a simulated network", async t => {
    config.defaultStoragePath = await mkdtemp(join(tmpdir(), "phantomwave-test-"));
    config.loadProcessArgv = config.loadProcessEnv = config.installNetwork = config.trapProcessSignals = false;
    const { Environment, Network, NetworkSimulator } = await import("@matter/main");
    Environment.default.set(Network, new NetworkSimulator().addHost(1));
    const { createDevice, publish, pairingInstructions } = await import("./device.js");
    const fixture = [idle, recent, moving, { ...moving, state: "calibrating" }, null];
    const server = createServer((req, res) => {
        assert.equal(req.method, "GET");
        assert.equal(req.url, "/api/status");
        const snapshot = fixture.shift();
        if (!snapshot) res.writeHead(503);
        res.end(JSON.stringify(snapshot));
    });
    await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
    t.after(() => server.close());
    const settings = options(["http://127.0.0.1:" + server.address().port]);
    const device = await createDevice(settings);
    const { node, sensor } = device;
    t.after(async () => {
        await node.close();
        await rm(config.defaultStoragePath, { recursive: true, force: true });
    });
    await node.start();
    assert.equal(node.state.commissioning.commissioned, false);
    assert.ok(pairingInstructions(node).includes("Manual setup code"));
    assert.equal(sensor.state.occupancySensing.featureMap.rfSensing, true);
    assert.equal(sensor.state.occupancySensing.featureMap.occupancyEvent, true);
    const read = detector(false);
    for (const expected of [null, true, true, null]) {
        const snapshot = await readRadar(settings.url, new AbortController().signal);
        await publish(device, read(snapshot));
        assert.equal(node.state.basicInformation.reachable, expected !== null);
        assert.equal(sensor.state.occupancySensing.occupancy.occupied, expected === true);
    }
    await assert.rejects(readRadar(settings.url, new AbortController().signal), /HTTP 503/);
});
