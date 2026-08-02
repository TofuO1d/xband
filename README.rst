XBAND health band simulator
===========================

This project turns the Ebyte E73 / nRF52832 board into a simulated smart health band for the Xmonitor Raspberry Pi gateway.

What it does
------------

- Works as a BLE Peripheral / GATT Server.
- Advertises as ``XBAND_0001`` and includes Manufacturer Data ``58 42 + BLE MAC`` so the gateway can classify it as ``kind=wearable``.
- Uses Service UUID ``0000ffe0-0000-1000-8000-00805f9b34fb``.
- Sends Notify data on Characteristic UUID ``0000ffe1-0000-1000-8000-00805f9b34fb``.
- Receives gateway writes on Characteristic UUID ``0000ffe2-0000-1000-8000-00805f9b34fb``.
- Supports BLE pairing with fixed passkey ``123456`` for lab debugging.
- Vibrates the motor on ``P0.30`` twice after a BLE connection succeeds.
- Vibrates the motor on ``P0.30`` once with a long pulse when the BLE connection disconnects.
- Blinks the status LED on ``P0.17`` slowly while disconnected, then keeps it on while connected.
- Sends simulated health data every 5 seconds after the central enables Notify.

Directory layout
----------------

.. code-block:: text

   blinky/
   |-- BLE_PROTOCOL.md      Protocol frame format and XBAND health payload
   |-- CMakeLists.txt       Zephyr application build file
   |-- prj.conf             Zephyr Bluetooth/GPIO configuration
   |-- src/
       |-- app_config.h     Device name, device ID, report period, motor pin
       |-- main.c           Main loop and simulated health values
       |-- ble_band.c       BLE advertising, pairing, GATT service, Notify/Write
       |-- ble_band.h
       |-- motor.c          P0.30 motor connection/disconnection vibration patterns
       |-- status_led.c     P0.17 disconnected blink / connected steady-on LED
       |-- motor.h
       |-- protocol.c       Xmonitor frame packing and CRC16 validation
       |-- protocol.h

Important configuration
-----------------------

Change these macros in ``src/app_config.h`` when you need another simulated band:

.. code-block:: c

   #define XBAND_DEVICE_NAME "XBAND_0001"
   #define XBAND_DEVICE_ID 0x00000001u
   #define XBAND_REPORT_INTERVAL_MS 5000
   #define XBAND_PAIRING_PASSKEY 123456u
   #define MOTOR_PIN 30
   #define STATUS_LED_PIN 17
   #define STATUS_LED_BLINK_MS 1000

If you make multiple boards, use names such as ``XBAND_0002`` and different ``XBAND_DEVICE_ID`` values.

BLE discovery marker
--------------------

The advertising Manufacturer Data is 8 bytes:

.. code-block:: text

   58 42 <mac0> <mac1> <mac2> <mac3> <mac4> <mac5>

``58 42`` is ASCII ``XB``. The following 6 bytes are the local BLE MAC address in the same order as the address is displayed. For example, if the BLE identity address is ``E8:9B:20:4B:DA:D7``, the Manufacturer Data is ``58 42 E8 9B 20 4B DA D7``.

Health data frame
-----------------

The Notify payload is not a naked business payload. It is a full Xmonitor frame:

.. code-block:: text

   AA 55 VER DEV_ID TYPE SEQ LEN PAYLOAD CRC16

For the simulated health band, ``TYPE = 0x11`` and payload length is 7 bytes:

.. code-block:: text

   heart_rate spo2 body_temperature_centi battery worn status

Example values:

- ``heart_rate``: 60 to 100 bpm
- ``spo2``: 95 to 99 percent
- ``body_temperature_centi``: 3600 to 3750 means 36.00 to 37.50 C
- ``battery``: 0 to 100 percent
- ``worn``: 0 or 1
- ``status``: 0 normal, 1 low battery, 2 abnormal

Build
-----

From this directory, using the Nordic toolchain that created the current build directory:

.. code-block:: powershell

   & "E:\ncs\toolchains\936afb6332\opt\bin\cmake.exe" --build build

A successful build regenerates:

.. code-block:: text

   build/merged.hex

Flash
-----

With a J-Link connected to the E73 board, flash the generated image with nrfutil:

.. code-block:: powershell

   E:\ncs\toolchains\936afb6332\nrfutil\bin\nrfutil.exe device program --firmware build\merged.hex --options chip_erase_mode=ERASE_ALL
   E:\ncs\toolchains\936afb6332\nrfutil\bin\nrfutil.exe device reset

If you use VS Code nRF Connect, you can also use the existing ``build`` directory and click Flash.

Expected serial log
-------------------

After reset, the board should print logs like these:

.. code-block:: text

   Starting XBAND_0001 health band simulator
   Pairing passkey: 123456
   Advertising as XBAND_0001
   Connected: xx:xx:xx:xx:xx:xx
   Notify enabled
   Health notify: hr=60 spo2=95 temp=36.00C battery=96 worn=1 status=0 len=21
   Gateway write 14 bytes: AA 55 ...

Raspberry Pi gateway joint test
-------------------------------

On the Raspberry Pi Zero 2 W, run:

.. code-block:: bash

   sudo ./build/xmonitor_gateway --auto-discover --max-devices 4 --scan-seconds 20

Expected gateway behavior:

1. The scan result contains ``XBAND_0001``.
2. The gateway classifies it as ``kind=wearable``.
3. The gateway connects to the BLE Peripheral.
4. The E73 motor on ``P0.30`` vibrates twice, and the LED on ``P0.17`` changes from slow blink to steady on.
5. The gateway enables Notify on ``FFE1``.
6. The band sends one ``TYPE=0x11`` health frame every 5 seconds.
7. When the gateway disconnects, ``P0.30`` gives one long vibration and ``P0.17`` returns to slow blink.
8. If the gateway writes to ``FFE2``, the board prints the raw bytes and validates them as Xmonitor frames when possible.

Gateway parser note
-------------------

If the current gateway only parses ``TYPE=0x10`` temperature/humidity frames, add support for ``TYPE=0x11`` using the payload format documented in ``BLE_PROTOCOL.md``. The CRC algorithm and frame boundary rules are unchanged.

