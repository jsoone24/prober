# Holybro X500 V2 / Pixhawk 6C Bluejay and Bidirectional DShot Guide

This guide documents a complete, tested workflow for replacing the stock
BLHeli_S firmware on four individual ESCs with Bluejay, then using
bidirectional DShot on PX4 to obtain per-motor RPM without adding telemetry
wires.

It also records the failure modes encountered on a Pixhawk 6C, the exact
ArduPilot passthrough configuration that worked, how to distinguish BLHeli_S
from Bluejay correctly, how PX4 converts eRPM to mechanical RPM, and how to
diagnose a SiK telemetry baud mismatch.

The tested configuration was:

- Airframe: Holybro X500 V2
- Flight controller: Pixhawk 6C with PX4IO
- ESCs: four individual FLYCOLOR BLHeli_S ESCs
- ESC MCU marking: `BB21` (Silicon Labs EFM8BB21 family)
- 4-way signature: `0xE8B2`
- Original ESC identity: BLHeli_S `v16.6`, layout `33`, target `#A_H_30#`
- Installed firmware: Bluejay `v0.21.0`, layout `208`, target `#A_H_30#`
- Bluejay PWM frequency: `48 kHz`
- Motor: Holybro 2216 920 KV, 12N14P, therefore 14 rotor poles
- Temporary FC firmware: ArduCopter 4.6.1
- Final FC firmware: PX4, tested against the v1.17-era parameter and driver layout
- prober build: `v1.1.4-ardupilot.1`

Do not reuse `A_H_30` merely because an ESC has an EFM8BB21 MCU. The MCU
signature identifies the chip family, not the ESC pin layout. Confirm the
target string for the actual ESC before writing firmware.

## 1. What this workflow solves

There are two different ESC telemetry mechanisms that are easy to confuse:

1. DShot telemetry uses a separate ESC telemetry output wire connected to a
   flight-controller UART.
2. Bidirectional DShot returns eRPM on the existing motor signal wire after
   every DShot command.

The tested individual ESCs expose only power, ground, motor signal, and signal
ground in the assembled vehicle. Adding conventional DShot telemetry would
require opening the ESC and soldering to an unpopulated telemetry pad.
Bidirectional DShot avoids that extra wire, but stock BLHeli_S does not support
it. Bluejay or another compatible ESC firmware is therefore required.

Changing PX4 or ArduPilot does not update the ESC firmware. The FC firmware and
the firmware inside each ESC MCU are independent.

## 2. Why the motor signals must use AUX outputs

Pixhawk 6C MAIN outputs pass through the PX4IO coprocessor. In this setup they
cannot provide the FMU-side DShot and bidirectional DShot path required here.
The four ESC signal and signal-ground pairs were therefore moved from MAIN to
AUX1 through AUX4, which are FMU-direct outputs.

The Holybro PWM EXT breakout used in the tested vehicle only forwards PWM/DShot
signal pins. It does not add a telemetry path.

The four ESC power leads remain connected to the power distribution board.
The FC USB cable does not power the ESCs, so the flight battery must be
connected whenever probing or flashing the ESCs.

Motor-output ordering is a separate concern from flashing. One tested vehicle
was physically wired as:

| FMU output | Physical motor function |
| --- | --- |
| AUX1 / output 9 | Motor 2 |
| AUX2 / output 10 | Motor 1 |
| AUX3 / output 11 | Motor 4 |
| AUX4 / output 12 | Motor 3 |

Another vehicle used the simple Motor 1, 2, 3, 4 order. Record the actual
wiring and reproduce that mapping in the final PX4 actuator configuration.
Do not infer the flight motor order from the prober ESC indices.

## 3. Safety and preparation

Before changing any firmware:

1. Remove all propellers.
2. Keep the vehicle disarmed.
3. Back up the complete PX4 parameter set.
4. Record the PX4 actuator function assigned to every physical AUX output.
5. Confirm that all four thin signal-ground wires are connected.
6. Close QGroundControl, esc-configurator, MAVProxy, and every other program
   that might hold the serial port.
