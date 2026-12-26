import { parseArgs } from "node:util";

export function options(args) {
    const { values, positionals } = parseArgs({
        args, allowPositionals: true,
        options: {
            id: { type: "string", default: "radar" },
            port: { type: "string", default: "5540" },
            motion: { type: "boolean", default: false },
        },
    });
    const { id, motion } = values;
    const port = Number(values.port);
    if (!/^[a-z0-9][a-z0-9-]{0,19}$/.test(id)) {
        throw new Error("Use 1–20 lowercase letters, digits or hyphens for --id. Start with a letter or digit.");
    }
    if (!Number.isInteger(port) || port < 1024 || port > 65535) throw new Error("Invalid Matter port");
    const url = URL.parse(positionals[0]);
    if (positionals.length !== 1 || !url || url.protocol !== "http:" || url.username ||
        url.password || url.search || url.hash || url.pathname !== "/") {
        throw new Error("Provide the radar's local HTTP address, e.g. npm start -- http://radar.local/");
    }
    return { id, port, motion, url: new URL("/api/status", url) };
}

export async function readRadar(url, signal) {
    const response = await fetch(url, {
        redirect: "error", cache: "no-store",
        signal: AbortSignal.any([signal, AbortSignal.timeout(2000)]),
    });
    if (!response.ok) {
        await response.body?.cancel();
        throw new Error("HTTP " + response.status);
    }
    return response.json();
}

// Two advancing snapshots distinguish live data from a cached response, a
// reboot or the detector's held presence bit during a gap in Wi-Fi samples.
export function detector(motionOnly) {
    let previous;
    return sample => {
        const last = previous;
        previous = undefined;
        if (!sample || !["idle", "motion", "changed"].includes(sample.state) ||
            sample.progress !== 100 || typeof sample.presence !== "boolean" ||
            ![sample.uptime, sample.session, sample.accepted].every(n => Number.isSafeInteger(n) && n >= 0)) {
            return null;
        }
        previous = sample;
        if (!last || sample.session !== last.session || sample.uptime <= last.uptime ||
            sample.accepted === last.accepted) return null;
        return sample.state === "motion" || (!motionOnly && sample.presence);
    };
}
