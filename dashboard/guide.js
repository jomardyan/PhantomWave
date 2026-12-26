'use strict';

window.RadarGuide = [
  {
    id: 'overview', group: 'Start here', title: 'Your first motion test', route: '#overview',
    intro: 'One ESP32 listens for changes in the Wi-Fi path to your router. Reflections affect 24 frequency bands of Channel State Information (CSI).',
    sections: [
      ['Get connected', 'Start with Wi-Fi setup on a new board. Open the dashboard on the same network and let calibration finish. Demo uses simulated signals.'],
      ['Walk across the link', 'Watch Signal activity rise above the threshold as you walk between the board and router. Stop and wait for the score to fall. A lasting shift can show Scene changed after three quiet seconds.'],
      ['Read the display', 'Tap a radar sector or heatmap cell to inspect a band. Use the arrow keys to explore and Escape to clear. In light mode the radar starts at band 01 and runs clockwise. Darker colors on the rim and heatmap mean stronger activity. The newest samples appear on the right. Drag the icons in Room layout to record your setup.'],
      ['Interpret with care', 'People, pets, fans and objects can all disturb Wi-Fi. A single link cannot locate or identify them. A stationary person may go undetected.']
    ]
  },
  {
    id: 'wifi', group: 'Start here', title: 'Connect or change Wi-Fi', route: '#wifi',
    intro: 'Use a trusted 2.4 GHz network. Ask everyone in the room before sensing. The dashboard has no login.',
    sections: [
      ['Join the board', 'On your phone, join the open Lolisoft Radar-XXXX network. Stay connected without internet. Open the sign-in prompt or visit http://192.168.4.1/'],
      ['Choose a network', 'Select your router or Enter network manually. Type the password and tap Connect ESP32. Note the IP address, rejoin your home Wi-Fi and open http://radar.local/ or the board IP.'],
      ['Reopen setup', 'Choose Start setup hotspot under Wi-Fi, or hold BOOT for four seconds after startup. BOOT uses GPIO9 on C3 and C6, GPIO0 on ESP32, S2 and S3. On a configured board the hotspot times out after five minutes.'],
      ['Keep credentials private', 'Setup uses plain HTTP on an open hotspot. Use it in private or run Set up Wi-Fi.cmd on Windows via a USB-to-UART bridge on UART0. Keep the dashboard off the public internet.']
    ]
  },
  {
    id: 'calibration', group: 'Start here', title: 'Calibrate the room', route: '#overview',
    intro: 'Calibration learns the normal variation on this Wi-Fi path. A quiet baseline makes small changes easier to see.',
    sections: [
      ['Fix the endpoints', 'Position the router and board on opposite sides of the area you want to test. Leave them in place and set your phone down.'],
      ['Let the room settle', 'Press Calibrate on Overview. Stay still for at least 12 seconds. The board needs 96 usable samples. Movement and packet gaps can extend the wait.'],
      ['Check the result', 'Walk across the path, stop and watch Signal activity return toward baseline. Adjust sensitivity if needed. After moving either endpoint, recalibrate and retrain your examples.']
    ]
  },
  {
    id: 'training', group: 'Detection', title: 'Teach walks and object motion', route: '#training',
    intro: 'Train two repeatable patterns in the same room. Start when sample quality reaches 60.',
    sections: [
      ['Record a walk', 'Choose Record a walk. After three seconds, cross the sensing path once during the eight-second window. Stay still for the rest. Use Cancel recording to retry.'],
      ['Record an object', 'Repeat with Record an object. Swing a door the same way each time while keeping your body clear of the path. Get three accepted examples per group. Beyond six, new examples replace the oldest.'],
      ['Read Motion pattern', 'On Overview, similarity from 0 to 100 describes resemblance to your examples. Ambiguous movement can stay unclassified. Examples survive restart and calibration. If the access point or channel changes, restore the original link or use Clear examples and retrain both groups.']
    ]
  },
  {
    id: 'sensors', group: 'Device', title: 'Connect sensors and configure GPIO', route: '#sensors',
    intro: 'Add up to six modules alongside Wi-Fi motion sensing. A new board starts empty. Demo readings and switches are simulated.',
    sections: [
      ['Wire with power off', 'Check the pinout of your exact board. Use a common ground and 3.3 V signals. Keep 5 V away from GPIO, including pull-ups.'],
      ['Add a module', 'Choose Add module, select the model, name it and match its GPIO numbers to the wiring. Set the sample interval and choose Save module. The board remembers settings after restart.'],
      ['Share an I²C bus', 'BME280, BMP280, SHT31 and BH1750 modules share one SDA and SCL pair. Check the pull-ups and give each device a different address matching its hardware.'],
      ['Use one data pin', 'DHT11 and DHT22 need at least two seconds between samples. A DS18B20 needs separate power and one probe per pin. Check for a data pull-up to 3.3 V.'],
      ['Read inputs', 'Soil and analog inputs show raw ADC counts. Compare dry and wet samples for your own probe. PIR and digital inputs can miss short pulses between readings. Use an external pull-up or pull-down for a switch.'],
      ['Control an output', 'The switch drives a real GPIO on the live board. Use only a trusted LAN and a harmless test circuit. Outputs start off after boot. Active low means a low pin level corresponds to on.'],
      ['Inspect a chart', 'Choose a module and a measurement, then select a time range. Pause and tap the trace or use the arrow keys on the chart to inspect a reading. Choose Resume to collect fresh data.'],
      ['Keep readings', 'Keep Sensors visible to collect up to an hour in this tab. Export CSV saves all measurements for the selected module and time range, with temperatures in °C. Clear history erases all samples for this module in this tab.']
    ]
  },
  {
    id: 'system', group: 'Device', title: 'System monitor', route: '#system',
    intro: 'Check how the ESP32 is running. This page polls the device about once a second while visible. Pause holds the display and stops polling.',
    sections: [
      ['Identify your board', 'Check the chip and firmware version here before updating. ESP32-S2, C3 and C6 have one CPU trace. Standard ESP32 and S3 builds show two. Only the S3 build drives the heatmap LED.'],
      ['Compare CPU load', 'Each line shows the estimated share of time a core spends outside its idle task. The total is the average across cores. Use the chart to inspect up to 15 minutes. A gap over six seconds starts a new measurement window.'],
      ['Read task activity', 'The busiest FreeRTOS tasks are ranked against one full core. Timing is approximate. Idle and short-lived tasks can be absent, so the list may not add up to the total.'],
      ['Check memory and storage', 'Minimum free is the low point for internal heap since boot. The largest block is the biggest single allocation available. The app partition is only part of the configured flash. NVS counts storage entries.'],
      ['Save a report', 'Temperature comes from the chip when supported. Switch between °C and °F on screen. Download report saves the most recent snapshot and up to 15 minutes of samples as JSON. Temperatures in the file use °C.']
    ]
  },
  {
    id: 'settings', group: 'Detection', title: 'Sensitivity and diagnostics', route: '#settings',
    intro: 'Check Signal diagnostics before tuning. A weak sample stream can hide movement.',
    sections: [
      ['Sample quality', 'The 0–100 score reflects sample rate, gaps and calibration noise. Below 50 or with gaps over 300 ms, check the link. Some samples are intentionally skipped to limit the rate.'],
      ['Sensitivity', 'Start at 65 on the 1–100 scale. Raise it for missed walks or lower it for false triggers. Change one setting at a time and repeat the same walk.'],
      ['Presence hold', 'Keep the recent-motion indication for 5–120 seconds. The default is 30 seconds. This timer cannot confirm occupancy. Choose Save changes to apply, or Use defaults and save to restore.']
    ]
  },
  {
    id: 'led', group: 'Detection', title: 'Read the Heatmap LED', route: '#settings',
    intro: 'A compatible ESP32-S3 RGB LED shows the smoothed average of the six most active bands.',
    sections: [
      ['Watch the colors', 'Blue, teal, green, amber and red indicate increasing activity. A purple pulse means calibration. Dim pulsing amber means missing samples. Gesture flashes and game colors temporarily take priority.'],
      ['Check your board', 'In Settings, start with GPIO48 and 25% brightness. Some boards use GPIO38. Choose Save LED, then Test RGB. Look for red, green and blue for 1.5 seconds each. At 0% normal output is off and the test still works.']
    ]
  },
  {
    id: 'events', group: 'Detection', title: 'Read and export the Event log', route: '#events',
    intro: 'A motion start and its stop describe one episode. Check its duration and peak together.',
    sections: [
      ['Review changes', 'Compare motion episodes, time in motion and scene changes since boot. A gap or calibration can interrupt a measurement.'],
      ['Keep a record', 'The board holds 24 transitions in memory. The browser caches up to 500 observed events. Filter the list, then choose Export CSV. Times use the browser clock and export in UTC.']
    ]
  },
  {
    id: 'lab', group: 'Lab', title: 'Explore the Lab', route: '#lab',
    intro: 'Choose a tile to open a tool. Switch tools with the selector or return to All tools.',
    sections: [
      ['During capture', 'Keep the page visible and the phone still. For repeatable results, keep the same board placement, access point, channel and sensitivity.'],
      ['Where work lives', 'Takes, prints, profiles, maps and personal bests stay in this browser for this dashboard address and link. Demo is separate. The board stores learned gestures and environmental examples in flash.']
    ]
  },
  {
    id: 'replay', group: 'Lab', title: 'Ghost Replay', route: '#lab/replay',
    intro: 'Freeze recent activity and compare two passes through the room. Live sensing and the LED continue.',
    sections: [
      ['Inspect a moment', 'Choose 10, 30 or 60 seconds and press Capture latest. Tap the trace or drag the slider. Replay at 0.25× to 2× speed.'],
      ['Compare takes', 'Save take keeps up to six recordings in this browser. Use Open to review one or Overlay to line it up with the current trace. Violet shows the saved take. The 3D view follows mint.']
    ]
  },
  {
    id: 'sculpture', group: 'Lab', title: 'Wi-Fi Sculpture', route: '#lab/sculpture',
    intro: 'Explore up to a minute of activity across 24 bands in 3D. Try Neon ocean or Frequency waterfall.',
    sections: [
      ['Move the view', 'Drag or use arrow keys to rotate. Pinch or use Zoom. Choose Orbit for a moving view, Freeze to inspect it or Reset to recenter.'],
      ['Go hands-free', 'Enable Control with trained gestures. Slot 1 cycles styles, slot 2 toggles Orbit and slot 3 freezes or resumes the display. Replay ignores gestures.']
    ]
  },
  {
    id: 'dna', group: 'Lab', title: 'Motion DNA', route: '#lab/dna',
    intro: 'Each of the 24 spokes shows the mean change in one band during a completed movement.',
    sections: [
      ['Build a library', 'Walk once and wait for motion to end without interruption. Select the event, choose Save print and name it. Keep up to 24 prints per link here.'],
      ['Look for resemblance', 'Choose a print in My library for a violet overlay. Similarity uses duration, peak, pulse count and band shape. Prints are independent of Training and cannot identify people. Use Remove to delete one.']
    ]
  },
  {
    id: 'gestures', group: 'Lab', title: 'Gesture control', route: '#lab/gestures',
    intro: 'Teach up to three short actions. Aim for sample quality of 60 or higher and at least 10 samples per second.',
    sections: [
      ['Name a slot', 'Use 1–20 letters A to Z, digits, spaces, hyphens or underscores. Pick distinct movements, such as a double wave and a single sweep.'],
      ['Teach the action', 'Press Record. After three seconds, perform the action in under three seconds and let the eight-second window finish quietly. Repeat for three accepted examples. Record again replaces the oldest.'],
      ['Test it', 'Repeat the gesture and watch for a match or LED flash. Try it in Wi-Fi Sculpture. Use Clear to retrain or rename a slot.']
    ]
  },
  {
    id: 'memory', group: 'Lab', title: 'Room memory', route: '#lab/memory',
    intro: 'Compare settled room states, such as a door open and closed. Keep people and devices in the same positions.',
    sections: [
      ['Save a reference', 'Name the Room state and press Save profile. Stay still for four seconds. Changes restart the quiet interval. After 30 seconds, try again. Save up to eight profiles per link.'],
      ['Compare the bands', 'Lower offset means a closer match across 24 bands. Tap a row to compare it, then tap again for automatic selection. Similar profiles and Unfamiliar pattern both indicate uncertainty. Tap × twice to remove a profile.']
    ]
  },
  {
    id: 'mapping', group: 'Lab', title: 'Sensitivity map', route: '#lab/mapping',
    intro: 'Assign real spots to a grid of 2–5 rows and 2–6 columns. The board measures the response at the spot you select.',
    sections: [
      ['Survey a cell', 'Name the room and select a tile. Press Measure for that cell. Get in place in three seconds, stand still for two, then step in place for four.'],
      ['Compare coverage', 'Choose Next cell. Repeat the same steps facing the same way. Compare the 0–100 response above baseline and retest weak cells. Keep sensitivity fixed. Use Reset survey to resize or restart after moving the board.']
    ]
  },
  {
    id: 'stealth', group: 'Lab', title: 'Stealth challenge', route: '#lab/stealth',
    intro: 'Pick a short, clear route and try to cross with as little disturbance as possible. You judge whether you finish the route.',
    sections: [
      ['Play a round', 'Pick Easy, Standard or Expert and press Start round. Prepare for five seconds, then move during the 20-second round. Use Stop round to cancel.'],
      ['Follow the LED', 'Green is below the limit. Yellow warns you to slow down. Sustained activity above the limit turns red and ends the round with zero points. Low activity and a low peak earn up to 1,000 points.']
    ]
  },
  {
    id: 'noise', group: 'Lab', title: 'Environmental learning', route: '#lab/noise',
    intro: 'Teach up to three recurring disturbances such as a fan moving a curtain. Keep other movement out of the recording.',
    sections: [
      ['Record a disturbance', 'Wait for quality of 60 and 10 samples per second. Press Record. After three seconds, sustain the disturbance above threshold for at least four of the eight seconds. Collect three accepted examples.'],
      ['Check for missed walks', 'Walk through the room while the source runs. Raw motion stays in the Event log. Filtered alerts can lag by four seconds. Unclear matches pass through. Use Clear if useful alerts disappear.']
    ]
  },
  {
    id: 'micro', group: 'Lab', title: 'Micro-motion', route: '#lab/micro',
    intro: 'Explore slow rhythms in the Wi-Fi signal. Keep the room still and this page visible with quality of at least 60 and eight samples per second.',
    sections: [
      ['Collect a trace', 'Choose a 15, 30 or 60 second Window. The spectrum appears after six continuous seconds. Gaps reset the trace. Use Start over after large movements.'],
      ['Read a peak', 'A steady peak needs 12 seconds, three cycles and agreement between both halves. The shaded 0.10–0.50 Hz range includes breathing-like rhythms. Fans and other motion can look similar. Never use this to check breathing, health or occupancy.']
    ]
  },
  {
    id: 'painting', group: 'Lab', title: 'Light painting', route: '#lab/painting',
    intro: 'Turn Wi-Fi activity into a print. Try one slow sweep followed by two short movements.',
    sections: [
      ['Gather color', 'Choose Use recent for up to a minute of activity or Record 20s to start fresh. You can finish early once you have at least three snapshots.'],
      ['Save the result', 'Try Orbit bloom, Silk current or Afterglow with four palettes. Choose Download PNG for a local 3840 × 2560 image before replacing the capture or refreshing.']
    ]
  },
  {
    id: 'troubleshooting', group: 'Support', title: 'Troubleshoot the signal', route: '#settings',
    intro: 'Check power and Wi-Fi first. If radar.local fails, open the board IP from a device on the same network.',
    sections: [
      ['No CSI signal', 'Open Signal diagnostics. Gaps over 1.2 seconds or fewer than four samples per second can mean lost signal. Check that the router answers ping and keep the board within range. The experimental ESP32-C6 build needs 802.11n replies on a 20 MHz channel. Let calibration finish on recovery.'],
      ['Recording disabled', 'End any game or recording. Wait for quality to reach 60. If the access point or channel changed, restore it or clear the affected examples and retrain. Clear both libraries removes gestures and environmental examples together.']
    ]
  },
  {
    id: 'integrations', group: 'Support', title: 'Local API and MQTT', route: '#settings',
    intro: 'Use the board address on a trusted LAN. No cloud account is required.',
    sections: [
      ['Read telemetry', 'Request GET /api/status, /api/history, /api/system or /api/sensors. For CPU load, request two system readings about one second apart. Connect a WebSocket to /ws for about four motion updates per second.'],
      ['Enable MQTT', 'MQTT is off in the standard build. Copy firmware/src/secrets.example.h to secrets.h beside it, set a local broker and rebuild following docs/MQTT.md. Keep credentials private. Home Assistant can discover nine entities.'],
      ['Choose a trigger', 'Use motion for raw activity or alert for filtered motion. The topic filter lolisoft/+/gesture receives a non-retained digit 1, 2 or 3. Use gestures only for reversible actions.']
    ]
  }
];
