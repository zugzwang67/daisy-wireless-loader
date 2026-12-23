# Wiring and parts

[Overview](../README.md) · [Build and install](setup.md) · [Firmware experiments](../experiments/README.md)

## Board wiring diagram

Place both boards **component side up** with the **Seed3 USB-C port at the bottom** and the **XIAO USB-C port at the top**. The drawing shows the boards at the same relative scale. Only the pins used by the add-on are labeled.

![Color-coded wiring between the Daisy Seed3 and XIAO ESP32-S3, showing crossed UART lines, reset and install transistors, resistor bands, shared ground and the 5 V power branch](images/board-wiring.png)

[Full-resolution PNG](images/board-wiring.png) · [Editable SVG](images/board-wiring.svg) · [Signal overview](images/wireless-pedal.png) · [Editable overview](images/wireless-pedal.svg) · [Block diagram](images/overview.png)

Follow the blue and teal wires for UART, orange for reset and purple for the install request. The green wire connects the D12 pull-up to the Seed3’s digital 3.3 V supply. **A dot marks a junction.** Wires that cross without a dot stay separate. All ground symbols connect to the same ground.

The resistor colors below match the four-band parts in the drawing. Read toward the gold tolerance band (±5%).

| Value | Bands | Where to use it |
|---|---|---|
| 100 Ω | Brown, black, brown, gold | One in each UART line |
| 4.7 kΩ | Yellow, violet, red, gold | One between each control GPIO and its transistor base |
| 10 kΩ | Brown, black, orange, gold | Two base pull-downs and the D12 pull-up |

## Parts for the add-on

Use the TONE3000 DIY carrier and the **65 MB [Daisy Seed3](https://daisy.audio/products/seed3)**. The 1 MB model lacks the external SDRAM used to stage firmware and preset banks. [Back up the stock pedal](recovery.md) and [program both boards](setup.md#2-program-and-pair-the-boards) before permanently connecting the signal wires. The table covers the extra hardware for this prototype.

| Qty | Part | Use |
|---:|---|---|
| 1 | Seeed XIAO ESP32-S3 with antenna | Wi-Fi and UART bridge |
| 1 | Adafruit 4739 MPM3610 fixed 5 V buck | Separate supply for the XIAO |
| 2 | 2N3904 NPN transistors | Reset and install request |
| 2 | 100 Ω resistors | UART series resistors |
| 2 | 4.7 kΩ resistors | Transistor base drive |
| 3 | 10 kΩ resistors | Two base pull-downs and one D12 pull-up |
| 1 | 1N5817 Schottky diode | XIAO power branch |
| 2 each | 100 µF electrolytic (16 V or higher) and 100 nF ceramic (50 V) | Supply filtering |
| 1 | Two-pin header and shunt | Disconnect buck output for USB development |
| As needed | Perfboard, insulated wire and insulating standoffs | Mounting and short connections |

## Connections

Use the [XIAO ESP32-S3 pinout](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/), [Seed3 datasheet](https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed3/Daisy_Seed3_datasheet.pdf) and [carrier schematic](https://github.com/tone-3000/t3k-diy-pedal/blob/v0.0.2/hardware/pcb/schematic.pdf) for the boards in front of you. The diagram labels logical signals. The physical pin numbers in this table refer to the Seed3 main header.

| XIAO | Connection | Daisy Seed3 |
|---|---|---|
| D6 / GPIO43 TX | 100 Ω series near XIAO → | D14 / PB7 RX, pin 15 |
| D7 / GPIO44 RX | ← 100 Ω series near Daisy | D13 / PB6 TX, pin 14 |
| D0 / GPIO1 | Reset transistor | NRST debug pad, verified with a meter |
| D1 / GPIO2 | Install-request transistor | D12 / PB9, pin 13 |
| GND | Common with carrier and buck | DGND, pin 40 |

**Control stages.** Use two separate 2N3904 NPN transistors. Check the lead order for the exact part. On each, connect the XIAO GPIO through 4.7 kΩ to the base, the base through 10 kΩ to ground, and the emitter directly to ground. The collector goes to the Daisy signal. A HIGH on the XIAO pulls that signal LOW. Both outputs idle LOW.

- Reset uses the existing Daisy pull-up. Verify NRST against DGND, approximately 3.3 V idle, near 0 V while RESET is held, then high again. Remove any temporary bench pull-up.
- Install request needs one additional 10 kΩ from D12 to **Daisy 3V3_D, pin 38**. Fitting this resistor at the Daisy keeps the extra supply wire off the harness. D12 is an input to our installer. Leave the STM32 BOOT0 circuit alone.
- Four signal wires plus a shared ground reference cover the data and controls. The add-on also needs protected carrier VCC and ground. Keep the two boards’ 3.3 V outputs separate.

**Power.** The carrier keeps its original Daisy supply. Our reference branch taps protected VCC after the carrier’s input diode, at the C3 positive net. Feed that into an [Adafruit 4739 MPM3610 fixed 5 V buck](https://www.adafruit.com/product/4739). Run the buck output through a 1N5817 Schottky diode, band toward the removable jumper, then through the jumper to XIAO 5V. Leave EN open. The design calls for 100 µF and 100 nF in parallel to ground at each of two points, the buck input and the diode output before the jumper. Observe electrolytic polarity. Attach the XIAO antenna and check reception with the enclosure closed.

**Bench checks.** Power down to change wiring. Before connecting the four signal wires, leave the jumper out and USB disconnected. Check for shorts with power off. Apply 9 V to the carrier, check for about 5 V at the buck output and slightly less after the diode, then unplug 9 V. Never feed pedal 9 V directly to the XIAO. Use the jumper for normal 9 V pedal operation. Remove it before XIAO USB power. For USB programming, leave the 9 V supply disconnected. Isolate the signal wires for single-board tests. If the boards are already wired together, power **both** over USB with the jumper removed. Follow the [power sequence](setup.md#2-program-and-pair-the-boards). Keep USB access for recovery.

## Inside the prototype

The blue TONE3000 carrier holds the Daisy Seed3. The wireless add-on fits on a small perfboard between the rotary selector on the left and the footswitch on the right.

![Open pedal enclosure showing the Daisy Seed3 on the blue carrier above the wireless add-on](images/pedal-interior.png)

The XIAO sits in the center of the perfboard, with the purple 5 V regulator at the upper right and the two control transistors along the bottom edge. Several signal wires are red in this build. Use the [wiring diagram](#board-wiring-diagram) and [pin table](#connections) to identify each connection by its endpoints.

![Close-up of the XIAO ESP32-S3, 5 V regulator, reset and install-request transistors, and wiring to the Seed3](images/esp32-closeup.png)

## Before closing the enclosure

- With power disconnected, meter-check continuity to the carrier ground and confirm that the two transistor collectors are separate.
- On the powered assembly, both NRST and D12 should sit near 3.3 V at idle. If either stays low, power down and check transistor orientation and the two base pull-downs.
- Route the buck and antenna away from the audio input. Check for noise and test Wi-Fi range with the lid in place.
- Keep the USB connectors and BOOT and RESET accessible until you have verified a full installation and recovery.
