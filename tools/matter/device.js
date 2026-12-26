import { ServerNode, Logger, LogLevel } from "@matter/main";
import { OccupancySensorDevice } from "@matter/main/devices/occupancy-sensor";
import { OccupancySensingServer } from "@matter/main/behaviors/occupancy-sensing";
import { OccupancySensing } from "@matter/main/clusters/occupancy-sensing";
import { QrCode } from "@matter/types";

// The SDK's default NOTICE log includes credentials and a QR generator URL.
// Only the interactive CLI below renders the code, entirely on this machine.
Logger.level = LogLevel.WARN;

const Radar = OccupancySensorDevice.with(OccupancySensingServer.with("RfSensing", "OccupancyEvent"));

export async function createDevice({ id, port }) {
    const name = id === "radar" ? "WiFi Radar" : "WiFi Radar " + id;
    const node = await ServerNode.create({
        id: "phantomwave-" + id,
        network: { port },
        productDescription: { name, deviceType: Radar.deviceType },
        basicInformation: {
            vendorName: "Lolisoft", vendorId: 0xfff1, productId: 0x8000,
            productName: "WiFi Radar", nodeLabel: name, reachable: false,
            hardwareVersion: 1, softwareVersion: 1, softwareVersionString: "1.0.0",
        },
    });
    try {
        const sensor = await node.add(Radar, {
            id: "occupancy",
            occupancySensing: {
                occupancy: { occupied: false },
                // Matter 1.4.2 §2.7.2 maps RF-only sensors to PIR for these two
                // legacy attributes. The feature map above specifies Wi-Fi RF.
                occupancySensorType: OccupancySensing.OccupancySensorType.Pir,
                occupancySensorTypeBitmap: { pir: true },
            },
        });
        return { node, sensor };
    } catch (error) {
        await node.close();
        throw error;
    }
}

export async function publish({ node, sensor }, reading) {
    const reachable = reading !== null;
    const occupied = reading === true;
    if (!reachable && node.state.basicInformation.reachable) {
        await node.set({ basicInformation: { reachable: false } });
    }
    if (sensor.state.occupancySensing.occupancy.occupied !== occupied) {
        await sensor.set({ occupancySensing: { occupancy: { occupied } } });
    }
    if (reachable && !node.state.basicInformation.reachable) {
        await node.set({ basicInformation: { reachable: true } });
    }
}

export function pairingInstructions(node) {
    if (node.state.commissioning.commissioned) return "This profile is already paired.";
    const { qrPairingCode, manualPairingCode } = node.state.commissioning.pairingCodes;
    return "Add a Matter accessory in your home app. Keep both codes private.\n" +
        QrCode.get(qrPairingCode) + "\nManual setup code " + manualPairingCode;
}