7. Check port ownership before every session:

   ```sh
   fuser -v /dev/ttyACM0
   ```

8. Connect the flight battery only after the propellers have been removed.
9. Do not disconnect USB or battery while a flash erase, write, or verify step
   is running.

Back up PX4 parameters before installing ArduPilot. Reinstalling PX4 later does
not restore the previous PX4 parameter set automatically.

## 4. Why ArduPilot is used temporarily

PX4 does not expose the BLHeli 4-way passthrough protocol needed by prober or
esc-configurator. ArduPilot implements it in `AP_BLHeli`, so Pixhawk 6C can be
used as the USB-to-ESC programmer without buying another flight controller.

The sequence is:

```text
PX4 parameter backup
        |
        v
Temporary ArduCopter installation
        |
        v
AP_BLHeli 4-way passthrough over USB
        |
        v
Bluejay written into each ESC
        |
        v
PX4 reinstallation and actuator/BDShot setup
```

Bluejay remains installed in the ESCs when the FC is changed back to PX4.

## 5. ArduPilot parameters for AUX1 through AUX4

Install ArduCopter and set the following parameters. The standard mapping
below assumes AUX1 through AUX4 correspond to Motor 1 through Motor 4. Change
the four function values if the physical motor ordering differs.

| Parameter | Value | Purpose |
| --- | ---: | --- |
| `FRAME_CLASS` | `1` | Enables the quadcopter motor backend |
| `FRAME_TYPE` | `1` | X-frame geometry |
| `SERVO1_FUNCTION` | `0` | Releases MAIN1 |
| `SERVO2_FUNCTION` | `0` | Releases MAIN2 |
| `SERVO3_FUNCTION` | `0` | Releases MAIN3 |
| `SERVO4_FUNCTION` | `0` | Releases MAIN4 |
| `SERVO9_FUNCTION` | `33` | AUX1 = Motor 1 |
| `SERVO10_FUNCTION` | `34` | AUX2 = Motor 2 |
| `SERVO11_FUNCTION` | `35` | AUX3 = Motor 3 |
| `SERVO12_FUNCTION` | `36` | AUX4 = Motor 4 |
| `SERVO_BLH_AUTO` | `1` | Auto-enable BLHeli passthrough for motors |
| `SERVO_BLH_MASK` | `3840` | Explicitly selects outputs 9 through 12 |
| `SERVO_BLH_DEBUG` | `1` | Enables useful passthrough diagnostics |
| `SERVO_BLH_OTYPE` | `5` | DShot300 override for the selected outputs |
| `MOT_PWM_TYPE` | `5` | DShot300 for the multicopter motor group |
| `SERVO_DSHOT_ESC` | `2` | BLHeli_S/Bluejay ESC type |
| `SERVO_BLH_POLES` | `14` | 14-pole motor RPM conversion in ArduPilot |

`SERVO_BLH_MASK=3840` is `0x0F00`, which selects channels 9, 10, 11, and 12.
Reboot ArduPilot after setting these values because the output masks and output
protocol require startup initialization.

The official ArduPilot `Holybro-X500v2-bdshot.param` preset also uses:

```text
SERVO_BLH_AUTO   1
SERVO_BLH_MASK   3840
SERVO_BLH_OTYPE  5
SERVO_DSHOT_ESC  2
```

### Why FRAME_CLASS matters

`FRAME_CLASS=0` leaves the multicopter frame undefined. ArduPilot then has no
initialized motor set, and BLHeli passthrough can fail while trying to prepare
the serial output timer. The visible symptoms are:

```text
MSP SET_PASSTHROUGH command 245
response command 15 / ACK_D_GENERAL_ERROR (0x0F)
```

The error is not a prober timing error and is not fixed by connecting the
battery. In the tested setup, changing `FRAME_CLASS` from `0` to `1` and
rebooting changed the result to:

```text
Passthrough OK. ESC count reported: 4
```

### Why DShot300 is used instead of DShot600

