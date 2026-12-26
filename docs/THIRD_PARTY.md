# Third-party notices

These notices cover the dashboard assets, firmware dependencies and runtime libraries used to build Lolisoft WiFi Radar for ESP32, ESP32-S2, ESP32-S3, ESP32-C3 and ESP32-C6. License names in this document apply to the individual components listed.

## Dashboard

The bundled DM Sans font is copyright 2014 The DM Sans Project Authors. See the [SIL Open Font License 1.1 and copyright notice](../dashboard/FONT-LICENSE.txt). The dashboard packer also includes that notice in the embedded stylesheet.

## ESP-IDF and components

The optional Apple Home profiles use [Espressif's HomeKit SDK](https://github.com/espressif/esp-homekit-sdk/tree/7aba0cf7804daf427142bc9be2f8285dc8f6491a). The smart home package includes the SDK notice for Espressif products and the notices for mu_srp, hkdf-sha, libsodium, jsmn, json_generator and json_parser under `docs/licenses`. The optional Matter companion installs [matter.js](https://github.com/matter-js/matter.js) and its dependencies using the included npm lockfile. Their licenses accompany the installed packages.

The firmware uses [ESP-IDF v5.5](https://github.com/espressif/esp-idf/tree/v5.5) from Espressif Systems. SDK paths below are relative to that source tree, including its submodules. The [mDNS component v1.8.2](https://github.com/espressif/esp-protocols/tree/e9d7350219dfb5e39eb56e5ef60c094190888c55/components/mdns) comes from Espressif's component registry.

| Component | License and notices | Original file in the SDK or named component |
| --- | --- | --- |
| ESP-IDF, Wi-Fi, PHY, radio coexistence and mDNS | [Apache License 2.0](licenses/Apache-2.0.txt) | `LICENSE`, `components/esp_wifi/lib/LICENSE`, `components/esp_phy/lib/LICENSE`, `components/esp_coex/lib/LICENSE` and `espressif__mdns/LICENSE` have identical contents |
| FreeRTOS kernel and Xtensa port | [MIT license](licenses/FreeRTOS.txt) and [Amazon and Cadence notices](licenses/FreeRTOS-Xtensa.txt) | `components/freertos/FreeRTOS-Kernel/LICENSE.md` and the opening notice in `portable/xtensa/port.c` under that directory |
| FreeRTOS RISC-V port | [Amazon and Espressif notices](licenses/FreeRTOS-RISCV.txt) for the MIT-licensed C source and header and the [Apache-2.0](licenses/Apache-2.0.txt) assembly source | Opening notices in `port.c`, `include/freertos/portmacro.h` and `portasm.S` under `components/freertos/FreeRTOS-Kernel/portable/riscv` |
| Xtensa interrupt support | [Cadence MIT notice](licenses/Xtensa.txt) | Opening notice in `components/xtensa/xtensa_intr.c` |
| TLSF memory allocator | [Matthew Conte BSD notice](licenses/TLSF.txt) | `components/heap/tlsf/tlsf.c` identifies BSD-3-Clause. The full notice comes from the opening comment of [the upstream tlsf.h](https://github.com/espressif/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.h) before the switch to SPDX headers |
| Undefined behavior sanitizer support | [Linaro and Espressif notice](licenses/UBSan.txt) | Opening notice in `components/esp_system/ubsan.c` |
| HTTP parser | [License and credits](licenses/http-parser.txt) | `components/http_parser/LICENSE.txt` |
| cJSON | [MIT license and copyright](licenses/cJSON.txt) | `components/json/cJSON/LICENSE` |
| lwIP | [BSD license](licenses/lwIP.txt) and [source notices](licenses/lwIP-notices.txt) | `components/lwip/lwip/COPYING` and the named source files under `components/lwip` |
| wpa_supplicant and hostapd | [BSD terms](licenses/wpa-supplicant-BSD.txt), [licensing history](licenses/wpa-supplicant.txt) and [source notices](licenses/wpa-supplicant-notices.txt) | `components/wpa_supplicant/README`, `COPYING` and the named source files in that component |
| Mbed TLS | [Upstream dual-license text](licenses/Mbed-TLS.txt) | `components/mbedtls/mbedtls/LICENSE` |
| ESP-MQTT, optional broker support | [Apache License 2.0](licenses/ESP-MQTT.txt) | `components/mqtt/esp-mqtt/LICENSE` |
| Newlib in ESP-IDF | [Newlib notices](licenses/ESP-IDF-newlib.txt) | `components/newlib/COPYING.NEWLIB` |

The lwIP and wpa_supplicant source notice files group matching comment blocks under their original SDK paths.

## Xtensa and RISC-V toolchain runtimes

ESP32, ESP32-S2 and ESP32-S3 use Espressif’s `xtensa-esp-elf` toolchain. ESP32-C3 and ESP32-C6 use `riscv32-esp-elf`. The following files are identical in both toolchains’ `share/licenses` directories. The SDK provides a separate version of the Newlib notices, included above.

| Runtime | License and notices | Original files |
| --- | --- | --- |
| GCC runtime | [GCC Runtime Library Exception](licenses/GCC-runtime-exception.txt) and [GNU GPL version 3](licenses/GPL-3.0.txt) | `gcc/COPYING.RUNTIME` and `gcc/COPYING3` |
| Newlib in the toolchain | [Newlib notices](licenses/toolchain-newlib.txt) | `newlib/COPYING.NEWLIB` |