The initial diagnosis used DShot600 (`MOT_PWM_TYPE=6`). The passthrough failure
was ultimately caused by `FRAME_CLASS=0`, not by DShot600. The final setup uses
DShot300 because it matches ArduPilot's X500 V2 preset through
`SERVO_BLH_OTYPE=5` and provides more timing margin on long individual-ESC
wiring.

The selected DShot rate does not become the BLHeli 4-way serial baud. It
configures the motor output hardware; the 4-way programming protocol is a
separate transaction layer.

## 6. Selecting the correct ArduPilot USB port

ArduPilot on Pixhawk 6C can expose two USB ACM interfaces. Use stable by-id
paths when available:

```sh
ls -l /dev/serial/by-id/
```

In the tested setup, the `if00` console interface was the prober passthrough
port. The other interface carried MAVLink parameter traffic. Device numbers
such as `/dev/ttyACM0` can change after every reboot, so prefer the by-id path.

If a port is busy, identify the owner rather than killing processes blindly:

```sh
fuser -v /dev/ttyACM0 /dev/ttyACM1
```

## 7. Obtain and verify prober

The tested Linux release is available from the fork's release page:

- [v1.1.4-ardupilot.1 release](https://github.com/jsoone24/prober/releases/tag/v1.1.4-ardupilot.1)

Verify the archive before extracting it:

```sh
sha256sum prober-1.1.4-ardupilot.1-linux-x86_64.tar.gz
```

Expected SHA-256:

```text
48a7e1c8797f0e42a1c0452938f78484dd6725fb570cc6a989f793d09ee13271
```

The release includes the CLI binary and bundled Bluejay firmware.

## 8. Probe all four ESCs without writing

Set `PORT` to the ArduPilot console by-id path, then run:

```sh
PORT=/dev/serial/by-id/usb-Holybro_Pixhawk6C_YOUR_SERIAL-if00

./prober \
  --port "$PORT" \
  --probe-escs \
  --trace \
  --safe \
  --mapping strict-0-based \
  --probe-tries 12 \
  --probe-sleep 0.25 \
  --settle-ms 500
```

Replace `YOUR_SERIAL` with the identifier shown by
`ls -l /dev/serial/by-id/`. The tested outputs were:

```text
Passthrough OK. ESC count reported: 4
4-way: Protocol v107, Interface v200.5, Name='ARDU'
warm-up: val=0 ok (sig=0xE8B2)
warm-up: val=1 ok (sig=0xE8B2)
warm-up: val=2 ok (sig=0xE8B2)
warm-up: val=3 ok (sig=0xE8B2)
probe: esc=1 val=0 ok=yes sig=0xE8B2
probe: esc=2 val=1 ok=yes sig=0xE8B2
probe: esc=3 val=2 ok=yes sig=0xE8B2
probe: esc=4 val=3 ok=yes sig=0xE8B2
```

One early probe intermittently found only two ESCs. Repeating with the longer
settle and retry settings above found all four immediately. Do not diagnose a
loose wire from a single failed probe if the same channel previously answered.
If failures persist across sessions, power-cycle the ESC battery, reseat the
signal connector, and probe again before flashing.

## 9. Distinguish stock BLHeli_S from Bluejay

The stock ESC settings page contained:

```text
firmware revision 16.6
layout revision 33
target #A_H_30#
MCU signature 0xE8B2
```

This is BLHeli_S, not Bluejay. Old prober builds could parse the shared EEPROM
offsets and incorrectly label it as `Bluejay v16.6`. Current builds reject it
with an error such as:

```text
layout 33 is not a Bluejay layout
```

That rejection is expected and protects the BLHeli_S settings page from being
mistaken for a compatible Bluejay page. Bluejay 0.21 uses layout 208 in this
configuration.

`--hex auto` requires a valid Bluejay identity. It cannot safely determine an
ESC pin-layout target from the MCU signature alone when replacing BLHeli_S.
For the first Bluejay installation, use an explicit HEX whose target has been
confirmed from the ESC identity, vendor information, or a trusted BLHeli tool.

For the tested ESC, the confirmed file is:

```text
tools/bluejay_firmware/v0.21.0/A_H_30_48_v0.21.0.hex
```

Do not substitute `A_H_30` on another ESC solely because it also reports
`0xE8B2`.

## 10. Dry-run one ESC

Replacing BLHeli_S must use fresh Bluejay defaults:

```sh
HEX=tools/bluejay_firmware/v0.21.0/A_H_30_48_v0.21.0.hex

./prober \
  --port "$PORT" \
  --hex "$HEX" \
  --index 1 \
  --dry-run \
  --verify full \
  --settings erase \
  --safe \
  --mapping strict-0-based \
  --probe-tries 12 \
  --probe-sleep 0.25 \
  --settle-ms 500 \
  --assume-sig 0xE8B2
```

Expected key lines:

```text
MCU sig=0xE8B2 page=512B app=[0x0000..0x1C00)
DRY RUN: would erase 11 pages and program 4678 bytes
```

`--assume-sig` confirms only the MCU signature. It does not confirm the ESC
target layout. The explicit HEX path is still the important hardware choice.

## 11. Flash and verify one ESC first

Remove `--dry-run` and leave full verification enabled:

```sh
./prober \
  --port "$PORT" \
  --hex "$HEX" \
  --index 1 \
  --verify full \
  --settings erase \
  --safe \
  --mapping strict-0-based \
  --probe-tries 12 \
  --probe-sleep 0.25 \
  --settle-ms 500 \
  --assume-sig 0xE8B2
```

Do not proceed to the other ESCs unless all of the following appear:

```text
Settings readback: v0.21 FREQ=48kHz
Settings expected (HEX defaults): v0.21 FREQ=48kHz
Settings actual: v0.21 FREQ=48kHz
Verify OK
```

The following warning is expected for this EFM8BB21 image:

```text
HEX contains data outside app range ... bytes at/above 0x1C00 are ignored
```

prober programs the application range and handles the settings page
separately. The settings readback and full verify are the decisive checks.

Read ESC1 again after flashing:

```sh
./prober \
  --port "$PORT" \
  --read \
  --index 1 \
  --safe \
  --mapping strict-0-based \
  --probe-tries 12 \
  --probe-sleep 0.25 \
  --settle-ms 500
```

Expected identity:

```text
Bluejay v0.21 (layout 208), Target=#A_H_30#, PWM=48kHz
Motor direction: Normal
```

## 12. Flash ESC2 through ESC4

After ESC1 passes a separate readback, repeat the verified command with
`--index 2`, `--index 3`, and `--index 4`. Flashing individually makes the
first failure unambiguous and avoids rewriting the already verified ESC1.

Run a final all-ESC read:

```sh
./prober \
  --port "$PORT" \
  --read \
  --all \
  --safe \
  --mapping strict-0-based \
  --probe-tries 12 \
  --probe-sleep 0.25 \
  --settle-ms 500 \
  --read-rounds 3 \
  --read-round-sleep-ms 250
```

All four tested ESCs reported:

```text
Bluejay v0.21
layout 208
Target #A_H_30#
PWM 48kHz
MCU signature 0xE8B2
Motor direction Normal
```

### Settings-mode rules

- Use `--settings erase` when replacing BLHeli_S with Bluejay.
- Use `--settings migrate` only for a compatible Bluejay-to-Bluejay upgrade.
- Use `--settings preserve` only when the firmware identity and settings layout
  are known to be compatible.

Current prober builds refuse unsafe preservation or migration instead of
silently copying a BLHeli_S layout 33 page into a Bluejay layout 208 image.

## 13. Restore PX4 and enable bidirectional DShot

After all four ESCs verify:

1. Disconnect the flight battery.
2. Reinstall PX4 on the Pixhawk 6C.
3. Reboot PX4.
4. Restore the required PX4 vehicle and sensor configuration.
5. In Actuators, assign the four physical AUX outputs to the correct motors.
6. Select DShot300 for AUX1 through AUX4.
7. Set the following parameters and reboot:

   ```text
   DSHOT_BIDIR_EN = 1
   DSHOT_TEL_CFG  = 0
   MOT_POLE_COUNT = 14
   ```

`DSHOT_TEL_CFG=0` is correct when using only bidirectional DShot on the motor
signal wire. It disables the separate UART DShot telemetry path; it does not
disable bidirectional DShot RPM feedback.

Do not enable `DSHOT_BIDIR_EN` while the ESCs still run stock BLHeli_S. In the
tested vehicle that caused stepper-like, discontinuous motor motion with almost
no response to throttle changes. Setting `DSHOT_BIDIR_EN=0` made the motors run
normally again. After Bluejay was installed, bidirectional DShot operated
normally.

## 14. Verify bidirectional DShot on PX4

With propellers still removed, use the PX4 shell:

```text
dshot status
```

Expected indicators include:

```text
Bidirectional DShot enabled
bdshot rpm: ... events
failed nibble 0
failed CRC 0
```

When motors are stopped, increasing `invalid/zero` counters are expected
because zero RPM samples are not usable rotating-speed values. The meaningful
test is to run each motor at low power using the actuator test and observe
non-zero RPM while CRC and nibble errors remain low.

## 15. eRPM, motor poles, and real RPM

The ESC estimates electrical speed from commutation timing. Electrical RPM is
related to mechanical shaft RPM by the number of rotor pole pairs:

```text
mechanical RPM = electrical RPM / pole pairs
pole pairs      = rotor magnetic poles / 2
```

The Holybro 2216 920 KV motor is specified as 12N14P:

- 12N means 12 stator slots. It is not used for RPM conversion.
- 14P means 14 rotor magnetic poles, or 7 pole pairs.

Therefore PX4 must use:

```text
MOT_POLE_COUNT = 14
```

PX4 converts the bidirectional DShot eRPM value using the configured pole
count before publishing `esc_rpm`. With 14 poles, the electrical speed is
divided by 7. The motor's 920 KV rating is not a pole-count calibration value;
it only describes approximate unloaded speed per volt.

The resulting value is an ESC-derived measurement of actual motor shaft speed,
not a throttle-based virtual estimate. It still has the quantization and
accuracy limits of commutation-based ESC telemetry and is not equivalent to an
external optical tachometer.

## 16. ULog topic and sample rate

PX4 publishes per-motor RPM in the `esc_status` uORB/ULog topic. The field is:

```text
esc_status.esc[i].esc_rpm
```

Use `esc[i].actuator_function` to associate an array entry with a motor
function. Do not assume that array index and physical motor number are always
the same after output rewiring.

The value is in mechanical RPM after `MOT_POLE_COUNT` conversion. The uORB
topic is `esc_status`; `esc_rpm` is a field inside each per-ESC report, not a
separate top-level ULog topic.

`SDLOG_PROFILE` is a bitmask. Bit 4 enables the High rate profile, so Default
plus High rate is normally `1 + 16 = 17`. In the examined PX4 logger source,
the default profile already subscribes to every `esc_status` publication. The
High rate profile sets a 5 ms logging interval for `esc_status`, which is a
maximum of 200 Hz and does not force the DShot driver to publish at that rate.
The actual log rate is limited by the publisher, scheduling, output count, and
logger load.

If a downstream dataset requires exactly 250 Hz, measure the timestamps in the
ULog and resample or interpolate offline. Enabling High rate alone does not
guarantee 250 Hz RPM samples.

## 17. SiK telemetry is independent of ESC telemetry

The TELEM1 SiK radio link and bidirectional DShot RPM path are independent.
Bluejay can work perfectly while a ground radio is invisible because of a
TELEM UART mismatch.

On Pixhawk 6C, PX4 maps TELEM1 to `/dev/ttyS5`. Check the running instance with:

```text
mavlink status
```

A working configuration used:

```text
MAV_0_CONFIG   = 101      # TELEM1
MAV_0_MODE     = 0        # Normal
MAV_0_FORWARD  = 1
SER_TEL1_BAUD  = 115200
```

In one failed radio pair, PX4 opened TELEM1 at 57600 while both local and remote
RFD SiK radios reported `S1:SERIAL_SPEED=115`, meaning 115200. The RF link had
strong RSSI and exchanged radio packets, but MAVLink bytes were corrupted and
PX4 reported `rx: 0.0 B/s`. Setting `SER_TEL1_BAUD=115200` and rebooting is the
required correction for that pair.

In a second pair, PX4 and the radio were both at 115200. An eight-second test
received 311 valid MAVLink2 messages, seven heartbeats, and zero bad bytes. A
remote `SER_TEL1_BAUD` parameter request also received a valid response,
confirming both downlink and uplink.

Each radio's host UART must match the device directly attached to it:

- PX4 `SER_TEL1_BAUD` must match the air radio's `SERIAL_SPEED`.
- The ground computer/QGroundControl serial baud must match the ground radio's
  `SERIAL_SPEED`.

The two host UARTs are separate from the over-air data rate.

The tested radios reported `RTSCTS=0`. PX4's automatic flow-control setting did
not block the successful pair, but if baud is correct and communication still
fails, forcing `MAV_0_FLOW_CTRL=0` is a reasonable second diagnostic step.

## 18. Troubleshooting reference

### `MSP unexpected cmd` before passthrough

Use `--safe`. Without it, delayed MSP replies can be associated with the next
request and appear as an unexpected command.

```sh
./prober --port "$PORT" --probe-escs --trace --safe
```

### `cmd=15`, `ACK_D_GENERAL_ERROR`, or passthrough never opens

Check `FRAME_CLASS`, motor functions, AUX mapping, and reboot-required output
parameters. `FRAME_CLASS=0` was the decisive cause in the tested setup.

### Passthrough reports four ESCs but one ESC does not answer

Use the longer probe settings in this guide, retry in a new session, and then
power-cycle the ESC battery if needed. A single cold-boot selection failure is
not proof of a broken signal wire.

### `layout 33 is not a Bluejay layout`

This is the correct result for stock BLHeli_S. Select an explicit confirmed
Bluejay target and use `--settings erase`.

### Settings preservation is refused

Do not bypass the check when replacing BLHeli_S. Use `--settings erase`.

### Motors stutter only when bidirectional DShot is enabled

Confirm that all ESCs actually report Bluejay layout 208 or another firmware
with bidirectional DShot support. Stock BLHeli_S does not support this mode.

### RPM remains zero while disarmed

Zero RPM is expected. Test with propellers removed and a low-power actuator
test, then inspect `dshot status` and `esc_status`.

### QGroundControl cannot see the SiK radio link

Check all four layers independently:

1. PX4 MAVLink instance is assigned to TELEM1.
2. PX4 TELEM1 baud matches the air radio UART speed.
3. The two radios share compatible frequency, NETID, air speed, and options.
4. The ground-computer serial baud matches the ground radio UART speed.

Strong RF RSSI alone does not prove that MAVLink UART baud is correct.

## 19. Final checklist

Before installing propellers:

- [ ] All four ESCs read as Bluejay v0.21, layout 208.
- [ ] All four targets are the confirmed `#A_H_30#` target.
- [ ] All four ESCs use the intended 48 kHz PWM build.
- [ ] All four motor directions are correct.
- [ ] PX4 AUX1 through AUX4 use DShot300.
- [ ] PX4 actuator functions match the physical motor positions.
- [ ] `DSHOT_BIDIR_EN=1` is applied after reboot.
- [ ] `DSHOT_TEL_CFG=0` when no separate telemetry wire is used.
- [ ] `MOT_POLE_COUNT=14` for the tested 12N14P motors.
- [ ] `dshot status` shows bidirectional DShot enabled and low decode errors.
- [ ] A propeller-free motor test produces plausible non-zero RPM for all four
      entries in `esc_status`.
- [ ] The ULog contains `esc_status` with per-motor `esc_rpm` values.
- [ ] Any SiK TELEM1 radio baud matches the attached radio's serial speed.
